Add-Type -AssemblyName System.Runtime.WindowsRuntime
[Windows.Networking.Connectivity.NetworkInformation, Windows.Networking.Connectivity, ContentType=WindowsRuntime] | Out-Null
[Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager, Windows.Networking.NetworkOperators, ContentType=WindowsRuntime] | Out-Null
$c = [Windows.Networking.Connectivity.NetworkInformation]::GetInternetConnectionProfile()
$m = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::CreateFromConnectionProfile($c)
$cfg = $m.GetCurrentAccessPointConfiguration()
Write-Output ("SSID: " + $cfg.Ssid)
Write-Output ("Band: " + $cfg.Band)
Write-Output ("Authentication: " + $cfg.Authentication)
