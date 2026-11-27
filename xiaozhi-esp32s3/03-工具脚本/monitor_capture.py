# -*- coding: utf-8 -*-
# monitor_capture.py —— 复位 COM8 上的 ESP32-S3 并抓取 20 秒启动日志
import serial, time

PORT = "COM8"
OUT = r"C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\boot_log.txt"

ser = serial.Serial(PORT, 115200, timeout=1)

# 通过 RTS 脉冲 EN 引脚实现硬复位（CH340 自动下载电路）
ser.dtr = False
ser.rts = True
time.sleep(0.1)
ser.rts = False
time.sleep(0.1)

start = time.time()
chunks = []
while time.time() - start < 20:
    data = ser.read(4096)
    if data:
        chunks.append(data.decode("utf-8", errors="replace"))
ser.close()

text = "".join(chunks)
with open(OUT, "w", encoding="utf-8") as f:
    f.write(text)
print(text)
