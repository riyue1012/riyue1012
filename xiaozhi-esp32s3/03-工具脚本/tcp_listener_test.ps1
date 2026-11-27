# Independent TCP listener on port 3000 to determine whether the device can reach the PC
$outFile = "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\tcp_listener_test.txt"
"=== listener start " + (Get-Date).ToString("HH:mm:ss.fff") + " ===" | Out-File -FilePath $outFile -Encoding utf8
$listener = New-Object System.Net.Sockets.TcpListener([System.Net.IPAddress]::Any, 3000)
try {
    $listener.Start()
    "listener started on 0.0.0.0:3000" | Out-File -FilePath $outFile -Append -Encoding utf8
    $endAt = (Get-Date).AddSeconds(40)
    while ((Get-Date) -lt $endAt) {
        if ($listener.Pending()) {
            $client = $listener.AcceptTcpClient()
            $remote = $client.Client.RemoteEndPoint.ToString()
            $acceptTime = (Get-Date).ToString("HH:mm:ss.fff")
            "CONNECTION from $remote at $acceptTime" | Out-File -FilePath $outFile -Append -Encoding utf8
            $stream = $client.GetStream()
            $client.ReceiveTimeout = 5000
            $buf = New-Object byte[] 4096
            try {
                $n = $stream.Read($buf, 0, $buf.Length)
                $got = [System.Text.Encoding]::ASCII.GetString($buf, 0, $n)
                "RECEIVED $n bytes:" | Out-File -FilePath $outFile -Append -Encoding utf8
                $got | Out-File -FilePath $outFile -Append -Encoding utf8
                # Send a minimal valid HTTP response so the device gets something
                $resp = "HTTP/1.1 200 OK`r`nContent-Length: 2`r`nConnection: close`r`n`r`n{}"
                $respBytes = [System.Text.Encoding]::ASCII.GetBytes($resp)
                $stream.Write($respBytes, 0, $respBytes.Length)
                "SENT test HTTP response" | Out-File -FilePath $outFile -Append -Encoding utf8
            } catch {
                "READ ERROR: " + $_.Exception.Message | Out-File -FilePath $outFile -Append -Encoding utf8
            }
            $client.Close()
        } else {
            Start-Sleep -Milliseconds 200
        }
    }
} catch {
    "LISTENER ERROR: " + $_.Exception.Message | Out-File -FilePath $outFile -Append -Encoding utf8
} finally {
    $listener.Stop()
    "=== listener end " + (Get-Date).ToString("HH:mm:ss.fff") + " ===" | Out-File -FilePath $outFile -Append -Encoding utf8
}
