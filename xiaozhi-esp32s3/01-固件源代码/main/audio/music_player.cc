#include "music_player.h"

#include <array>
#include <cctype>
#include <cstdio>
#include <memory>

#include <cJSON.h>
#include <esp_log.h>

#include "board.h"
#include "audio_codec.h"
#include "mcp_server.h"

#define TAG "MusicPlayer"

// ===== 网易云非官方 API 服务器配置 =====
// 设备通过电脑移动热点 riyue 接入（192.168.137.x），用热点网关 192.168.137.1 访问本机 API（端口 3000）
static const char* kApiBase = "http://192.168.137.1:3000";

// 单例实例
MusicPlayer& MusicPlayer::GetInstance() {
    static MusicPlayer instance;
    return instance;
}

MusicPlayer::MusicPlayer() {}

// URL 编码：把中文（UTF-8 多字节）及特殊字符转成 %XX，字母数字等安全字符保留
static std::string UrlEncode(const std::string& str) {
    static const char hex[] = "0123456789ABCDEF";
    std::string result;
    for (unsigned char c : str) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            result += static_cast<char>(c);
        } else {
            result += '%';
            result += hex[c >> 4];
            result += hex[c & 0x0F];
        }
    }
    return result;
}

// 通用 HTTP GET：返回响应体字符串，连接 / 状态异常时返回空串
static std::string HttpGet(const std::string& url) {
    auto network = Board::GetInstance().GetNetwork();
    if (!network) return {};
    auto http = network->CreateHttp(0);
    if (!http) return {};
    http->SetTimeout(8000);

    if (!http->Open("GET", url)) {
        ESP_LOGE(TAG, "http open failed: %s", url.c_str());
        return "";
    }
    if (http->GetStatusCode() != 200) {
        ESP_LOGE(TAG, "http status %d: %s", http->GetStatusCode(), url.c_str());
        http->Close();
        return "";
    }
    std::string body = http->ReadAll();
    http->Close();
    return body;
}

// 初始化播放器并注册 MCP 工具
void MusicPlayer::Initialize() {
    audio_player_config_t cfg = {};
    cfg.mute_fn = OnMute;        // 静音 / 取消静音回调
    cfg.clk_set_fn = OnClkSet;   // 采样率 / 通道重配置回调
    cfg.write_fn = OnWrite;      // PCM 写入回调
    cfg.priority = 5;            // 播放任务优先级
    cfg.coreID = 0;              // 绑定到 0 号核心
    // 注意：audio_player_new 内部会强制 force_stereo=true（单声道上混立体声），
    // 这里设置仅为初始化，实际以组件内部为准
    cfg.force_stereo = true;

    esp_err_t err = audio_player_new(cfg);
    ESP_LOGI(TAG, "audio_player_new: %s", esp_err_to_name(err));

    RegisterTools();
}

// 联网搜索并解析出第一首可播放歌曲的 MP3 直链
std::string MusicPlayer::SearchPlayableUrl(const std::string& keyword, uint32_t generation) {
    using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
    std::array<double, 10> ids{};
    size_t id_count = 0;
    {
        const auto body = HttpGet(std::string(kApiBase) + "/search?keywords=" +
                                  UrlEncode(keyword) + "&limit=10");
        if (body.empty() || stop_generation_ != generation) return {};
        Json root(cJSON_Parse(body.c_str()), cJSON_Delete);
        if (!root) {
            ESP_LOGE(TAG, "search: parse json failed");
            return {};
        }
        auto* result = cJSON_GetObjectItem(root.get(), "result");
        auto* songs = cJSON_GetObjectItem(result, "songs");
        cJSON* item = nullptr;
        if (cJSON_IsArray(songs)) {
            cJSON_ArrayForEach(item, songs) {
                auto* id = cJSON_GetObjectItem(item, "id");
                if (cJSON_IsNumber(id)) ids[id_count++] = id->valuedouble;
                if (id_count == ids.size()) break;
            }
        }
    }

    std::string trial_fallback_url;
    for (size_t i = 0; i < id_count && stop_generation_ == generation; ++i) {
        char id[32];
        snprintf(id, sizeof(id), "%.0f", ids[i]);
        auto url_body = HttpGet(std::string(kApiBase) + "/song/url?id=" + id);
        Json url_root(cJSON_Parse(url_body.c_str()), cJSON_Delete);
        if (!url_root) continue;

        auto* data = cJSON_GetObjectItem(url_root.get(), "data");
        auto* first = cJSON_IsArray(data) ? cJSON_GetArrayItem(data, 0) : data;
        auto* url = cJSON_GetObjectItem(first, "url");
        if (!cJSON_IsString(url) || !url->valuestring || !*url->valuestring) continue;

        auto* trial = cJSON_GetObjectItem(first, "freeTrialInfo");
        if (!trial || cJSON_IsNull(trial)) return url->valuestring;
        if (trial_fallback_url.empty()) trial_fallback_url = url->valuestring;
    }
    return trial_fallback_url;
}

bool MusicPlayer::StartStream(const std::string& stream_url, uint32_t generation) {
    audio_http_stream_config_t cfg = DEFAULT_AUDIO_HTTP_STREAM_CONFIG(stream_url.c_str());
    cfg.buffer_size = 64 * 1024;
    cfg.low_watermark = 16 * 1024;
    cfg.high_watermark = 48 * 1024;
    cfg.task_priority = 4;
    cfg.task_stack_size = 6144;
    cfg.max_reconnect_attempts = 1;

    auto stream = audio_http_stream_open(&cfg);
    if (!stream) return false;

    audio_stream_io_handle_t io = nullptr;
    if (audio_http_stream_get_io(stream, &io) == ESP_OK && io) {
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            if (stop_generation_ == generation && !playing_ && audio_player_play_io(io) == ESP_OK) {
                http_stream_ = stream;
                playing_ = true;
                return true;
            }
        }
        audio_stream_io_close(io);
    }
    audio_http_stream_close(stream);
    return false;
}

