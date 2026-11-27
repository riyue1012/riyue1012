$path = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\managed_components\78__esp-wifi-connect\wifi_station.cc"
$raw = [IO.File]::ReadAllText($path)
$nl = "`r`n"
if (-not $raw.Contains("`r`n")) { $nl = "`n" }

# 锚点1：扫描记录获取后，打印扫描到的所有 AP
$a1 = "    esp_wifi_scan_get_ap_records(&ap_num, ap_records);"
$d1 = $a1 + $nl +
"    ESP_LOGI(TAG, ""DIAG scan ap_num=%d"", ap_num);" + $nl +
"    for (int d=0; d<ap_num; d++) {" + $nl +
"        ESP_LOGI(TAG, ""DIAG found[%d] ssid=%s rssi=%d ch=%d"", d, (char*)ap_records[d].ssid, ap_records[d].rssi, ap_records[d].primary);" + $nl +
"    }"

# 锚点2：获取已保存列表后，打印
$a2 = "    auto ssid_list = ssid_manager.GetSsidList();"
$d2 = $a2 + $nl +
"    for (size_t d=0; d<ssid_list.size(); d++) {" + $nl +
"        ESP_LOGI(TAG, ""DIAG saved[%d] ssid=%s"", d, ssid_list[d].ssid.c_str());" + $nl +
"    }"

if ($raw.Contains("DIAG scan")) {
    Write-Output "诊断已存在，跳过插入"
} else {
    if (-not $raw.Contains($a1)) { throw "锚点1未找到" }
    if (-not $raw.Contains($a2)) { throw "锚点2未找到" }
    $raw = $raw.Replace($a1, $d1).Replace($a2, $d2)
    [IO.File]::WriteAllText($path, $raw, (New-Object Text.UTF8Encoding($false)))
    Write-Output ("换行: " + $(if($nl -eq "`r`n"){'CRLF'}else{'LF'}))
    Write-Output "诊断代码已插入"
}
