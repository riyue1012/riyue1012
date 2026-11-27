# diag_convert.py —— 最小复现：用 sys.executable 调 LVGLImage.py 转换一张图
import sys
import subprocess
import os

LVGL = r"E:\15-stm32\16-esp32\06-notes\12-xiaozhi\xiaozhi-esp32-1.9.4-gec\build\mmap_build\assets-png\assets\lvgl_image_converter\LVGLImage.py"
SRC_PNG = r"C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\02-桌宠资源\assets-png\angry.png"
OUT_DIR = r"C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\03-移植代码\diag_out"

os.makedirs(OUT_DIR, exist_ok=True)
print("parent sys.executable =", sys.executable, flush=True)
print("LVGL exists:", os.path.exists(LVGL), flush=True)

cmd = [sys.executable, LVGL,
       "--ofmt", "BIN",
       "--cf", "RGB565A8",
       "--compress", "NONE",
       "--output", OUT_DIR,
       SRC_PNG]
print("cmd =", cmd, flush=True)

r = subprocess.run(cmd, capture_output=True, text=True)
print("returncode =", r.returncode, flush=True)
print("stdout =", r.stdout, flush=True)
print("stderr =", r.stderr, flush=True)
print("output files =", os.listdir(OUT_DIR), flush=True)
