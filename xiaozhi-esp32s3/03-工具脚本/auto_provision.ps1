# auto_provision.ps1 —— 完整自动配网（自动处理移动热点的临时关闭与重开）
param(
    [Parameter(Mandatory=$true)][string]$XiaozhiSsid
)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$gw = "192.168.4.1"

# ===== WinRT 异步辅助 =====
[Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager, Windows.Networking.NetworkOperators, ContentType=WindowsRuntime] | Out-Null
[Windows.Networking.Connectivity.NetworkInformation, Windows.Networking.Connectivity, ContentType=WindowsRuntime] | Out-Null
function Await($op, $resultType) {
    $m = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
        $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and
        $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
    $g = $m.MakeGenericMethod($resultType)
    $t = $g.Invoke($null, @($op))
    $t.Wait()
    $t.Result
}
function Get-TetherManager {
    $profile = [Windows.Networking.Connectivity.NetworkInformation]::GetInternetConnectionProfile()
    if ($null -eq $profile) { throw "未找到 Internet 连接配置" }
    [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::CreateFromConnectionProfile($profile)
}

# ===== 1) 临时关闭移动热点，释放 WLAN =====
$mgr = Get-TetherManager
$config = $mgr.GetCurrentAccessPointConfiguration()
$targetSsid = $config.Ssid
$targetPass = $config.Passphrase
if ($mgr.TetheringOperationalState -eq [Windows.Networking.NetworkOperators.TetheringOperationalState]::On) {
    Write-Output "临时关闭移动热点以释放 WLAN..."
    $r = Await ($mgr.StopTetheringAsync()) ([Windows.Networking.NetworkOperators.NetworkOperatorTetheringOperationResult])
    Write-Output ("停止结果: " + $r.Status)
    Start-Sleep -Seconds 3
}

try {
    # ===== 2) 生成开放网络 profile 并连接 =====
    $profileXml = @"
<?xml version="1.0"?>
<WLANProfile xmlns="http://www.microsoft.com/networking/WLAN/profile/v1">
  <name>$XiaozhiSsid</name>
  <SSIDConfig><SSID><name>$XiaozhiSsid</name></SSID></SSIDConfig>
  <connectionType>ESS</connectionType>
  <connectionMode>manual</connectionMode>
  <MSM><security>
    <authEncryption><authentication>open</authentication><encryption>none</encryption><useOneX>false</useOneX></authEncryption>
  </security></MSM>
</WLANProfile>
"@
    $profilePath = Join-Path $env:TEMP "xiaozhi_profile.xml"
    [IO.File]::WriteAllText($profilePath, $profileXml, (New-Object Text.UTF8Encoding($false)))
    netsh wlan add profile filename="$profilePath" user=all | Out-Null
    netsh wlan connect name="$XiaozhiSsid" ssid="$XiaozhiSsid" | Out-Null
    Write-Output "正在连接 $XiaozhiSsid ..."

    # ===== 3) 等待 192.168.4.x =====
    $ok = $false
    for ($i=0; $i -lt 25; $i++) {
        Start-Sleep -Seconds 1
        $ip = Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue | Where-Object { $_.IPAddress -like "192.168.4.*" }
        if ($ip) { $ok = $true; break }
    }
    if (-not $ok) { throw "未能从设备热点获取 192.168.4.x 地址" }
    Write-Output "已连接设备热点，本机地址: $($ip.IPAddress)"

    # ===== 4) 提交凭据 =====
    $body = @{ ssid = $targetSsid; password = $targetPass } | ConvertTo-Json -Compress
    $resp = Invoke-WebRequest -Uri "http://$gw/submit" -Method Post -Body $body -ContentType "application/json" -UseBasicParsing -TimeoutSec 15
    Write-Output "submit 响应: $($resp.Content)"
    if ($resp.Content -notmatch '"success":true') { throw "设备返回提交失败" }

    # ===== 5) 通知设备重启 =====
    try {
        $r2 = Invoke-WebRequest -Uri "http://$gw/reboot" -Method Post -UseBasicParsing -TimeoutSec 10
        Write-Output "reboot 响应: $($r2.Content)"
    } catch {
        Write-Output "reboot 请求已发出（连接随设备重启断开，正常）"
    }
}
finally {
    # ===== 6) 无论成败，重新开启移动热点，保证设备重启后能连上 riyue =====
    Start-Sleep -Seconds 2
    $mgr2 = Get-TetherManager
    if ($mgr2.TetheringOperationalState -ne [Windows.Networking.NetworkOperators.TetheringOperationalState]::On) {
        Write-Output "重新开启移动热点 riyue..."
        $r3 = Await ($mgr2.StartTetheringAsync()) ([Windows.Networking.NetworkOperators.NetworkOperatorTetheringOperationResult])
        Write-Output ("开启结果: " + $r3.Status)
    }
}
Write-Output "配网流程结束，设备将重启并连接 $targetSsid"
