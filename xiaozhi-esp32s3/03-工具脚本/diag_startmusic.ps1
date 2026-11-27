# -*- coding: utf-8 -*-
# 给 StartMusic 加逐步诊断日志，定位卡点
$path = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\codecs\box_audio_codec.cc"
$text = [IO.File]::ReadAllText($path)

$old = @'
// ===== 进入音乐模式 =====
void BoxAudioCodec::StartMusic(int sample_rate, int channels) {
    std::lock_guard<std::mutex> lock(data_if_mutex_);
    if (music_active_) {
        // 已在音乐模式：格式相同则无需动作，格式变化则重开
        if (music_sample_rate_ == sample_rate && music_channels_ == channels) {
            return;
        }
        ESP_ERROR_CHECK(esp_codec_dev_close(output_dev_));
        OpenOutputDevice(sample_rate, channels);
        music_sample_rate_ = sample_rate;
        music_channels_ = channels;
        return;
    }
    // 首次进入：记录语音输入/输出原状态，供 StopMusic 恢复
    prev_output_enabled_ = output_enabled_;
    prev_input_enabled_ = input_enabled_;
    // 1) 先关闭输入硬件（若开）。此时输出可能仍开，会进入 in_disable_pending
    if (input_enabled_) {
        ESP_ERROR_CHECK(esp_codec_dev_close(input_dev_));
    }
    // 2) 再关闭语音输出（若开）。关闭 TX 时会连带把 pending 的 RX 真正禁用
    if (output_enabled_) {
        ESP_ERROR_CHECK(esp_codec_dev_close(output_dev_));
    }
    // 至此输入/输出硬件都已真正禁用，可自由重配采样率
    // 3) 用音乐格式打开输出设备
    OpenOutputDevice(sample_rate, channels);
    music_active_ = true;
    music_sample_rate_ = sample_rate;
    music_channels_ = channels;
    // 保持 input_enabled_ 逻辑标志不变（唤醒/监听任务仍认为输入在运行），
    // 音乐期间的 EnableInput 会被拦截，Read 返回静音
    // 直接置 output_enabled_=false（不经过基类 EnableOutput），让语音 Write 跳过
    output_enabled_ = false;
    // 使能外部功放（板级钩子），否则空闲时功放已关，音乐无声
    SetAmplifier(true);
    ESP_LOGI(TAG, "StartMusic: %d Hz, %d ch", sample_rate, channels);
}
'@

$new = @'
// ===== 进入音乐模式 =====
void BoxAudioCodec::StartMusic(int sample_rate, int channels) {
    ESP_LOGI(TAG, "DIAG enter in=%d out=%d active=%d", (int)input_enabled_, (int)output_enabled_, (int)music_active_);
    std::lock_guard<std::mutex> lock(data_if_mutex_);
    ESP_LOGI(TAG, "DIAG got lock");
    if (music_active_) {
        // 已在音乐模式：格式相同则无需动作，格式变化则重开
        if (music_sample_rate_ == sample_rate && music_channels_ == channels) {
            return;
        }
        ESP_ERROR_CHECK(esp_codec_dev_close(output_dev_));
        OpenOutputDevice(sample_rate, channels);
        music_sample_rate_ = sample_rate;
        music_channels_ = channels;
        return;
    }
    // 首次进入：记录语音输入/输出原状态，供 StopMusic 恢复
    prev_output_enabled_ = output_enabled_;
    prev_input_enabled_ = input_enabled_;
    // 1) 先关闭输入硬件（若开）
    if (input_enabled_) {
        ESP_LOGI(TAG, "DIAG before close input");
        esp_codec_dev_close(input_dev_);
        ESP_LOGI(TAG, "DIAG after close input");
    }
    // 2) 再关闭语音输出（若开）
    if (output_enabled_) {
        ESP_LOGI(TAG, "DIAG before close output");
        esp_codec_dev_close(output_dev_);
        ESP_LOGI(TAG, "DIAG after close output");
    }
    // 3) 用音乐格式打开输出设备
    ESP_LOGI(TAG, "DIAG before open music out");
    OpenOutputDevice(sample_rate, channels);
    ESP_LOGI(TAG, "DIAG after open music out");
    music_active_ = true;
    music_sample_rate_ = sample_rate;
    music_channels_ = channels;
    // 保持 input_enabled_ 逻辑标志不变；音乐期间 EnableInput 被拦截，Read 返回静音
    output_enabled_ = false;  // 让语音 Write 跳过
    // 使能外部功放（板级钩子）
    SetAmplifier(true);
    ESP_LOGI(TAG, "StartMusic: %d Hz, %d ch", sample_rate, channels);
}
'@

if ($text.Contains($old)) {
    $text = $text.Replace($old, $new)
    [IO.File]::WriteAllText($path, $text, (New-Object Text.UTF8Encoding($false)))
    Write-Output "OK: StartMusic 诊断日志已插入"
} else {
    Write-Output "ERROR: 未找到目标片段"
}
