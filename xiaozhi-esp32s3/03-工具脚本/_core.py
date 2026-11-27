from PIL import Image
import numpy as np
im = Image.open(r"C:\Users\Lenovo\Desktop\blackground_副本.png").convert("RGB")
a = np.asarray(im).astype(np.float32)
lum = 0.299*a[:,:,0]+0.587*a[:,:,1]+0.114*a[:,:,2]
# 只在流星头部核心区域
x0,x1,y0,y1 = 420,500,390,470
sub = lum[y0:y1,x0:x1]
thr = sub.max()*0.85
ys,xs = np.where(sub>=thr)
w = sub[ys,xs]
wx=float(((x0+xs).astype(float)*w).sum()/w.sum())
wy=float(((y0+ys).astype(float)*w).sum()/w.sum())
print("核心加权中心 源图: x=%.1f y=%.1f n=%d" % (wx,wy,len(w)))
# 映射屏幕
tx=(wx-160)*(5/18); ty=wy*(5/18)
print("屏幕坐标: x=%.1f y=%.1f" % (tx,ty))