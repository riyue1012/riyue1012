$dir = "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\05-音乐方案\netease-api"
$unikey = [IO.File]::ReadAllText("$dir\qr_key.txt").Trim()
$statusFile = "$dir\poll_result.txt"
$logFile = "$dir\poll_log.txt"
[IO.File]::WriteAllText($statusFile, "running", (New-Object Text.UTF8Encoding($false)))
[IO.File]::WriteAllText($logFile, "", (New-Object Text.UTF8Encoding($false)))

$success = $false
for ($i = 0; $i -lt 30; $i++) {
  $ts = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
  try {
    $r = Invoke-RestMethod -Uri ("http://localhost:3000/login/qr/client?key=$unikey&timestamp=$ts") -Method Get -TimeoutSec 15
    $msg = "[$i] code=$($r.code)"
    [IO.File]::AppendAllText($logFile, $msg + "`n", (New-Object Text.UTF8Encoding($false)))
    switch ($r.code) {
      800 { Start-Sleep 4 }
      801 { Start-Sleep 4 }
      802 {
        [IO.File]::WriteAllText("$dir\netease_cookie.txt", $r.data.cookie, (New-Object Text.UTF8Encoding($false)))
        [IO.File]::WriteAllText($statusFile, "success", (New-Object Text.UTF8Encoding($false)))
        $success = $true
      }
      803 {
        [IO.File]::WriteAllText($statusFile, "expired", (New-Object Text.UTF8Encoding($false)))
      }
    }
  } catch {
    [IO.File]::AppendAllText($logFile, "[$i] err $($_.Exception.Message)`n", (New-Object Text.UTF8Encoding($false)))
    Start-Sleep 4
  }
  if ($success) { break }
  if ($r.code -eq 803) { break }
}
if (-not $success -and ([IO.File]::ReadAllText($statusFile) -eq "running")) {
  [IO.File]::WriteAllText($statusFile, "timeout", (New-Object Text.UTF8Encoding($false)))
}
