$ErrorActionPreference = "Stop"
$enc = New-Object Text.UTF8Encoding($false)

# ========== B1. 头文件：成员变量 + 方法声明 ==========
$hPath = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\music_player.h"
$h = [IO.File]::ReadAllText($hPath)

$hMemOld = @'
    bool playing_ = false;
'@
$hMemNew = @'
    bool playing_ = false;
    bool wake_word_was_running_ = false;  // 暂停前唤醒词检测是否在运行
'@
if (-not $h.Contains($hMemOld)) { throw "hMemOld not found" }
$h = $h.Replace($hMemOld, $hMemNew)

$hDeclOld = @'
    // 幂等关闭当前 HTTP 流（调用方持有 state_mutex_）
    void CleanupStream();
'@
$hDeclNew = @'
    // 幂等关闭当前 HTTP 流（调用方持有 state_mutex_）
    void CleanupStream();

    // 播放前暂停唤醒词检测并关闭麦克风输入，让 I2S 输出可重配到音乐采样率
    void SuspendWakeWordAndInput();
    // 播放结束后恢复唤醒词检测（麦克风输入由 AudioInputTask 自动重开）
    void ResumeWakeWord();
'@
if (-not $h.Contains($hDeclOld)) { throw "hDeclOld not found" }
$h = $h.Replace($hDeclOld, $hDeclNew)
[IO.File]::WriteAllText($hPath, $h, $enc)
Write-Host "B1) header OK"

# ========== B2. 实现文件 ==========
$ccPath = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\music_player.cc"
$cc = [IO.File]::ReadAllText($ccPath)

# (a) include application.h
$incOld = @'
#include "mcp_server.h"
'@
$incNew = @'
#include "mcp_server.h"
#include "application.h"
'@
if (-not $cc.Contains($incOld)) { throw "incOld not found" }
$cc = $cc.Replace($incOld, $incNew)

# (b) 实现两个辅助方法（插在 CleanupStream 之后）
$cleanOld = @'
// 幂等关闭当前 HTTP 流（调用方必须持有 state_mutex_）
void MusicPlayer::CleanupStream() {
    if (http_stream_) {
        // 注意：该函数不会关闭 io，io 由播放任务负责关闭
        audio_http_stream_close(http_stream_);
        http_stream_ = nullptr;
    }
}
'@
$helper = @'
// 播放前：暂停唤醒词检测并关闭麦克风输入，独占 I2S 以便重配到音乐采样率
void MusicPlayer::SuspendWakeWordAndInput() {
    auto& app = Application::GetInstance();
    auto& audio_service = app.GetAudioService();
    auto codec = Board::GetInstance().GetAudioCodec();

    if (audio_service.IsWakeWordRunning()) {
        wake_word_was_running_ = true;
        audio_service.EnableWakeWordDetection(false);
        // 等待 AudioInputTask 真正阻塞，避免它再次自动打开输入
        vTaskDelay(pdMS_TO_TICKS(100));
    } else {
        wake_word_was_running_ = false;
    }
    // 关闭麦克风输入（输入任务已阻塞，不会被立即重开）
    if (codec->input_enabled()) {
        codec->EnableInput(false);
    }
    ESP_LOGI(TAG, "Wake word suspended, input disabled");
}

// 播放结束后：恢复唤醒词检测，麦克风输入由 AudioInputTask 自动重新打开
void MusicPlayer::ResumeWakeWord() {
    if (!wake_word_was_running_) {
        return;
    }
    auto& app = Application::GetInstance();
    auto& audio_service = app.GetAudioService();
    audio_service.EnableWakeWordDetection(true);
    wake_word_was_running_ = false;
    ESP_LOGI(TAG, "Wake word resumed");
}
'@
if (-not $cc.Contains($cleanOld)) { throw "cleanOld not found" }
$cc = $cc.Replace($cleanOld, ($cleanOld + "`r`n" + $helper))

# (c) Play 中在 StartStream 前调用 Suspend
$playOld = @'
    StartStream(id);
    return true;
}
'@
$playNew = @'
    // 暂停唤醒词与麦克风输入，独占 I2S 以便重配到音乐采样率
    SuspendWakeWordAndInput();

    StartStream(id);
    return true;
}
'@
if (-not $cc.Contains($playOld)) { throw "playOld not found" }
$cc = $cc.Replace($playOld, $playNew)

# (d) OnMute(MUTE) 中调用 Resume
$muteOld = @'
        self.playing_ = false;
    }
'@
$muteNew = @'
        self.playing_ = false;
        // 恢复唤醒词检测，麦克风输入由 AudioInputTask 自动重新打开
        self.ResumeWakeWord();
    }
'@
if (-not $cc.Contains($muteOld)) { throw "muteOld not found" }
$cc = $cc.Replace($muteOld, $muteNew)

[IO.File]::WriteAllText($ccPath, $cc, $enc)
Write-Host "B2) cc OK"
Write-Host "PART B DONE"
