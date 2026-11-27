# Monitor TCP connections on local port 3000 to capture the device handshake state
$outFile = "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\tcp3000_monitor.txt"
"=== TCP 3000 monitor start " + (Get-Date).ToString("HH:mm:ss.fff") + " ===" | Out-File -FilePath $outFile -Encoding utf8
$endAt = (Get-Date).AddSeconds(45)
while ((Get-Date) -lt $endAt) {
    $now = (Get-Date).ToString("HH:mm:ss.fff")
    $conns = Get-NetTCPConnection -LocalPort 3000 -ErrorAction SilentlyContinue
    foreach ($c in $conns) {
        if ($c.State -ne "Listen") {
            $line = "{0}  {1}  remote={2}:{3}  local={4}" -f $now, $c.State, $c.RemoteAddress, $c.RemotePort, $c.LocalAddress
            $line | Out-File -FilePath $outFile -Append -Encoding utf8
        }
    }
    Start-Sleep -Milliseconds 300
}
"=== monitor end " + (Get-Date).ToString("HH:mm:ss.fff") + " ===" | Out-File -FilePath $outFile -Append -Encoding utf8
