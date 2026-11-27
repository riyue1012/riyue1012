# hotspot_control.ps1 —— 通过 WinRT API 查看/开启 Windows 移动热点
[Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager, Windows.Networking.NetworkOperators, ContentType = WindowsRuntime] | Out-Null
[Windows.Networking.Connectivity.NetworkInformation, Windows.Networking.Connectivity, ContentType = WindowsRuntime] | Out-Null

# 异步等待辅助：把 WinRT IAsyncOperation 转成可等待的 Task
Add-Type -AssemblyName System.Runtime.WindowsRuntime
function Await($winRtAsync, $resultType) {
    $asTask = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
        $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and
        $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
    } | Select-Object -First 1
    $generic = $asTask.MakeGenericMethod($resultType)
    $task = $generic.Invoke($null, @($winRtAsync))
    $task.Wait()
    $task.Result
}

# 找到当前用于上网的连接配置
$connection = [Windows.Networking.Connectivity.NetworkInformation]::GetInternetConnectionProfile()
if ($null -eq $connection) {
    Write-Output "未找到 Internet 连接配置，无法管理热点"
    exit 1
}
Write-Output ("上游联网配置: " + $connection.ProfileName)

$manager = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::CreateFromConnectionProfile($connection)
Write-Output ("热点运行状态: " + $manager.TetheringOperationalState)
Write-Output ("客户端数量: " + $manager.ClientCount)

# 读取热点 SSID/密码
$config = $manager.GetCurrentAccessPointConfiguration()
Write-Output ("热点 SSID: " + $config.Ssid)
Write-Output ("热点密码: " + $config.Passphrase)

# 若未开启，则启动热点
if ($manager.TetheringOperationalState -ne [Windows.Networking.NetworkOperators.TetheringOperationalState]::On) {
    Write-Output "热点未开启，正在启动..."
    $op = $manager.StartTetheringAsync()
    $result = Await $op ([Windows.Networking.NetworkOperators.NetworkOperatorTetheringOperationResult])
    Write-Output ("启动结果状态: " + $result.Status)
    if ($result.AdditionalErrorMessage) { Write-Output ("附加错误: " + $result.AdditionalErrorMessage) }
    Start-Sleep -Seconds 3
    Write-Output ("启动后状态: " + $manager.TetheringOperationalState)
} else {
    Write-Output "热点已在广播，无需操作"
}
