# -*- coding: utf-8 -*-
# monitor_live.py —— 实时写文件版串口抓取，卡住时不丢日志；--seconds 指定时长
import serial, time, sys

PORT = "COM8"
BAUD = 115200
OUT = r"C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\live_log.txt"

seconds = 75.0
if "--seconds" in sys.argv:
    i = sys.argv.index("--seconds")
    seconds = float(sys.argv[i + 1])

deadline = time.time() + seconds
ser = None
total = 0

# 以追加方式打开，每行立即 flush 到磁盘
f = open(OUT, "w", encoding="utf-8", buffering=1)

def open_port():
    for _ in range(20):
        try:
            return serial.Serial(PORT, BAUD, timeout=1)
        except Exception:
            time.sleep(0.5)
    return None

while time.time() < deadline:
    if ser is None:
        ser = open_port()
        if ser is None:
            f.write("\n[monitor] waiting for %s...\n" % PORT)
            f.flush()
            time.sleep(0.5)
            continue
    try:
        data = ser.read(2048)
        if data:
            text = data.decode("utf-8", errors="replace")
            f.write(text)
            f.flush()
            total += len(text)
    except Exception as e:
        f.write("\n[monitor] read error, reconnect: %s\n" % e)
        f.flush()
        try:
            ser.close()
        except Exception:
            pass
        ser = None
        time.sleep(0.5)

if ser is not None:
    try:
        ser.close()
    except Exception:
        pass

f.close()
print("\n[monitor] done, %d chars in %s s" % (total, seconds))
