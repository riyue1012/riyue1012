$ErrorActionPreference = "Stop"
$enc = New-Object Text.UTF8Encoding($false)

# ========== 1. 头文件：新增 prev_input_enabled_ ==========
$hPath = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\codecs\box_audio_codec.h"
$h = [IO.File]::ReadAllText($hPath)
$hOld = @'
    bool prev_output_enabled_ = false;   // 进入音乐模式前的语音输出使能状态
'@
$hNew = @'
    bool prev_output_enabled_ = false;   // 进入音乐模式前的语音输出使能状态
    bool prev_input_enabled_ = false;    // 进入音乐模式前的麦克风输入使能状态
'@
if (-not $h.Contains($hOld)) { throw "hOld not found" }
$h = $h.Replace($hOld, $hNew)
[IO.File]::WriteAllText($hPath, $h, $enc)
Write-Host "1) header OK"

# ========== 2 & 3. box_audio_codec.cc：StartMusic 关输入、StopMusic 恢复 ==========
$ccPath = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\codecs\box_audio_codec.cc"
$cc = [IO.File]::ReadAllText($ccPath)

$startOld = @'
    // 首次进入：记录语音输出原状态，若语音输出正开着先关闭
    prev_output_enabled_ = output_enabled_;
    if (output_enabled_) {
        ESP_ERROR_CHECK(esp_codec_dev_close(output_dev_));
    }
    // 用音乐格式打开输出设备
    OpenOutputDevice(sample_rate, channels);
'@
$startNew = @'
    // 首次进入：记录语音输出与麦克风输入的原状态
    prev_output_enabled_ = output_enabled_;
    prev_input_enabled_ = input_enabled_;
    // 全双工下 I2S 输入输出共享时钟、采样率必须一致。先关闭麦克风输入，
    // 输出才能重配到音乐采样率（如 44100）；否则冲突且 I2S 不重配，会变慢变调。
    // 此处已持有 data_if_mutex_，直接操作设备，不调用会重复加锁的 EnableInput。
    if (input_enabled_) {
        ESP_ERROR_CHECK(esp_codec_dev_close(input_dev_));
        AudioCodec::EnableInput(false);
    }
    if (output_enabled_) {
        ESP_ERROR_CHECK(esp_codec_dev_close(output_dev_));
    }
    // 用音乐格式打开输出设备（此时输入已关，可自由重配采样率）
    OpenOutputDevice(sample_rate, channels);
'@
if (-not $cc.Contains($startOld)) { throw "startOld not found" }
$cc = $cc.Replace($startOld, $startNew)

$stopOld = @'
    // 若进入音乐前语音输出是开着的，用语音格式重新打开并恢复标志
    if (prev_output_enabled_) {
        OpenOutputDevice(output_sample_rate_, 1);
        output_enabled_ = true;
    }
    // 关闭外部功放，恢复空闲省电状态
    SetAmplifier(false);
    ESP_LOGI(TAG, "StopMusic, output_enabled_=%d", (int)output_enabled_);
'@
$stopNew = @'
    // 若进入音乐前语音输出是开着的，用语音格式重新打开并恢复标志
    if (prev_output_enabled_) {
        OpenOutputDevice(output_sample_rate_, 1);
        output_enabled_ = true;
    }
    // 恢复麦克风输入（若进入音乐前是开着的）。已持有 data_if_mutex_，直接操作设备。
    if (prev_input_enabled_) {
        esp_codec_dev_sample_info_t in_fs = {
            .bits_per_sample = 16,
            .channel = 4,
            .channel_mask = ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0),
            .sample_rate = (uint32_t)output_sample_rate_,
            .mclk_multiple = 0,
        };
        if (input_reference_) {
            in_fs.channel_mask |= ESP_CODEC_DEV_MAKE_CHANNEL_MASK(1);
        }
        ESP_ERROR_CHECK(esp_codec_dev_open(input_dev_, &in_fs));
        ESP_ERROR_CHECK(esp_codec_dev_set_in_channel_gain(input_dev_, ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0), AUDIO_CODEC_DEFAULT_MIC_GAIN));
        AudioCodec::EnableInput(true);
    }
    // 关闭外部功放，恢复空闲省电状态
    SetAmplifier(false);
    ESP_LOGI(TAG, "StopMusic, output_enabled_=%d input_enabled_=%d", (int)output_enabled_, (int)input_enabled_);
'@
if (-not $cc.Contains($stopOld)) { throw "stopOld not found" }
$cc = $cc.Replace($stopOld, $stopNew)
[IO.File]::WriteAllText($ccPath, $cc, $enc)
Write-Host "2&3) codec cc OK"

# ========== 4. GEC 板：EnableOutput 音乐模式跳过，避免误关功放 ==========
$bPath = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\boards\gec-esp32s3-board\gec_esp32s3_board.cc"
$b = [IO.File]::ReadAllText($bPath)
$bOld = @'
  virtual void EnableOutput(bool enable) override
  {
    // 调用基类方法处理音频编解码器本身
    BoxAudioCodec::EnableOutput(enable);
'@
$bNew = @'
  virtual void EnableOutput(bool enable) override
  {
    // 音乐模式下输出设备与功放由 StartMusic/StopMusic（SetAmplifier）独占管理，
    // 直接跳过，避免语音电源管理在音乐播放时误关功放导致无声
    if (IsMusicActive())
    {
      return;
    }
    // 调用基类方法处理音频编解码器本身
    BoxAudioCodec::EnableOutput(enable);
'@
if (-not $b.Contains($bOld)) { throw "bOld not found" }
$b = $b.Replace($bOld, $bNew)
[IO.File]::WriteAllText($bPath, $b, $enc)
Write-Host "4) board OK"

Write-Host "ALL FOUR FIXES APPLIED"
