# set_band_24.ps1 —— 把移动热点频段切换为 2.4GHz，让 ESP32 能扫描到
Add-Type -AssemblyName System.Runtime.WindowsRuntime
[Windows.Networking.Connectivity.NetworkInformation, Windows.Networking.Connectivity, ContentType=WindowsRuntime] | Out-Null
[Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager, Windows.Networking.NetworkOperators, ContentType=WindowsRuntime] | Out-Null

# 等待 IAsyncOperation<T>
function AwaitOp($op, $t) {
    $m = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
        $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and
        $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
    $g = $m.MakeGenericMethod($t)
    $task = $g.Invoke($null, @($op)); $task.Wait(); $task.Result
}
# 等待 IAsyncAction（无返回值）
function AwaitAction($op) {
    $m = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
        $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and
        $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncAction' } | Select-Object -First 1
    $task = $m.Invoke($null, @($op)); $task.Wait()
}

$c = [Windows.Networking.Connectivity.NetworkInformation]::GetInternetConnectionProfile()
$m = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::CreateFromConnectionProfile($c)

# 1) 读取当前配置，改 Band 为 2.4GHz
$cfg = $m.GetCurrentAccessPointConfiguration()
Write-Output ("修改前 Band: " + $cfg.Band)
$cfg.Band = [Windows.Networking.NetworkOperators.TetheringWiFiBand]::TwoPointFourGigahertz

# 2) 应用新配置
AwaitAction ($m.ConfigureAccessPointAsync($cfg))
Write-Output "已应用新配置"

# 3) 重启热点使频段生效
if ($m.TetheringOperationalState -eq [Windows.Networking.NetworkOperators.TetheringOperationalState]::On) {
    $r = AwaitOp ($m.StopTetheringAsync()) ([Windows.Networking.NetworkOperators.NetworkOperatorTetheringOperationResult])
    Write-Output ("停止热点: " + $r.Status)
    Start-Sleep -Seconds 3
}
$r2 = AwaitOp ($m.StartTetheringAsync()) ([Windows.Networking.NetworkOperators.NetworkOperatorTetheringOperationResult])
Write-Output ("启动热点: " + $r2.Status)
Start-Sleep -Seconds 3

# 4) 确认最终频段
$cfg2 = $m.GetCurrentAccessPointConfiguration()
Write-Output ("修改后 Band: " + $cfg2.Band)
Write-Output ("热点状态: " + $m.TetheringOperationalState)
