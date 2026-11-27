# Independent TCP listener returning a LARGE response to test MTU/large-packet delivery to the device
$outFile = "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\tcp_listener_large_test.txt"
"=== large listener start " + (Get-Date).ToString("HH:mm:ss.fff") + " ===" | Out-File -FilePath $outFile -Encoding utf8
$listener = New-Object System.Net.Sockets.TcpListener([System.Net.IPAddress]::Any, 3000)
# Build a ~1200 byte JSON body to mimic a real search response
$pad = "A" * 1150
$body = "{""result"":""" + $pad + """}"
try {
    $listener.Start()
    "listener started, body length=" + $body.Length | Out-File -FilePath $outFile -Append -Encoding utf8
    $endAt = (Get-Date).AddSeconds(40)
    while ((Get-Date) -lt $endAt) {
        if ($listener.Pending()) {
            $client = $listener.AcceptTcpClient()
            $remote = $client.Client.RemoteEndPoint.ToString()
            "CONNECTION from $remote" | Out-File -FilePath $outFile -Append -Encoding utf8
            $stream = $client.GetStream()
            $client.ReceiveTimeout = 5000
            $buf = New-Object byte[] 4096
            try {
                $n = $stream.Read($buf, 0, $buf.Length)
                "RECEIVED request $n bytes" | Out-File -FilePath $outFile -Append -Encoding utf8
                $resp = "HTTP/1.1 200 OK`r`nContent-Type: application/json`r`nContent-Length: " + $body.Length + "`r`nConnection: close`r`n`r`n" + $body
                $respBytes = [Text.Encoding]::ASCII.GetBytes($resp)
                $stream.Write($respBytes, 0, $respBytes.Length)
                "SENT large response total " + $respBytes.Length + " bytes" | Out-File -FilePath $outFile -Append -Encoding utf8
            } catch {
                "ERROR: " + $_.Exception.Message | Out-File -FilePath $outFile -Append -Encoding utf8
            }
            Start-Sleep -Milliseconds 500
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
