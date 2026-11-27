# fix_startmusic_fastpath.ps1 —— StartMusic 开头加幂等快路径
$path = 'E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\codecs\box_audio_codec.cc'
$text = [IO.File]::ReadAllText($path)
$nl = [char]13 + [char]13  # 占位，下面修正
$nl = [char]13 + [char]10  # box_audio_codec.cc 是 CRLF

$old = (@(
    'void BoxAudioCodec::StartMusic(int sample_rate, int channels) {',
    '    // === 第1步（不持锁）：先停止上层音频输入任务，确保它不再读取 I2S RX，'
) -join $nl)

$new = (@(
    'void BoxAudioCodec::StartMusic(int sample_rate, int channels) {',
    '    // 幂等快路径：已在音乐模式且格式相同，直接返回，避免重复停止任务和 150ms 等待',
    '    if (music_active_ && music_sample_rate_ == sample_rate && music_channels_ == channels) {',
    '        return;',
    '    }',
    '    // === 第1步（不持锁）：先停止上层音频输入任务，确保它不再读取 I2S RX，'
) -join $nl)

if ($text.Contains($old)) {
    $text = $text.Replace($old, $new)
    [IO.File]::WriteAllText($path, $text, (New-Object Text.UTF8Encoding($false)))
    Write-Output 'REPLACED OK'
} else {
    Write-Output 'OLD STRING NOT FOUND'
}
