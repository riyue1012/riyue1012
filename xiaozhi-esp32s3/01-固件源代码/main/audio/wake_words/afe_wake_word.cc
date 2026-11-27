#include "afe_wake_word.h"
#include "audio_service.h"

#include <esp_log.h>
#include <freertos/idf_additions.h>
#include <cstdlib>
#include <cstring>

#define DETECTION_RUNNING_EVENT 1
#define DETECTION_EXIT_EVENT 2
#define DETECTION_DONE_EVENT 4

#define TAG "AfeWakeWord"

AfeWakeWord::AfeWakeWord()
    : afe_data_(nullptr),
      wake_word_pcm_(),
      wake_word_opus_() {

    event_group_ = xEventGroupCreate();
}

AfeWakeWord::~AfeWakeWord() {
    if (detection_started_) {
        xEventGroupSetBits(event_group_, DETECTION_EXIT_EVENT);
        xEventGroupWaitBits(event_group_, DETECTION_DONE_EVENT, pdFALSE, pdTRUE, portMAX_DELAY);
    }
    {
        std::unique_lock<std::mutex> lock(wake_word_mutex_);
        wake_word_cv_.wait(lock, [this] { return !encoding_; });
    }
    if (afe_data_ != nullptr) {
        afe_iface_->destroy(afe_data_);
    }

    if (models_ != nullptr) {
        esp_srmodel_deinit(models_);
    }

    if (event_group_) vEventGroupDelete(event_group_);
}

bool AfeWakeWord::Initialize(AudioCodec* codec) {
    codec_ = codec;
    int ref_num = codec_->input_reference() ? 1 : 0;

    if (!event_group_) return false;
    if (!models_) models_ = esp_srmodel_init("model");
    if (models_ == nullptr || models_->num == -1) {
        ESP_LOGE(TAG, "Failed to initialize wakenet model");
        return false;
    }
    wake_words_.clear();
    for (int i = 0; i < models_->num; i++) {
        ESP_LOGI(TAG, "Model %d: %s", i, models_->model_name[i]);
        if (strstr(models_->model_name[i], ESP_WN_PREFIX) != NULL) {
            wakenet_model_ = models_->model_name[i];
            auto words = esp_srmodel_get_wake_words(models_, wakenet_model_);
            if (!words) continue;
            char* next = nullptr;
            for (char* word = strtok_r(words, ";", &next); word; word = strtok_r(nullptr, ";", &next)) {
                wake_words_.emplace_back(word);
            }
            std::free(words);
        }
    }

    std::string input_format;
    for (int i = 0; i < codec_->input_channels() - ref_num; i++) {
        input_format.push_back('M');
    }
    for (int i = 0; i < ref_num; i++) {
        input_format.push_back('R');
    }
    afe_config_t* afe_config = afe_config_init(input_format.c_str(), models_, AFE_TYPE_SR, AFE_MODE_HIGH_PERF);
    if (!afe_config) return false;
    afe_config->aec_init = codec_->input_reference();
    afe_config->aec_mode = AEC_MODE_SR_HIGH_PERF;
    afe_config->afe_perferred_core = 1;
    afe_config->afe_perferred_priority = 1;
    afe_config->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
    
    afe_iface_ = esp_afe_handle_from_config(afe_config);
    afe_data_ = afe_iface_ ? afe_iface_->create_from_config(afe_config) : nullptr;
    afe_config_free(afe_config);
    if (!afe_data_) return false;

    detection_started_ = xTaskCreate([](void* arg) {
        auto this_ = (AfeWakeWord*)arg;
        this_->AudioDetectionTask();
        xEventGroupSetBits(this_->event_group_, DETECTION_DONE_EVENT);
        vTaskDelete(NULL);
    }, "audio_detection", 4096, this, 3, nullptr) == pdPASS;
    if (!detection_started_) {
        afe_iface_->destroy(afe_data_);
        afe_data_ = nullptr;
    }

    return detection_started_;
}

void AfeWakeWord::OnWakeWordDetected(std::function<void(const std::string& wake_word)> callback) {
    wake_word_detected_callback_ = callback;
}

void AfeWakeWord::Start() {
    xEventGroupSetBits(event_group_, DETECTION_RUNNING_EVENT);
}

void AfeWakeWord::Stop() {
    xEventGroupClearBits(event_group_, DETECTION_RUNNING_EVENT);
    if (afe_data_ != nullptr) {
        afe_iface_->reset_buffer(afe_data_);
    }
}

void AfeWakeWord::Feed(const std::vector<int16_t>& data) {
    if (afe_data_ == nullptr) {
        return;
    }
    afe_iface_->feed(afe_data_, data.data());
}

