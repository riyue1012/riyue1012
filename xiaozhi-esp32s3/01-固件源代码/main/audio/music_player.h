#ifndef MUSIC_PLAYER_H
#define MUSIC_PLAYER_H

#include <string>
#include <atomic>
#include <mutex>

#include "audio_player.h"
#include "audio_http_stream.h"
#include "music_resampler.h"  // 自研轻量重采样：任意输入率 -> 固定 24k（全双工保持 RX）

/**
 * @brief 音乐播放器（单例）
 *
 * 负责：通过电脑上自建的网易云非官方 API（NeteaseCloudMusicApi）按歌名
 * 联网搜索，解析出可播放的 MP3 直链，再用 esp-audio-player 以 HTTP 流方式
 * 解码播放，声音从设备喇叭输出。同时注册语音点歌 / 停止的 MCP 工具。
 *
 * 匿名（未登录）模式：仅能播放免费 / 可公开访问的歌曲（fee=0/8），
 * 版权 / VIP 歌曲取流会返回空 url，代码会自动跳过、继续尝试下一个候选。
 *
 * 说明：esp-audio-player 2.0.1 公共接口为单例模式，故本类不持有实例句柄，
 * 直接调用 audio_player_* 系列函数。
 * 音乐播放期间的麦克风输入硬件由 BoxAudioCodec 统一拦截 / 恢复，本类不再处理。
 */
class MusicPlayer {
public:
    static MusicPlayer& GetInstance();

    // 初始化：创建播放器并注册 MCP 工具（在 Application 启动阶段调用一次）
    void Initialize();

    // 按歌曲名 / 关键词联网搜索并播放第一首可播放匹配，成功返回 true
    bool Play(const std::string& keyword);

    // 停止当前播放
    void Stop();

    bool IsPlaying() const { return playing_.load(); }

private:
    MusicPlayer();

    audio_http_stream_handle_t http_stream_ = nullptr; // 当前 HTTP 流
    std::mutex state_mutex_;                           // 保护 http_stream_ / playing_
    std::atomic<bool> playing_{false};
    std::atomic<uint32_t> stop_generation_{0};

    // ===== 全双工重采样器：MP3 原始采样率 -> 固定 24k（内部含抗混叠+跨块队列）=====
    MusicPcmResampler pcm_resampler_;

    // 联网搜索并解析出第一首可播放歌曲的 MP3 直链（失败返回空串）
    std::string SearchPlayableUrl(const std::string& keyword, uint32_t generation);

    // 用完整 MP3 直链打开 HTTP 流并交给播放器
    bool StartStream(const std::string& stream_url, uint32_t generation);

    // 注册点歌 / 停止 MCP 工具
    void RegisterTools();

    // ===== esp-audio-player 底层回调（静态无捕获，可转 C 函数指针）=====
    static esp_err_t OnMute(AUDIO_PLAYER_MUTE_SETTING setting);
    static esp_err_t OnClkSet(uint32_t rate, uint32_t bits_cfg, i2s_slot_mode_t ch);
    static esp_err_t OnWrite(const void* buffer, size_t len, size_t* bytes_written, uint32_t timeout_ms);
};

#endif // MUSIC_PLAYER_H
