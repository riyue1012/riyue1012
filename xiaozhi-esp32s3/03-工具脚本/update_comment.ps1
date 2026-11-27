$path = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\music_player.cc"
$raw = [IO.File]::ReadAllText($path)
# 检测换行符
$nl = "`r`n"
if (-not $raw.Contains("`r`n")) { $nl = "`n" }
$lines = $raw -split "`r?`n"
# 替换索引 13 的旧注释
$lines[13] = "// 设备通过电脑移动热点 riyue 接入（192.168.137.x），用热点网关 192.168.137.1 访问 Navidrome"
$out = [string]::Join($nl, $lines)
[IO.File]::WriteAllText($path, $out, (New-Object Text.UTF8Encoding($false)))
Write-Output ("换行符: " + $(if($nl -eq "`r`n"){'CRLF'}else{'LF'}))
Write-Output "第13行已替换为:"
Write-Output $lines[13]
