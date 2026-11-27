$ErrorActionPreference = 'Stop'
$path = 'E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\managed_components\chmorgan__esp-audio-player\audio_player.cpp'
$nl = "`n"
$text = [IO.File]::ReadAllText($path)

# 1) add esp_timer include
$incOld = '#include "esp_heap_caps.h"'
$incNew = '#include "esp_heap_caps.h"' + $nl + '#include "esp_timer.h"'
if (-not $text.Contains($incOld)) { Write-Output 'INC ANCHOR NOT FOUND'; exit 1 }
$text = $text.Replace($incOld, $incNew)

# 2) start timer before decode switch
$aOld = @(
'        DECODE_STATUS decode_status = DECODE_STATUS_ERROR;',
'',
'        switch(file_type) {'
) -join $nl
$aNew = @(
'        DECODE_STATUS decode_status = DECODE_STATUS_ERROR;',
'        static int s_dec_calls = 0;',
'        static uint32_t s_dec_sum_us = 0;',
'        static uint32_t s_dec_max_us = 0;',
'        uint32_t s_dec_t0 = (uint32_t)esp_timer_get_time();',
'',
'        switch(file_type) {'
) -join $nl
if (-not $text.Contains($aOld)) { Write-Output 'A ANCHOR NOT FOUND'; exit 1 }
$text = $text.Replace($aOld, $aNew)

# 3) stop timer after switch close
$bOld = @(
'        }',
'',
'        if(decode_status == DECODE_STATUS_CONTINUE)',
'        {'
) -join $nl
$bNew = @(
'        }',
'        uint32_t s_dec_t1 = (uint32_t)esp_timer_get_time();',
'        uint32_t s_dec_dur = s_dec_t1 - s_dec_t0;',
'        s_dec_sum_us += s_dec_dur;',
'        if (s_dec_dur > s_dec_max_us) s_dec_max_us = s_dec_dur;',
'        s_dec_calls++;',
'        if (s_dec_calls % 50 == 0) {',
'            ESP_LOGI(TAG, "DEC DIAG n=%d decode avg=%u max=%u us", s_dec_calls, s_dec_sum_us / 50, s_dec_max_us);',
'            s_dec_sum_us = 0;',
'            s_dec_max_us = 0;',
'        }',
'',
'        if(decode_status == DECODE_STATUS_CONTINUE)',
'        {'
) -join $nl
if (-not $text.Contains($bOld)) { Write-Output 'B ANCHOR NOT FOUND'; exit 1 }
$text = $text.Replace($bOld, $bNew)

[IO.File]::WriteAllText($path, $text, (New-Object System.Text.UTF8Encoding($false)))
Write-Output 'DEC DIAG PATCH OK'
