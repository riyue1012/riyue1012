# gen_long_music.py —— 生成一首约 30 秒的长测试曲，用于验证完整播放不被 listening 打断
import math
import os
import lameenc

SR = 44100

# 一段循环旋律（MIDI 音高），每个音 0.5 秒，重复多遍形成 30 秒长曲
MELODY = [60, 64, 67, 72, 67, 64, 62, 65, 69, 71, 67, 64, 60, 62, 64, 67]
BEAT = 0.5  # 每个音 0.5 秒
REPEAT = 4  # 循环 4 遍：16 音 × 0.5s × 4 = 32 秒


def midi_freq(m):
    return 440.0 * (2.0 ** ((m - 69) / 12.0))


def adsr(i, n, attack=0.03, release=0.15):
    a = int(n * attack)
    r = int(n * release)
    if i < a:
        return i / max(1, a)
    if i > n - r:
        return max(0.0, (n - i) / max(1, r))
    return 1.0


def main():
    total_dur = len(MELODY) * BEAT * REPEAT
    total_n = int(total_dur * SR)
    buf = [0.0] * total_n
    pos = 0
    for _ in range(REPEAT):
        for midi in MELODY:
            f = midi_freq(midi)
            n = int(BEAT * SR)
            for i in range(n):
                t = i / SR
                # 基频 + 两次谐波，gain=0.35 与短曲一致
                v = (math.sin(2 * math.pi * f * t)
                     + 0.45 * math.sin(2 * math.pi * f * 2 * t)
                     + 0.20 * math.sin(2 * math.pi * f * 3 * t))
                v *= 0.35 * adsr(i, n)
                idx = pos + i
                if idx < total_n:
                    buf[idx] += v
            pos += n

    # 转 16-bit 单声道 PCM
    pcm = bytearray()
    for x in buf:
        s = int(max(-1.0, min(1.0, x)) * 32767)
        pcm += s.to_bytes(2, 'little', signed=True)

    enc = lameenc.Encoder()
    enc.set_bit_rate(128)
    enc.set_in_sample_rate(SR)
    enc.set_channels(1)
    enc.set_quality(2)
    mp3 = enc.encode(bytes(pcm))
    mp3 += enc.flush()

    out = r'C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\05-音乐方案\music\测试歌手\星光专辑\03 - 悠长旋律.mp3'
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, 'wb') as fp:
        fp.write(mp3)
    print('written:', out, f'{len(mp3)} bytes, duration ~{total_dur:.1f}s')


if __name__ == '__main__':
    main()
