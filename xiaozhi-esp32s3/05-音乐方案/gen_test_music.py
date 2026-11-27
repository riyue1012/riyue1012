# =============================================================================
# gen_test_music.py —— 生成测试 MP3（合成简单旋律），用于打通 Navidrome 点歌链路
# 运行：python gen_test_music.py
# 输出：music/<艺术家>/<专辑>/NN - <标题>.mp3
# =============================================================================
import math
import os
import lameenc

SR = 44100  # 采样率

# 简谱音名 -> MIDI 音高（C4=60）。None 表示休止符
NOTE_MIDI = {
    'C4': 60, 'D4': 62, 'E4': 64, 'F4': 65, 'G4': 67, 'A4': 69, 'B4': 71,
    'C5': 72, 'D5': 74, 'E5': 76, 'G5': 79, 'A5': 81,
    'E3': 52, 'G3': 55, 'A3': 57, 'C3': 48,
}


def midi_freq(midi):
    """MIDI 音高转频率（A4=440）"""
    return 440.0 * (2.0 ** ((midi - 69) / 12.0))


def adsr(i, n, attack=0.02, release=0.12):
    """简单的起音/释音包络，避免咔哒声（返回 0..1 增益）"""
    a = int(n * attack)
    r = int(n * release)
    if i < a:
        return i / max(1, a)
    if i > n - r:
        return max(0.0, (n - i) / max(1, r))
    return 1.0


def tone(buf, start, dur, midi, gain=0.35):
    """在 buf 的 start 位置写入一个带谐波的音符（基频 + 2/3 次谐波）"""
    n = int(dur * SR)
    f = midi_freq(midi)
    for i in range(n):
        t = i / SR
        # 基频 + 谐波，谐波幅度递减，音色更柔和
        v = (1.0 * math.sin(2 * math.pi * f * t)
             + 0.45 * math.sin(2 * math.pi * f * 2 * t)
             + 0.20 * math.sin(2 * math.pi * f * 3 * t))
        v *= gain * adsr(i, n)
        idx = start + i
        if 0 <= idx < len(buf):
            buf[idx] += v
    return n


def build_pcm(score, beat=0.42):
    """score: [(音名, 拍数), ...]，生成单声道浮点 PCM"""
    total = sum((b for _, b in score), 0) * beat
    buf = [0.0] * (int(total * SR) + SR)
    pos = 0
    for name, beats in score:
        dur = beats * beat
        n = int(dur * SR)
        if name is not None:
            tone(buf, pos, dur, NOTE_MIDI[name])
        pos += n
    # 限幅，防止削顶失真
    peak = max(1e-6, max(abs(x) for x in buf))
    if peak > 0.95:
        scale = 0.95 / peak
        buf = [x * scale for x in buf]
    # 转 16-bit little-endian
    pcm = bytearray()
    for x in buf:
        s = int(max(-1.0, min(1.0, x)) * 32767)
        pcm += s.to_bytes(2, 'little', signed=True)
    return bytes(pcm)


def encode_mp3(pcm, out_path):
    """用 lameenc 把 16-bit 单声道 PCM 编码为 128kbps MP3"""
    enc = lameenc.Encoder()
    enc.set_bit_rate(128)
    enc.set_in_sample_rate(SR)
    enc.set_channels(1)
    enc.set_quality(2)  # 2 = 较高质量
    mp3 = enc.encode(pcm)
    mp3 += enc.flush()
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, 'wb') as f:
        f.write(mp3)
    print('written:', out_path, f'({len(mp3)} bytes)')


MUSIC = r'C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\05-音乐方案\music'

# 三首测试曲：旋律不同，放在不同艺术家/专辑目录，验证元数据解析
songs = [
    (
        r'测试歌手\星光专辑', '01 - 萤火虫之歌.mp3',
        [('C4', 1), ('E4', 1), ('G4', 1), ('C5', 1),
         ('G4', 1), ('E4', 1), ('D4', 1), ('C4', 1),
         ('E4', .5), ('G4', .5), ('A4', 1), ('G4', 1), ('E4', 2)],
    ),
    (
        r'测试歌手\星光专辑', '02 - 星空漫步.mp3',
        [('G3', 1), ('C4', 1), ('E4', 1), ('G4', 1),
         ('A4', 1), ('G4', 1), ('E4', 1), ('C4', 1),
         ('D4', .5), ('E4', .5), ('F4', 1), ('E4', 1), ('D4', 2)],
    ),
    (
        r'电子乐团\合成节拍', '01 - 数据流.mp3',
        [('E3', .5), ('G3', .5), ('A3', 1), ('E3', .5), ('G3', .5), ('A3', 1),
         ('C4', .5), ('D4', .5), ('E4', 1), ('D4', .5), ('C4', .5), ('A3', 1),
         ('E4', 1), ('G4', 1), ('C5', 2)],
    ),
]

for folder, fname, score in songs:
    pcm = build_pcm(score)
    encode_mp3(pcm, os.path.join(MUSIC, folder, fname))

print('done.')
