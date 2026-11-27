# =============================================================================
# setup_idf_env.ps1 —— 加载 ESP-IDF v5.5.6 环境（被其他脚本 dot-source 复用）
# 用法：. .\setup_idf_env.ps1
# =============================================================================
$IDF_PATH       = "C:\esp\v5.5.6\esp-idf"
$IDF_TOOLS_PATH = "C:\Espressif"
$VENV_PY        = "C:\Espressif\tools\python\v5.5.6\venv\Scripts\python.exe"

$env:IDF_PATH       = $IDF_PATH
$env:IDF_TOOLS_PATH = $IDF_TOOLS_PATH

# 解析 idf_tools.py 导出的工具路径与环境变量
$env:IDF_PYTHON_ENV_PATH = Split-Path (Split-Path $VENV_PY -Parent) -Parent
$previousErrorAction = $ErrorActionPreference
try {
    # Windows PowerShell 5 将原生程序写往 stderr 的诊断也包装为错误。
    $ErrorActionPreference = 'Continue'
    $raw = & $VENV_PY "$IDF_PATH\tools\idf_tools.py" export --format key-value 2>$null
    $exportCode = $LASTEXITCODE
} finally { $ErrorActionPreference = $previousErrorAction }
if ($exportCode) { throw "ESP-IDF 环境加载失败 ($exportCode)" }
foreach ($line in $raw) {
    if ($line -match '^\s*([A-Za-z0-9_]+)=(.*)$') {
        $k = $Matches[1]
        $v = $Matches[2]
        if ($k -eq "PATH") {
            $v = $v.Replace("%PATH%", "").Trim(';')
            $env:PATH = "$v;$env:PATH"
        } else {
            Set-Item -Path "env:$k" -Value $v
        }
    }
}
# venv 置于 PATH 最前
$env:PATH = "$(Split-Path $VENV_PY);$env:PATH"
