$ErrorActionPreference = 'Stop'
$path = 'E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\music_player.cc'
$nl = "`r`n"
$text = [IO.File]::ReadAllText($path)

$oldLines = @(
'    int out_bytes = self.pcm_resampler_.Process(',
'        static_cast<const int16_t*>(buffer), static_cast<int>(len));',
'    int written = 0;',
'    if (out_bytes > 0) {',
'        written = codec->WriteMusic(self.pcm_resampler_.out_data(), out_bytes);',
'    }'
)
$old = $oldLines -join $nl

$newLines = @(
'    // DIAG: measure resample vs I2S write latency to locate stutter',
'    static int s_diag_calls = 0;',
'    static uint32_t s_sum_resample_us = 0;',
'    static uint32_t s_max_resample_us = 0;',
'    static uint32_t s_sum_write_us = 0;',
'    static uint32_t s_max_write_us = 0;',
'    uint32_t s_t0 = (uint32_t)esp_timer_get_time();',
'    int out_bytes = self.pcm_resampler_.Process(',
'        static_cast<const int16_t*>(buffer), static_cast<int>(len));',
'    uint32_t s_t1 = (uint32_t)esp_timer_get_time();',
'    int written = 0;',
'    if (out_bytes > 0) {',
'        written = codec->WriteMusic(self.pcm_resampler_.out_data(), out_bytes);',
'    }',
'    uint32_t s_t2 = (uint32_t)esp_timer_get_time();',
'    uint32_t s_resample_us = s_t1 - s_t0;',
'    uint32_t s_write_us = s_t2 - s_t1;',
'    s_sum_resample_us += s_resample_us;',
'    s_sum_write_us += s_write_us;',
'    if (s_resample_us > s_max_resample_us) s_max_resample_us = s_resample_us;',
'    if (s_write_us > s_max_write_us) s_max_write_us = s_write_us;',
'    s_diag_calls++;',
'    if (s_diag_calls % 50 == 0) {',
'        ESP_LOGI(TAG, "DIAG n=%d resample avg=%u max=%u us | write avg=%u max=%u us",',
'            s_diag_calls, s_sum_resample_us / 50, s_max_resample_us,',
'            s_sum_write_us / 50, s_max_write_us);',
'        s_sum_resample_us = 0;',
'        s_sum_write_us = 0;',
'        s_max_resample_us = 0;',
'        s_max_write_us = 0;',
'    }'
)
$new = $newLines -join $nl

if (-not $text.Contains($old)) { Write-Output 'OLD BLOCK NOT FOUND'; exit 1 }
$text = $text.Replace($old, $new)
[IO.File]::WriteAllText($path, $text, (New-Object System.Text.UTF8Encoding($false)))
Write-Output 'DIAG PATCH OK'
