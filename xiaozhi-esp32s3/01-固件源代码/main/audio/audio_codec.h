#ifndef _AUDIO_CODEC_H
#define _AUDIO_CODEC_H

#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <driver/i2s_std.h>

#include <atomic>
#include <vector>
#include <string>
#include <functional>

#include "board.h"

#define AUDIO_CODEC_DMA_DESC_NUM 6
#define AUDIO_CODEC_DMA_FRAME_NUM 240
#define AUDIO_CODEC_DEFAULT_MIC_GAIN 37.5  // 从30.0改为37.5
//#define AUDIO_CODEC_DEFAULT_MIC_GAIN 30.0

class AudioCodec {
public:
    AudioCodec();
    virtual ~AudioCodec();

    virtual void SetOutputVolume(int volume);
    virtual void EnableInput(bool enable);
    virtual void EnableOutput(bool enable);

    virtual void OutputData(std::vector<int16_t>& data);
    virtual bool InputData(std::vector<int16_t>& data);
    virtual void Start();

    // ===== 音乐播放模式（与语音输出互斥，由 esp-audio-player 回调驱动）=====
    // 进入音乐模式：用指定采样率/通道重开输出设备，并临时屏蔽语音 Write
    virtual void StartMusic(int sample_rate, int channels) {}
    // 写入一段已解码的音乐 PCM（16bit），返回写入字节数
    virtual int WriteMusic(const void* data, int bytes) { return bytes; }
    // 退出音乐模式：关闭输出设备并恢复语音输出状态
    virtual void StopMusic() {}
    // 当前是否处于音乐模式
    virtual bool IsMusicActive() const { return false; }

    inline bool duplex() const { return duplex_; }
    inline bool input_reference() const { return input_reference_; }
    inline int input_sample_rate() const { return input_sample_rate_; }
    inline int output_sample_rate() const { return output_sample_rate_; }
    inline int input_channels() const { return input_channels_; }
    inline int output_channels() const { return output_channels_; }
    inline int output_volume() const { return output_volume_; }
    inline bool input_enabled() const { return input_enabled_; }
    inline bool output_enabled() const { return output_enabled_; }

protected:
    i2s_chan_handle_t tx_handle_ = nullptr;
    i2s_chan_handle_t rx_handle_ = nullptr;

    bool duplex_ = false;
    bool input_reference_ = false;
    std::atomic<bool> input_enabled_{false};
    std::atomic<bool> output_enabled_{false};
    int input_sample_rate_ = 0;
    int output_sample_rate_ = 0;
    int input_channels_ = 1;
    int output_channels_ = 1;
    int output_volume_ = 70;

    // 外部功放/放大器使能钩子：板级可覆盖（如经 IO 扩展芯片控制功放），默认无操作。
    // 音乐模式进入/退出时由 BoxAudioCodec 调用，确保音乐播放时功放处于使能状态。
    virtual void SetAmplifier(bool enable) {}

    virtual int Read(int16_t* dest, int samples) = 0;
    virtual int Write(const int16_t* data, int samples) = 0;
};

#endif // _AUDIO_CODEC_H
