# =============================================================================
# flash_firmware.ps1 —— 把编译好的固件（含桌宠 assets 分区）烧录到 ESP32-S3
# 端口 COM8（CH340，已确认是 ESP32-S3 + 8MB PSRAM），波特率 460800
# 在当前归档的分区目录下用 @flash_args 一次性写入全部 6 个分区
# =============================================================================
$ErrorActionPreference = 'Stop'

$py    = "C:\Espressif\tools\python\v5.5.6\venv\Scripts\python.exe"
$build = Join-Path (Split-Path $PSScriptRoot -Parent) '04-编译固件\全套分区bin'
$log = Join-Path (Split-Path $PSScriptRoot -Parent) '06-文档与备份\关键日志\flash_log.txt'

Push-Location -LiteralPath $build
$ErrorActionPreference = 'Continue'
& $py -m esptool --chip esp32s3 --port COM8 --baud 115200 `
      --before default_reset --after hard_reset `
      write_flash "@flash_args" 2>&1 |
    ForEach-Object {
        if ($_ -is [System.Management.Automation.ErrorRecord]) { $_.Exception.Message }
        else { $_.ToString() }
    } | Tee-Object -FilePath $log
$code = $LASTEXITCODE
Pop-Location

"=== esptool exit code: $code ==="
exit $code
