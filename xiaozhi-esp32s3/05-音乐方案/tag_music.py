# =============================================================================
# tag_music.py —— 给 music 目录下的 MP3 写入 ID3v2.3 标签
# 规则：music/<艺术家>/<专辑>/<NN - 标题>.mp3
# =============================================================================
import os
from mutagen.id3 import ID3, TIT2, TPE1, TALB, TSSE

MUSIC = r'C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\05-音乐方案\music'

for root, _, files in os.walk(MUSIC):
    for fname in files:
        if not fname.lower().endswith('.mp3'):
            continue
        path = os.path.join(root, fname)
        rel = os.path.relpath(path, MUSIC)
        parts = rel.split(os.sep)
        if len(parts) >= 3:
            artist, album = parts[0], parts[1]
        else:
            artist, album = '未知艺术家', '未知专辑'
        # 文件名去掉 "NN - " 序号前缀和 .mp3 后缀，得到标题
        title = os.path.splitext(fname)[0]
        if len(title) > 4 and title[2:5] == ' - ':
            title = title[5:]

        try:
            tags = ID3(path)
        except Exception:
            tags = ID3()
        tags.clear()
        tags['TPE1'] = TPE1(encoding=3, text=artist)   # 艺术家
        tags['TALB'] = TALB(encoding=3, text=album)    # 专辑
        tags['TIT2'] = TIT2(encoding=3, text=title)    # 标题
        tags['TSSE'] = TSSE(encoding=3, text='lameenc')
        tags.save(path, v2_version=3)
        print(f'tagged: {artist} / {album} / {title}')

print('done.')
