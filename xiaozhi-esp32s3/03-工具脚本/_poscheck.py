from PIL import Image, ImageDraw
# 用无圈原图按固件同样的 cover 中心裁剪方式缩放到 480x320
im = Image.open(r"C:\Users\Lenovo\Desktop\blackground.png").convert("RGB")
sx = 320/1152.0
rs = im.resize((round(2048*sx),320), Image.LANCZOS)
left = (rs.width-480)//2
canvas = rs.crop((left,0,left+480,320))
# 在流星坐标(85,116)画十字标记核对
d = ImageDraw.Draw(canvas)
x,y=85,116
d.line([(x-28,y),(x+28,y)], fill=(255,80,80), width=1)
d.line([(x,y-28),(x,y+28)], fill=(255,80,80), width=1)
d.ellipse([(x-3,y-3),(x+3,y+3)], outline=(255,80,80))
out=r"C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\02-桌宠资源\meteor_pos_check.png"
canvas.save(out)
print("saved", canvas.size)