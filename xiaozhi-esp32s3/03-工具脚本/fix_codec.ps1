$ErrorActionPreference = "Stop"
$path = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\codecs\box_audio_codec.cc"
$text = [IO.File]::ReadAllText($path)

# ---- 替换 1：EnableOutput 音乐模式下直接返回 ----
$old1 = @'
void BoxAudioCodec::EnableOutput(bool enable) {
    std::lock_guard<std::mutex> lock(data_if_mutex_);
    if (enable == output_enabled_) {
        return;
    }
'@
$new1 = @'
void BoxAudioCodec::EnableOutput(bool enable) {
    std::lock_guard<std::mutex> lock(data_if_mutex_);
    // 音乐模式下输出设备由 StartMusic/StopMusic 独占管理。
    // 语音电源管理/TTS 的开关请求一律忽略，避免用语音格式重开或提前关闭设备，
    // 导致 WriteMusic 写入已关闭设备而报 ESP_ERR_INVALID_STATE。
    if (music_active_) {
        return;
    }
    if (enable == output_enabled_) {
        return;
    }
'@
if (-not $text.Contains($old1)) { throw "old1 not found" }
$text = $text.Replace($old1, $new1)

# ---- 替换 2：WriteMusic 加锁 ----
$old2 = @'
int BoxAudioCodec::WriteMusic(const void* data, int bytes) {
    if (music_active_) {
        // 不用 abort，播放瞬时异常只记录不重启
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_write(output_dev_, (void*)data, bytes));
    }
    return bytes;
}
'@
$new2 = @'
int BoxAudioCodec::WriteMusic(const void* data, int bytes) {
    // 加锁与 StartMusic/StopMusic/EnableOutput 互斥，避免写入正在开关的设备
    std::lock_guard<std::mutex> lock(data_if_mutex_);
    if (music_active_) {
        // 不用 abort，播放瞬时异常只记录不重启
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_write(output_dev_, (void*)data, bytes));
    }
    return bytes;
}
'@
if (-not $text.Contains($old2)) { throw "old2 not found" }
$text = $text.Replace($old2, $new2)

# ---- 替换 3：StopMusic 先标记再关闭设备 ----
$old3 = @'
    // 关闭音乐格式的输出设备
    ESP_ERROR_CHECK(esp_codec_dev_close(output_dev_));
    music_active_ = false;
    music_sample_rate_ = 0;
    music_channels_ = 0;
    output_enabled_ = false;  // 先把标志清干净
'@
$new3 = @'
    music_active_ = false;  // 先标记，确保后续 WriteMusic 直接跳过
    music_sample_rate_ = 0;
    music_channels_ = 0;
    // 关闭音乐格式的输出设备
    ESP_ERROR_CHECK(esp_codec_dev_close(output_dev_));
    output_enabled_ = false;  // 先把标志清干净
'@
if (-not $text.Contains($old3)) { throw "old3 not found" }
$text = $text.Replace($old3, $new3)

[IO.File]::WriteAllText($path, $text, (New-Object Text.UTF8Encoding($false)))
Write-Host "ALL THREE REPLACEMENTS OK"
