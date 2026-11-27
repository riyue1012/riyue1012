# fix_onmute.ps1 —— 修改 OnMute：UNMUTE 时主动进入音乐模式
$path = 'E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\music_player.cc'
$text = [IO.File]::ReadAllText($path)

$nl = [char]13 + [char]10  # music_player.cc 是 CRLF

$old = (@(
    '    }',
    '    // UNMUTE 时无需动作，StartMusic 在 OnClkSet 中进行',
    '    return ESP_OK;',
    '}'
) -join $nl)

$new = (@(
    '    } else {',
    '        // UNMUTE：每次播放前主动进入音乐模式，不能只依赖 OnClkSet。',
    '        // 原因：audio_player 组件会缓存上次的 i2s_format，若本次格式与上次相同，',
    '        // 就不会再回调 OnClkSet，导致 music_active_ 不被置位、WriteMusic 静默丢弃全部数据。',
    '        // MP3 固定 44100Hz，组件 force_stereo 固定 2 通道；若实际格式不同，OnClkSet 会再用真实格式重配。',
    '        codec->StartMusic(44100, 2);',
    '    }',
    '    return ESP_OK;',
    '}'
) -join $nl)

if ($text.Contains($old)) {
    $text = $text.Replace($old, $new)
    [IO.File]::WriteAllText($path, $text, (New-Object Text.UTF8Encoding($false)))
    Write-Output 'REPLACED OK'
} else {
    Write-Output 'OLD STRING NOT FOUND'
}
