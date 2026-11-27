// music_resampler.h
// ============================================================================
// 轻量立体声 PCM 重采样器：把任意输入采样率的 MP3 解码 PCM 统一转到 24kHz。
//
// 背景：ESP32-S3 全双工模式下，TX(喇叭) 与 RX(麦克风) 共享 I2S 时钟，
//       RX 因唤醒词/AFE 需要固定 24kHz，所以 TX 也必须是 24kHz。
//       而 MP3 原始采样率多为 44.1k/48k，必须在送入喇叭前软件重采样到 24k。
//
// 算法（左右声道各自独立、状态连续）：
//   1) 二阶 Butterworth 低通（RBJ biquad）做抗混叠，滤掉会折叠进 12kHz
//      以内的高频成分；
//   2) 线性插值把采样率改到 24k；用一个很小的“待插值样本队列”处理跨块
//      边界，保证相位连续、不丢样本、不产生负索引。
//
// 设计目标：零外部依赖、数值稳定、CPU/内存开销小，音质满足小喇叭音乐播放。
// ============================================================================
#ifndef MUSIC_RESAMPLER_H
#define MUSIC_RESAMPLER_H

#include <cstdint>
#include <cmath>
#include <vector>
#include "psram_allocator.h"
#include <algorithm>

class MusicPcmResampler {
public:
    static constexpr int kOutRate = 24000;   // 固定输出采样率（与 RX 一致）

    // 输入采样率变化（或首次）时调用：重算低通系数、清空所有状态
    void Configure(int in_rate) {
        if (in_rate <= 0) {
            Reset();
            return;
        }
        in_rate_ = in_rate;
        // 24k 输入直接旁路，无需滤波/重采样
        bypass_ = (in_rate == kOutRate);

        if (!bypass_) {
            // 抗混叠截止频率：优先取约 9.6kHz(0.40*24k)，
            // 若输入采样率更低，则不超过输入奈奎斯特的 0.9 倍
            float fc = 0.40f * static_cast<float>(kOutRate);
            float fc_limit = 0.45f * static_cast<float>(in_rate);
            if (fc > fc_limit) fc = fc_limit;

            // ---- RBJ 二阶低通系数（在输入采样率域设计）----
            const float pi = 3.14159265358979f;
            float w0 = 2.0f * pi * fc / static_cast<float>(in_rate);
            float cosw = cosf(w0);
            float sinw = sinf(w0);
            float Q = 0.70710678f;                 // Butterworth 品质因数
            float alpha = sinw / (2.0f * Q);
            float a0 = 1.0f + alpha;
            b0_ = ((1.0f - cosw) * 0.5f) / a0;
            b1_ = (1.0f - cosw) / a0;
            b2_ = b0_;
            a1_ = (-2.0f * cosw) / a0;
            a2_ = (1.0f - alpha) / a0;

            // 线性插值步长：每个输出样本对应的输入采样增量
            step_ = static_cast<float>(in_rate) / static_cast<float>(kOutRate);
        }

        // 清空滤波器状态与待插值队列
        x1l_ = x2l_ = y1l_ = y2l_ = 0.0f;
        x1r_ = x2r_ = y1r_ = y2r_ = 0.0f;
        tail_size_ = 0;
        phase_ = 0.0f;
        out_.clear();
    }

    // 处理一块立体声交错 int16 PCM，结果写入内部 out_，返回输出字节数
    int Process(const int16_t* in, int in_bytes) {
        int in_frames = in_bytes / 4;              // 每帧 = 左+右 各一个 int16 = 4 字节
        out_.clear();
        if (!in || in_frames <= 0 || !IsConfigured()) return 0;

        // ---- 旁路：24k 输入原样拷贝 ----
        if (bypass_) {
            out_.resize(in_frames * 2);
            for (int i = 0; i < in_frames * 2; ++i) out_[i] = in[i];
            return static_cast<int>(out_.size()) * 2;
        }

        // Keep phase in block coordinates so splitting input preserves interpolation.
        const size_t count = tail_size_ + in_frames;
        Stereo left{}, right{};
        for (size_t i = 0; i < count; ++i) {
            left = right;
            if (i < tail_size_) {
                right = tail_[i];
            } else {
                const int16_t* frame = in + (i - tail_size_) * 2;
                right.l = Filter(frame[0], x1l_, x2l_, y1l_, y2l_);
                right.r = Filter(frame[1], x1r_, x2r_, y1r_, y2r_);
            }
            while (static_cast<size_t>(phase_) + 1 == i &&
                   phase_ + 1.0f < static_cast<float>(count)) {
                const float frac = phase_ - static_cast<float>(i - 1);
                out_.push_back(Clamp16(left.l + frac * (right.l - left.l)));
                out_.push_back(Clamp16(left.r + frac * (right.r - left.r)));
                phase_ += step_;
            }
        }

        const size_t consumed = std::min(static_cast<size_t>(phase_), count);
        tail_size_ = count - consumed;
        if (tail_size_ == 2) tail_[0] = left;
        if (tail_size_) tail_[tail_size_ - 1] = right;
        phase_ -= static_cast<float>(consumed);

        return static_cast<int>(out_.size()) * 2;   // 输出字节数
    }

    const int16_t* out_data() const { return out_.data(); }
    int out_bytes() const { return static_cast<int>(out_.size()) * 2; }
    bool IsConfigured() const { return in_rate_ != 0; }   // 是否已配置输入采样率

    // 复位：清空滤波器状态、待插值队列与输出，标记为未配置（下次播放重新 Configure）
    void Reset() {
        in_rate_ = 0;
        bypass_ = false;
        x1l_ = x2l_ = y1l_ = y2l_ = 0.0f;
        x1r_ = x2r_ = y1r_ = y2r_ = 0.0f;
        phase_ = 0.0f;
        tail_size_ = 0;
        decltype(out_){}.swap(out_);
    }

private:
    static int16_t Clamp16(float v) {
        if (v > 32767.0f) v = 32767.0f;
        if (v < -32768.0f) v = -32768.0f;
        return static_cast<int16_t>(v);
    }

    int in_rate_ = 0;
    bool bypass_ = false;

    // biquad 系数
    float b0_ = 1.0f, b1_ = 0.0f, b2_ = 0.0f;
    float a1_ = 0.0f, a2_ = 0.0f;
    float step_ = 1.0f;

    // 滤波器历史状态（左右各一）
    float x1l_ = 0, x2l_ = 0, y1l_ = 0, y2l_ = 0;
    float x1r_ = 0, x2r_ = 0, y1r_ = 0, y2r_ = 0;

    // 待插值样本队列（已滤波）与输出相位
    struct Stereo { float l, r; };
    Stereo tail_[2]{};
    size_t tail_size_ = 0;

    float Filter(float x, float& x1, float& x2, float& y1, float& y2) const {
        const float y = b0_ * x + b1_ * x1 + b2_ * x2 - a1_ * y1 - a2_ * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
    float phase_ = 0.0f;

    // 输出缓冲（24k 立体声交错）
    std::vector<int16_t, PsramAllocator<int16_t>> out_;
};

#endif // MUSIC_RESAMPLER_H
