# Listener that replays the real node search response (large) to test device reception
$outFile = "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\tcp_replay_test.txt"
$bodyFile = "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\real_search_body.json"
$body = [IO.File]::ReadAllBytes($bodyFile)
"=== replay listener start " + (Get-Date).ToString("HH:mm:ss.fff") + " body=" + $body.Length + " ===" | Out-File -FilePath $outFile -Encoding utf8
$listener = New-Object System.Net.Sockets.TcpListener([System.Net.IPAddress]::Any, 3000)
try {
    $listener.Start()
    $endAt = (Get-Date).AddSeconds(40)
    while ((Get-Date) -lt $endAt) {
        if ($listener.Pending()) {
            $client = $listener.AcceptTcpClient()
            "CONNECTION from " + $client.Client.RemoteEndPoint | Out-File -FilePath $outFile -Append -Encoding utf8
            $stream = $client.GetStream()
            $client.ReceiveTimeout = 5000
            $buf = New-Object byte[] 4096
            try {
                $n = $stream.Read($buf, 0, $buf.Length)
                "RECEIVED request $n bytes" | Out-File -FilePath $outFile -Append -Encoding utf8
                $header = "HTTP/1.1 200 OK`r`nContent-Type: application/json; charset=utf-8`r`nContent-Length: " + $body.Length + "`r`nConnection: close`r`n`r`n"
                $headerBytes = [Text.Encoding]::ASCII.GetBytes($header)
                $stream.Write($headerBytes, 0, $headerBytes.Length)
                $stream.Write($body, 0, $body.Length)
                "SENT header " + $headerBytes.Length + " + body " + $body.Length | Out-File -FilePath $outFile -Append -Encoding utf8
            } catch {
                "ERROR: " + $_.Exception.Message | Out-File -FilePath $outFile -Append -Encoding utf8
            }
            Start-Sleep -Milliseconds 800
            $client.Close()
        } else {
            Start-Sleep -Milliseconds 200
        }
    }
} catch {
    "LISTENER ERROR: " + $_.Exception.Message | Out-File -FilePath $outFile -Append -Encoding utf8
} finally {
    $listener.Stop()
    "=== end " + (Get-Date).ToString("HH:mm:ss.fff") + " ===" | Out-File -FilePath $outFile -Append -Encoding utf8
}
