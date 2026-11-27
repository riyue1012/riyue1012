# fix_spiffs_gen.ps1 —— 让打包脚本本地优先使用 LVGLImage.py，不再因 GitHub 下载挂起
$f = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\managed_components\espressif__esp_mmap_assets\py_tool\spiffs_assets_gen.py"
$text = [IO.File]::ReadAllText($f, [Text.Encoding]::UTF8)
$nl = "`n"

# ---- 1) 清空 target 时保留 lvgl_image_converter 目录 ----
$old1 = '    for filename in os.listdir(target_path):' + $nl +
        '        file_path = os.path.join(target_path, filename)' + $nl +
        '        if os.path.isfile(file_path) or os.path.islink(file_path):' + $nl +
        '            os.unlink(file_path)' + $nl +
        '        elif os.path.isdir(file_path):' + $nl +
        '            shutil.rmtree(file_path)'
$new1 = '    for filename in os.listdir(target_path):' + $nl +
        '        if filename == ''lvgl_image_converter'':' + $nl +
        '            # 保留本地预置的转换脚本，避免被清空后重新联网下载导致挂起' + $nl +
        '            continue' + $nl +
        '        file_path = os.path.join(target_path, filename)' + $nl +
        '        if os.path.isfile(file_path) or os.path.islink(file_path):' + $nl +
        '            os.unlink(file_path)' + $nl +
        '        elif os.path.isdir(file_path):' + $nl +
        '            shutil.rmtree(file_path)'
$c1 = ([regex]::Matches($text, [regex]::Escape($old1))).Count
$text = $text.Replace($old1, $new1)
"清空逻辑修复: $c1 处"

# ---- 2) v9 处理：本地优先复制 LVGLImage.py，再走原下载函数（文件已存在会直接返回）----
$old2 = "    convert_file = os.path.join(convert_path, 'LVGLImage.py')" + $nl +
        "    lvgl_image_url = 'https://raw.githubusercontent.com/lvgl/lvgl/master/scripts/LVGLImage.py'" + $nl +
        $nl +
        '    download_v9_script(url=lvgl_image_url, destination=convert_file)'
$new2 = "    convert_file = os.path.join(convert_path, 'LVGLImage.py')" + $nl +
        "    lvgl_image_url = 'https://raw.githubusercontent.com/lvgl/lvgl/master/scripts/LVGLImage.py'" + $nl +
        $nl +
        '    # 本地优先：工程内已有 LVGL 自带转换脚本时直接复制，避免联网下载在国内网络挂起' + $nl +
        '    if not (os.path.exists(convert_file) and os.path.getsize(convert_file) > 0):' + $nl +
        "        _project_dir = config_data.get('project_dir', '')" + $nl +
        '        for _cand in (' + $nl +
        "            os.path.join(_project_dir, 'managed_components', 'lvgl__lvgl', 'scripts', 'LVGLImage.py')," + $nl +
        "            os.path.join(_project_dir, 'managed_components', 'lvgl', 'scripts', 'LVGLImage.py')," + $nl +
        '        ):' + $nl +
        '            if os.path.exists(_cand) and os.path.getsize(_cand) > 0:' + $nl +
        '                os.makedirs(os.path.dirname(convert_file), exist_ok=True)' + $nl +
        '                shutil.copyfile(_cand, convert_file)' + $nl +
        "                print('Use local LVGLImage.py:', _cand)" + $nl +
        '                break' + $nl +
        $nl +
        '    download_v9_script(url=lvgl_image_url, destination=convert_file)'
$c2 = ([regex]::Matches($text, [regex]::Escape($old2))).Count
$text = $text.Replace($old2, $new2)
"v9 本地优先修复: $c2 处"

$utf8NoBom = New-Object Text.UTF8Encoding($false)
[IO.File]::WriteAllText($f, $text, $utf8NoBom)
"写回完成"
