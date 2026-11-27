# High-frequency capture of all TCP states on port 3000
$outFile = "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\tcp3000_hf.txt"
"=== HF monitor start " + (Get-Date).ToString("HH:mm:ss.fff") + " ===" | Out-File -FilePath $outFile -Encoding utf8
$endAt = (Get-Date).AddSeconds(45)
$prev = ""
while ((Get-Date) -lt $endAt) {
    $now = (Get-Date).ToString("HH:mm:ss.fff")
    $conns = Get-NetTCPConnection -LocalPort 3000 -ErrorAction SilentlyContinue
    foreach ($c in $conns) {
        $sig = "{0}|{1}|{2}:{3}" -f $c.State, $c.LocalAddress, $c.RemoteAddress, $c.RemotePort
        if ($c.State -ne "Listen") {
            ("{0}  {1}" -f $now, $sig) | Out-File -FilePath $outFile -Append -Encoding utf8
        }
    }
    Start-Sleep -Milliseconds 200
}
"=== end " + (Get-Date).ToString("HH:mm:ss.fff") + " ===" | Out-File -FilePath $outFile -Append -Encoding utf8
