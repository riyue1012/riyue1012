from PIL import Image
im = Image.open(r"C:\Users\Lenovo\Desktop\blackground_副本.png").convert("RGB")
# 裁剪流星区域并放大3倍
crop = im.crop((280, 300, 540, 520))
crop = crop.resize((crop.width*3, crop.height*3), Image.LANCZOS)
out = r"C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\02-桌宠资源\meteor_crop.png"
crop.save(out)
print("saved", out, crop.size)