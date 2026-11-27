# apply_background.ps1 —— 在 lcd_display.cc 集成全屏背景图并让状态/聊天区透明
$f = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\display\lcd_display.cc"
$text = [IO.File]::ReadAllText($f, [Text.Encoding]::UTF8)
$nl = "`r`n"

# ---- 1) container_ 背景图（两个 SetupUI 的三行块，共 2 处）----
$old1 = '    lv_obj_set_style_pad_row(container_, 0, 0);' + $nl +
        '    lv_obj_set_style_bg_color(container_, current_theme_.background, 0);' + $nl +
        '    lv_obj_set_style_border_color(container_, current_theme_.border, 0);'
$new1 = '    lv_obj_set_style_pad_row(container_, 0, 0);' + $nl +
        '    lv_obj_set_style_bg_color(container_, current_theme_.background, 0);' + $nl +
        '    /* 全屏背景图：图片本身已是 480x320，原始尺寸居中即铺满整个容器 */' + $nl +
        '    lv_obj_set_style_bg_image_src(container_, &background_image, 0);' + $nl +
        '    lv_obj_set_style_border_color(container_, current_theme_.border, 0);'
$c1 = ([regex]::Matches($text, [regex]::Escape($old1))).Count
$text = $text.Replace($old1, $new1)
"container 背景图替换: $c1 处"

# ---- 2) 先处理第一个 SetupUI 带注释的 content 行（1 处）----
$old3 = 'lv_obj_set_style_bg_color(content_, current_theme_.chat_background, 0); // Background for chat area'
$new3 = 'lv_obj_set_style_bg_color(content_, current_theme_.chat_background, 0);' + $nl +
        '    lv_obj_set_style_bg_opa(content_, LV_OPA_TRANSP, 0);  /* 聊天区透明，露出全屏背景图 */'
$c3 = ([regex]::Matches($text, [regex]::Escape($old3))).Count
$text = $text.Replace($old3, $new3)
"content 带注释行替换: $c3 处"

# ---- 3) status_bar_ 透明（3 处：两个 SetupUI + SetTheme，SetTheme 处同样保持透明）----
$old2 = 'lv_obj_set_style_bg_color(status_bar_, current_theme_.background, 0);'
$new2 = 'lv_obj_set_style_bg_color(status_bar_, current_theme_.background, 0);' + $nl +
        '    lv_obj_set_style_bg_opa(status_bar_, LV_OPA_TRANSP, 0);  /* 状态栏透明，露出全屏背景图 */'
$c2 = ([regex]::Matches($text, [regex]::Escape($old2))).Count
$text = $text.Replace($old2, $new2)
"status_bar 透明替换: $c2 处"

# ---- 4) 其余 content 核心行（2 处：第二个 SetupUI + SetTheme）----
$old4 = 'lv_obj_set_style_bg_color(content_, current_theme_.chat_background, 0);'
$new4 = 'lv_obj_set_style_bg_color(content_, current_theme_.chat_background, 0);' + $nl +
        '    lv_obj_set_style_bg_opa(content_, LV_OPA_TRANSP, 0);  /* 聊天区透明，露出全屏背景图 */'
$c4 = ([regex]::Matches($text, [regex]::Escape($old4))).Count
$text = $text.Replace($old4, $new4)
"content 其余透明替换: $c4 处"

# ---- 写回（UTF-8 无 BOM）----
$utf8NoBom = New-Object Text.UTF8Encoding($false)
[IO.File]::WriteAllText($f, $text, $utf8NoBom)
"写回完成"
