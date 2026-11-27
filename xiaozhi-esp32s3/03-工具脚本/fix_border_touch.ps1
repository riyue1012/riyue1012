# fix_border_touch.ps1 —— 去除白色边框 + 提高触摸采样频率
$ErrorActionPreference = 'Stop'
$utf8NoBom = New-Object Text.UTF8Encoding($false)

# ============ 1) lcd_display.cc：两个分支的 content_ 都去掉默认边框 ============
$lcd = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\display\lcd_display.cc"
$t = [IO.File]::ReadAllText($lcd, [Text.Encoding]::UTF8)

$widthLine = '    lv_obj_set_style_border_width(content_, 0, 0);  /* 去除默认主题白色边框 */'

$p1 = [regex]'(    lv_obj_set_style_border_color\(content_, current_theme_\.border, 0\); // Border color for chat area)(\r?\n)'
$c1 = $p1.Matches($t).Count
$t = $p1.Replace($t, ('${1}' + "`n" + $widthLine + '${2}'), 1)

$p2 = [regex]'(    lv_obj_set_style_border_color\(content_, current_theme_\.border, 0\); // Border color for content)(\r?\n)'
$c2 = $p2.Matches($t).Count
$t = $p2.Replace($t, ('${1}' + "`n" + $widthLine + '${2}'), 1)

[IO.File]::WriteAllText($lcd, $t, $utf8NoBom)
"lcd_display 边框修复命中: chat-area=$c1 content=$c2"

# ============ 2) pet_avatar.cc：触摸读取定时器 30ms -> 10ms ============
$pet = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\display\pet_avatar.cc"
$u = [IO.File]::ReadAllText($pet, [Text.Encoding]::UTF8)

$insert =
    '    // 触摸读取定时器：默认周期 30ms，降到 10ms（100Hz 采样），拖动更跟手' + "`r`n" +
    '    lv_timer_t *read_timer = lv_indev_get_read_timer(indev_);' + "`r`n" +
    '    if (read_timer != nullptr) {' + "`r`n" +
    '        lv_timer_set_period(read_timer, 10);' + "`r`n" +
    '    }'

$p3 = [regex]'(    lv_indev_set_driver_data\(indev_, this\);)(\r?\n)'
$c3 = $p3.Matches($u).Count
$u = $p3.Replace($u, ('${1}' + "`r`n" + $insert + '${2}'), 1)

[IO.File]::WriteAllText($pet, $u, $utf8NoBom)
"pet_avatar 触摸采样修复命中: $c3"