bool MusicPlayer::Play(const std::string& keyword) {
    const auto generation = stop_generation_.load();
    auto url = SearchPlayableUrl(keyword, generation);
    if (url.empty()) return false;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        if (stop_generation_ != generation) return false;
        if (http_stream_) {
            audio_http_stream_cancel(http_stream_);
            audio_player_stop();
        }
    }

    // Wait for the playback task to finish using the old stream.
    const TickType_t start = xTaskGetTickCount();
    while (IsPlaying() && stop_generation_ == generation &&
           xTaskGetTickCount() - start < pdMS_TO_TICKS(12000)) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return !IsPlaying() && stop_generation_ == generation && StartStream(url, generation);
}

void MusicPlayer::Stop() {
    std::lock_guard<std::mutex> lock(state_mutex_);
    ++stop_generation_;
    if (http_stream_) {
        audio_http_stream_cancel(http_stream_);
        audio_player_stop();
    }
}

// ===== 底层回调（全双工）=====
// 静音状态变化：
//   MUTE   -> 关闭音乐 TX（RX/唤醒词全程保持），复位重采样器，清理 HTTP 流
//   UNMUTE -> 以固定 24k 立体声打开音乐 TX（与运行中的 RX 同采样率，不冲突）
esp_err_t MusicPlayer::OnMute(AUDIO_PLAYER_MUTE_SETTING setting) {
    auto& self = GetInstance();
    auto codec = Board::GetInstance().GetAudioCodec();

    if (setting == AUDIO_PLAYER_MUTE) {
        codec->StopMusic();                    // 只关 TX，RX/唤醒词保持
        self.pcm_resampler_.Reset();           // 复位重采样器
        audio_http_stream_handle_t stream;
        {
            std::lock_guard<std::mutex> lock(self.state_mutex_);
            stream = self.http_stream_;
            self.http_stream_ = nullptr;
        }
        // 音乐结束（自然播完/停止/切歌）恢复 WiFi 省电；若仍在对话，音频通道会再次关闭省电
        Board::GetInstance().SetPowerSaveMode(true);
        audio_http_stream_close(stream);
        self.playing_ = false;
    } else {
        // UNMUTE：进入全双工音乐模式，硬件固定 24k 立体声，保持 RX/唤醒词
        Board::GetInstance().SetPowerSaveMode(false);
        codec->StartMusic(24000, 2);
    }
    return ESP_OK;
}

// 采样率/通道告知：全双工下硬件固定 24k，不再随 MP3 重配；
// 仅把 MP3 原始采样率交给重采样器（内部建抗混叠系数）
esp_err_t MusicPlayer::OnClkSet(uint32_t rate, uint32_t bits_cfg, i2s_slot_mode_t ch) {
    if (rate == 0 || bits_cfg != 16) return ESP_ERR_NOT_SUPPORTED;
    (void)ch;                                  // force_stereo 恒为立体声
    auto& self = GetInstance();
    self.pcm_resampler_.Configure(static_cast<int>(rate));
    return ESP_OK;
}

// 写入解码后的 PCM：先重采样到 24k 立体声，再写入音乐 TX
esp_err_t MusicPlayer::OnWrite(const void* buffer, size_t len, size_t* bytes_written, uint32_t timeout_ms) {
    (void)timeout_ms;
    auto& self = GetInstance();
    auto codec = Board::GetInstance().GetAudioCodec();

    if (!self.pcm_resampler_.IsConfigured()) {
        return ESP_ERR_INVALID_STATE;
    }

    int out_bytes;
    try {
        out_bytes = self.pcm_resampler_.Process(
            static_cast<const int16_t*>(buffer), static_cast<int>(len));
    } catch (const std::bad_alloc&) {
        return ESP_ERR_NO_MEM;
    }
    int written = 0;
    if (out_bytes > 0) {
        written = codec->WriteMusic(self.pcm_resampler_.out_data(), out_bytes);
    }
    if (bytes_written) {
        *bytes_written = (written >= 0) ? static_cast<size_t>(written) : 0;
    }
    return ESP_OK;
}

// 注册语音点歌 / 停止 MCP 工具
void MusicPlayer::RegisterTools() {
    auto& mcp = McpServer::GetInstance();

    // 点歌工具：从网易云联网源搜索播放
    auto* play_tool = new McpTool("self.music.play",
        "Play a song from the online NetEase Cloud Music source by song name or keyword. "
        "Call this when the user asks to play or listen to a specific song or music. "
        "The `song` argument is the song title or keyword (Chinese keywords are supported).",
        PropertyList({ Property("song", kPropertyTypeString) }),
        [](const PropertyList& properties) -> ReturnValue {
            auto keyword = properties["song"].value<std::string>();
            bool ok = MusicPlayer::GetInstance().Play(keyword);
            if (ok) {
                return std::string("Now playing: ") + keyword;
            }
            return std::string("Could not play: ") + keyword;
        });
    play_tool->set_run_in_background();
    mcp.AddTool(play_tool);

    // 停止工具
    mcp.AddTool("self.music.stop",
        "Stop the currently playing music. Call this when the user asks to stop or pause the music.",
        PropertyList(),
        [](const PropertyList&) -> ReturnValue {
            MusicPlayer::GetInstance().Stop();
            return std::string("Music stopped");
        });

}
