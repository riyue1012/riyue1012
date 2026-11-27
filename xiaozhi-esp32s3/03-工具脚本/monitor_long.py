# -*- coding: utf-8 -*-
# monitor_long.py —— 长时长串口抓取，可通过 --seconds 指定，默认 75 秒
import serial, time, sys

PORT = "COM8"
BAUD = 115200
OUT = r"C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\long_log.txt"

seconds = 75.0
if "--seconds" in sys.argv:
    i = sys.argv.index("--seconds")
    seconds = float(sys.argv[i + 1])

chunks = []
deadline = time.time() + seconds
ser = None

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
            chunks.append("\n[monitor] waiting for %s...\n" % PORT)
            time.sleep(0.5)
            continue
    try:
        data = ser.read(2048)
        if data:
            chunks.append(data.decode("utf-8", errors="replace"))
    except Exception as e:
        chunks.append("\n[monitor] read error, reconnect: %s\n" % e)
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

text = "".join(chunks)
with open(OUT, "w", encoding="utf-8") as f:
    f.write(text)
print("\n[monitor] done, %d chars in %s s" % (len(text), seconds))
