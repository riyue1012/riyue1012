#ifndef _BOX_AUDIO_CODEC_H
#define _BOX_AUDIO_CODEC_H

#include "audio_codec.h"

#include <esp_codec_dev.h>
#include <esp_codec_dev_defaults.h>
#include <mutex>


class BoxAudioCodec : public AudioCodec {
private:
    const audio_codec_data_if_t* data_if_ = nullptr;
    const audio_codec_ctrl_if_t* out_ctrl_if_ = nullptr;
    const audio_codec_if_t* out_codec_if_ = nullptr;
    const audio_codec_ctrl_if_t* in_ctrl_if_ = nullptr;
    const audio_codec_if_t* in_codec_if_ = nullptr;
    const audio_codec_gpio_if_t* gpio_if_ = nullptr;

    esp_codec_dev_handle_t output_dev_ = nullptr;
    esp_codec_dev_handle_t input_dev_ = nullptr;
    std::mutex data_if_mutex_;

    // ===== 音乐模式状态 =====
    std::atomic<bool> music_active_{false};  // 是否处于音乐模式
    bool prev_output_enabled_ = false;   // 进入音乐模式前的语音输出使能状态
    bool prev_input_enabled_ = false;    // 进入音乐模式前的麦克风输入硬件使能状态
    bool prev_ww_running_ = false;       // 进入音乐模式前唤醒词检测是否运行
    bool prev_proc_running_ = false;     // 进入音乐模式前语音处理是否运行
    int music_sample_rate_ = 0;          // 音乐当前采样率
    int music_channels_ = 0;             // 音乐当前通道数（1=单声道 2=立体声）

    void CreateDuplexChannels(gpio_num_t mclk, gpio_num_t bclk, gpio_num_t ws, gpio_num_t dout, gpio_num_t din);
    void OpenOutputDevice(int sample_rate, int channels);  // 内部：按指定格式打开输出设备
    void CloseOutputDevice();                              // 内部：关闭输出设备
    void OpenInputDevice();                                // 内部：按语音格式打开麦克风输入设备

    virtual int Read(int16_t* dest, int samples) override;
    virtual int Write(const int16_t* data, int samples) override;

public:
    BoxAudioCodec(void* i2c_master_handle, int input_sample_rate, int output_sample_rate,
        gpio_num_t mclk, gpio_num_t bclk, gpio_num_t ws, gpio_num_t dout, gpio_num_t din,
        gpio_num_t pa_pin, uint8_t es8311_addr, uint8_t es7210_addr, bool input_reference);
    virtual ~BoxAudioCodec();

    virtual void SetOutputVolume(int volume) override;
    virtual void EnableInput(bool enable) override;
    virtual void EnableOutput(bool enable) override;

    // ===== 音乐模式实现 =====
    virtual void StartMusic(int sample_rate, int channels) override;
    virtual int WriteMusic(const void* data, int bytes) override;
    virtual void StopMusic() override;
    virtual bool IsMusicActive() const override { return music_active_; }
};

#endif // _BOX_AUDIO_CODEC_H
