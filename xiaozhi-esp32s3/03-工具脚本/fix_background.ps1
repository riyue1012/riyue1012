# fix_background.ps1 —— 用 LF 换行精确修复：去重 + 插入 container 背景图
$f = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\display\lcd_display.cc"
$text = [IO.File]::ReadAllText($f, [Text.Encoding]::UTF8)
$nl = "`n"

# ---- 1) 删除第一个 SetupUI 连续重复的 content 透明行（2 行 -> 1 行）----
$dup = '    lv_obj_set_style_bg_opa(content_, LV_OPA_TRANSP, 0);  /* 聊天区透明，露出全屏背景图 */'
$oldDup = $dup + $nl + $dup
$cDup = ([regex]::Matches($text, [regex]::Escape($oldDup))).Count
$text = $text.Replace($oldDup, $dup)
"去重: $cDup 处"

# ---- 2) 两个 SetupUI 的 container 插入背景图（pad_row 上下文，SetTheme 无此组合）----
$oldC = '    lv_obj_set_style_pad_row(container_, 0, 0);' + $nl +
        '    lv_obj_set_style_bg_color(container_, current_theme_.background, 0);'
$newC = '    lv_obj_set_style_pad_row(container_, 0, 0);' + $nl +
        '    lv_obj_set_style_bg_color(container_, current_theme_.background, 0);' + $nl +
        '    /* 全屏背景图：图片本身已是 480x320，原始尺寸居中即铺满整个容器 */' + $nl +
        '    lv_obj_set_style_bg_image_src(container_, &background_image, 0);'
$cC = ([regex]::Matches($text, [regex]::Escape($oldC))).Count
$text = $text.Replace($oldC, $newC)
"container 背景图插入: $cC 处"

$utf8NoBom = New-Object Text.UTF8Encoding($false)
[IO.File]::WriteAllText($f, $text, $utf8NoBom)
"写回完成"
