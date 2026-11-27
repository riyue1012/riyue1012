# reconfigure.ps1 —— 下载新依赖并做 cmake 配置
. "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\03-移植代码\setup_idf_env.ps1"
$PROJECT = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec"
Set-Location $PROJECT
$VENV_PY = "C:\Espressif\tools\python\v5.5.6\venv\Scripts\python.exe"
& $VENV_PY "$env:IDF_PATH\tools\idf.py" reconfigure
"idf.py reconfigure exit: $LASTEXITCODE"
