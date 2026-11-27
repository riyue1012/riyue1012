# -*- coding: utf-8 -*-
# 修复 Read：音乐模式下返回静音并按输入实时速率阻塞，避免 AudioInputTask 紧密循环占满 CPU 触发看门狗
$path = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\codecs\box_audio_codec.cc"
$text = [IO.File]::ReadAllText($path)

# 1) 顶部补充 freertos/task.h（vTaskDelay）
$incOld = '#include <esp_log.h>
#include <cstring>'
$incNew = '#include <esp_log.h>
#include <cstring>
#include "freertos/task.h"'
if ($text.Contains($incOld)) {
    $text = $text.Replace($incOld, $incNew)
    Write-Output "OK: include freertos/task.h"
} else {
    Write-Output "WARN: include 片段未找到（可能已存在）"
}

# 2) 替换 Read 函数
$readOld = @'
int BoxAudioCodec::Read(int16_t* dest, int samples) {
    if (music_active_) {
        // 音乐模式下输入硬件已关闭，返回静音数据，避免读取未打开的设备
        std::memset(dest, 0, samples * sizeof(int16_t));
        return samples;
    }
    if (input_enabled_) {
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_read(input_dev_, (void*)dest, samples * sizeof(int16_t)));
    }
    return samples;
}
'@

$readNew = @'
int BoxAudioCodec::Read(int16_t* dest, int samples) {
    if (music_active_) {
        // 音乐模式下输入硬件已关闭：填充静音，避免读取未打开的设备
        std::memset(dest, 0, samples * sizeof(int16_t));
        // 关键：按输入硬件的实时速率阻塞（samples 已含通道因子），
        // 让 AudioInputTask 按真实节拍推进，而不是立即返回形成紧密循环占满 CPU、
        // 导致 IDLE0 无法喂任务看门狗（task_wdt）
        int delay_ms = samples * 1000 / (input_sample_rate_ * input_channels_);
        if (delay_ms < 1) {
            delay_ms = 1;
        }
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
        return samples;
    }
    if (input_enabled_) {
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_read(input_dev_, (void*)dest, samples * sizeof(int16_t)));
    }
    return samples;
}
'@

if ($text.Contains($readOld)) {
    $text = $text.Replace($readOld, $readNew)
    [IO.File]::WriteAllText($path, $text, (New-Object Text.UTF8Encoding($false)))
    Write-Output "OK: Read 已改为静音+实时阻塞"
} else {
    Write-Output "ERROR: Read 片段未找到"
}