size_t AfeWakeWord::GetFeedSize() {
    if (afe_data_ == nullptr) {
        return 0;
    }
    return afe_iface_->get_feed_chunksize(afe_data_);
}

void AfeWakeWord::AudioDetectionTask() {
    auto fetch_size = afe_iface_->get_fetch_chunksize(afe_data_);
    auto feed_size = afe_iface_->get_feed_chunksize(afe_data_);
    ESP_LOGI(TAG, "Audio detection task started, feed size: %d fetch size: %d",
        feed_size, fetch_size);

    while (true) {
        auto bits = xEventGroupWaitBits(event_group_, DETECTION_RUNNING_EVENT | DETECTION_EXIT_EVENT,
                                        pdFALSE, pdFALSE, portMAX_DELAY);
        if (bits & DETECTION_EXIT_EVENT) return;

        auto res = afe_iface_->fetch_with_delay(afe_data_, pdMS_TO_TICKS(200));
        if (res == nullptr || res->ret_value == ESP_FAIL) {
            continue;
        }

        // Store the wake word data for voice recognition, like who is speaking
        StoreWakeWordData(res->data, res->data_size / sizeof(int16_t));

        if (res->wakeup_state == WAKENET_DETECTED) {
            const int index = res->wakenet_model_index;
            if (index <= 0 || static_cast<size_t>(index) > wake_words_.size()) continue;
            last_detected_wake_word_ = wake_words_[index - 1];
            Stop();

            if (wake_word_detected_callback_) {
                wake_word_detected_callback_(last_detected_wake_word_);
            }
        }
    }
}

void AfeWakeWord::StoreWakeWordData(const int16_t* data, size_t samples) {
    if (!data || !samples) return;
    std::lock_guard<std::mutex> lock(wake_word_mutex_);
    if (wake_word_pcm_.size() == 2000 / 30) {
        wake_word_pcm_.push_back(std::move(wake_word_pcm_.front()));
        wake_word_pcm_.pop_front();
    } else {
        wake_word_pcm_.emplace_back();
    }
    wake_word_pcm_.back().assign(data, data + samples);
}

void AfeWakeWord::EncodeWakeWordData() {
    std::unique_lock<std::mutex> lock(wake_word_mutex_);
    wake_word_cv_.wait(lock, [this] { return !encoding_; });
    wake_word_opus_.clear();
    encoding_pcm_.swap(wake_word_pcm_);
    encoding_ = true;
    const auto created = xTaskCreateWithCaps([](void* arg) {
        auto this_ = (AfeWakeWord*)arg;
        {
            try {
                auto start_time = esp_timer_get_time();
                auto encoder = std::make_unique<OpusEncoderWrapper>(16000, 1, OPUS_FRAME_DURATION_MS);
                encoder->SetComplexity(0); // 0 is the fastest

                int packets = 0;
                for (auto& pcm: this_->encoding_pcm_) {
                    encoder->Encode(std::move(pcm), [this_](std::vector<uint8_t>&& opus) {
                        std::lock_guard<std::mutex> lock(this_->wake_word_mutex_);
                        this_->wake_word_opus_.emplace_back(std::move(opus));
                        this_->wake_word_cv_.notify_all();
                    });
                    packets++;
                }


                auto end_time = esp_timer_get_time();
                ESP_LOGI(TAG, "Encode wake word opus %d packets in %ld ms", packets, (long)((end_time - start_time) / 1000));

            } catch (const std::bad_alloc&) {
                ESP_LOGE(TAG, "Insufficient memory to encode wake audio");
            }
            std::lock_guard<std::mutex> lock(this_->wake_word_mutex_);
            this_->encoding_pcm_.clear();
            this_->encoding_ = false;
            this_->wake_word_cv_.notify_all();
        }
        vTaskDeleteWithCaps(nullptr);
    }, "encode_wake_word", 4096 * 7, this, 2, nullptr, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (created != pdPASS) {
        encoding_pcm_.clear();
        encoding_ = false;
        wake_word_cv_.notify_all();
        ESP_LOGE(TAG, "Unable to start wake audio encoder");
    }
}

bool AfeWakeWord::GetWakeWordOpus(std::vector<uint8_t>& opus) {
    std::unique_lock<std::mutex> lock(wake_word_mutex_);
    wake_word_cv_.wait(lock, [this]() {
        return !encoding_ || !wake_word_opus_.empty();
    });
    if (wake_word_opus_.empty()) return false;
    opus.swap(wake_word_opus_.front());
    wake_word_opus_.pop_front();
    return !opus.empty();
}
