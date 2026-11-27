$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
. (Join-Path $PSScriptRoot 'setup_idf_env.ps1')
$env:PYTHONUTF8 = '1'
Push-Location (Join-Path $root '01-固件源代码')
try {
    & $VENV_PY "$IDF_PATH/tools/idf.py" build
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    $package = Join-Path $root '04-编译固件/全套分区bin'
    $partitions = Get-Content -LiteralPath 'build/flash_args' | ForEach-Object {
        if ($_ -match '^0x[\da-fA-F]+\s+(.+)$') { $Matches[1].Trim() }
    }
    if ($partitions -notcontains 'xiaozhi.bin') { throw '未找到应用分区' }
    foreach ($file in (@($partitions) + 'flash_args')) {
        $dest = Join-Path $package $file
        [IO.Directory]::CreateDirectory((Split-Path $dest -Parent)) | Out-Null
        Copy-Item -LiteralPath (Join-Path 'build' $file) -Destination $dest -Force
    }
} finally { Pop-Location }