$ErrorActionPreference = "Stop"
$out = "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\add_port_rule_result.txt"
try {
  $existing = Get-NetFirewallRule -DisplayName "Xiaozhi Netease API Port 3000" -ErrorAction SilentlyContinue
  if (-not $existing) {
    New-NetFirewallRule -DisplayName "Xiaozhi Netease API Port 3000" -Direction Inbound -Action Allow -Protocol TCP -LocalPort 3000 -Profile Any | Out-Null
    "CREATED" | Out-File -FilePath $out -Encoding utf8
  } else {
    "ALREADY_EXISTS" | Out-File -FilePath $out -Encoding utf8
  }
  $check = Get-NetFirewallRule -DisplayName "Xiaozhi Netease API Port 3000" -ErrorAction SilentlyContinue
  ("ENABLED=" + $check.Enabled + " PROFILE=" + $check.Profile + " ACTION=" + $check.Action) | Out-File -FilePath $out -Append -Encoding utf8
} catch {
  ("ERROR: " + $_.Exception.Message) | Out-File -FilePath $out -Encoding utf8
}
