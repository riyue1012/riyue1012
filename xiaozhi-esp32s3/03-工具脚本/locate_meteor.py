# -*- coding: utf-8 -*-
# 定位流星头部最亮像素：在估计区域内找亮度峰值，并做加权中心
from PIL import Image
import numpy as np

src = r"C:\Users\Lenovo\Desktop\blackground_副本.png"
im = Image.open(src).convert("RGB")
a = np.asarray(im).astype(np.float32)
# 亮度（近似 luma）
lum = 0.299*a[:,:,0] + 0.587*a[:,:,1] + 0.114*a[:,:,2]

# 估计区域（源图坐标）：白圈所在左上方
x0,x1,y0,y1 = 280,520,330,520
sub = lum[y0:y1, x0:x1]
# 峰值
flat_idx = int(np.argmax(sub))
py, px = np.unravel_index(flat_idx, sub.shape)
peak_x, peak_y = x0+px, y0+py
print("区域最亮像素: x=%d y=%d lum=%.1f" % (peak_x, peak_y, sub[py,px]))

# 取接近峰值(>=95%)的像素做加权中心，得到光点中心
thr = sub.max()*0.92
ys, xs = np.where(sub >= thr)
w = sub[ys, xs]
cx = (x0+xs).astype(np.float64)
cy = (y0+ys).astype(np.float64)
wx = float((cx*w).sum()/w.sum())
wy = float((cy*w).sum()/w.sum())
print("加权中心: x=%.1f y=%.1f 参与像素=%d" % (wx, wy, len(w)))

# 映射到 480x320（cover 中心裁剪，源图水平裁掉左右各160，缩放5/18）
def mapxy(sx, sy):
    tx = (sx-160.0)*(5.0/18.0)
    ty = sy*(5.0/18.0)
    return tx, ty
tx, ty = mapxy(wx, wy)
print("屏幕坐标(加权中心): x=%.1f y=%.1f" % (tx, ty))
ptx, pty = mapxy(peak_x, peak_y)
print("屏幕坐标(峰值): x=%.1f y=%.1f" % (ptx, pty))
