# add_selftest.ps1 —— 给 MusicPlayer 增加正弦波自检与诊断 MCP 工具
$f = "E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\main\audio\music_player.cc"
$enc = New-Object System.Text.UTF8Encoding($false)
$t = [IO.File]::ReadAllText($f)
$nl = "`r`n"

# 1) 增加 cmath 头文件（sinf）
$old1 = "#include <cctype>" + $nl + "#include <cJSON.h>"
$new1 = "#include <cctype>" + $nl + "#include <cmath>" + $nl + "#include <cJSON.h>"
if (-not $t.Contains($old1)) { throw "anchor1 not found" }
$t = $t.Replace($old1, $new1)

# 2) 在 Stop() 之后插入 SelfTest 实现
$old2 = "    audio_player_stop();" + $nl + "}" + $nl + $nl + "// ===== 底层回调 ====="
$selftest = @"
    audio_player_stop();
}

// ===== 诊断：内置正弦波走真实音乐播放路径，验证硬件链路 =====
void MusicPlayer::SelfTest() {
    auto codec = Board::GetInstance().GetAudioCodec();
    const int sample_rate = 24000;   // 自检采样率
    const int channels = 2;          // 立体声（与组件 force_stereo 一致）
    const int duration_s = 3;        // 持续 3 秒
    const float tone_freq = 440.0f;  // A4 标准音 440Hz
    const float pi = 3.14159265f;

    ESP_LOGI(TAG, "SelfTest begin: %dHz tone, %d seconds", (int)tone_freq, duration_s);
    codec->StartMusic(sample_rate, channels);

    const int frame_samples = 512;                 // 每帧每通道采样数
    int16_t buf[frame_samples * 2];                // 立体声缓冲
    int total_samples = sample_rate * duration_s;  // 总采样数
    int produced = 0;
    float phase = 0.0f;
    float phase_step = 2.0f * pi * tone_freq / sample_rate;  // 每个采样的相位增量

    while (produced < total_samples) {
        int cnt = frame_samples;
        if (produced + cnt > total_samples) {
            cnt = total_samples - produced;
        }
        for (int i = 0; i < cnt; ++i) {
            // 振幅取满量程约 1/3，避免削波且足够响亮
            int16_t v = (int16_t)(sinf(phase) * 12000.0f);
            phase += phase_step;
            if (phase > 2.0f * pi) {
                phase -= 2.0f * pi;
            }
            buf[i * 2] = v;       // 左声道
            buf[i * 2 + 1] = v;   // 右声道（相同数据）
        }
        codec->WriteMusic(buf, cnt * channels * (int)sizeof(int16_t));
        produced += cnt;
    }

    codec->StopMusic();
    ESP_LOGI(TAG, "SelfTest end");
}

// ===== 底层回调 =====
"@
$selftest = $selftest -replace "`r?`n", $nl
if (-not $t.Contains($old2)) { throw "anchor2 not found" }
$t = $t.Replace($old2, $selftest)

# 3) 在 RegisterTools 末尾注册诊断工具
$old3 = '            MusicPlayer::GetInstance().Stop();' + $nl + '            return std::string("Music stopped");' + $nl + '        });' + $nl + '}'
$new3 = '            MusicPlayer::GetInstance().Stop();' + $nl + '            return std::string("Music stopped");' + $nl + '        });' + $nl + $nl +
'    // 诊断工具：播放 440Hz 测试音，验证喇叭硬件链路' + $nl +
'    mcp.AddTool("diag.audio_test",' + $nl +
'        "Diagnostic only: play a 440Hz test tone for 3 seconds to verify the speaker hardware path.",' + $nl +
'        PropertyList(),' + $nl +
'        [](const PropertyList&) -> ReturnValue {' + $nl +
'            MusicPlayer::GetInstance().SelfTest();' + $nl +
'            return std::string("audio test done");' + $nl +
'        });' + $nl + '}'
if (-not $t.Contains($old3)) { throw "anchor3 not found" }
$t = $t.Replace($old3, $new3)

[IO.File]::WriteAllText($f, $t, $enc)
Write-Output "music_player.cc 自检代码注入完成"
