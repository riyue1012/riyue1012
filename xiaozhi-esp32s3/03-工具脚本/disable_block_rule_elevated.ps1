# Elevated action: disable the inbound block rule that is preventing the Xiaozhi device
$ruleName = "{C5273C1D-59E1-40D0-A3C1-6456DC040D8B}"
$resultFile = "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\disable_rule_result.txt"
try {
    Disable-NetFirewallRule -Name $ruleName -ErrorAction Stop
    $check = Get-NetFirewallRule -Name $ruleName
    "SUCCESS Enabled=" + $check.Enabled | Out-File -FilePath $resultFile -Encoding utf8
} catch {
    "FAIL " + $_.Exception.Message | Out-File -FilePath $resultFile -Encoding utf8
}
