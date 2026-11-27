# -*- coding: utf-8 -*-
# monitor_usb.py —— 通过原生 USB（COM9，USB-Serial/JTAG）容错抓取启动日志
import serial, time, sys

PORT = "COM9"
BAUD = 115200
OUT = r"C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\boot_log.txt"
TOTAL = 25.0
RESET = "--no-reset" not in sys.argv

chunks = []
deadline = time.time() + TOTAL
ser = None
reset_done = False

def open_port():
    for _ in range(20):
        try:
            return serial.Serial(PORT, BAUD, timeout=1)
        except Exception:
            time.sleep(0.4)
    return None

while time.time() < deadline:
    if ser is None:
        ser = open_port()
        if ser is None:
            chunks.append("\n[monitor] 等待 %s 上线...\n" % PORT)
            time.sleep(0.4)
            continue
        if RESET and not reset_done:
            try:
                ser.dtr = False
                ser.rts = True
                time.sleep(0.1)
                ser.rts = False
                reset_done = True
            except Exception:
                pass
    try:
        data = ser.read(2048)
        if data:
            chunks.append(data.decode("utf-8", errors="replace"))
    except Exception as e:
        chunks.append("\n[monitor] 重连: %s\n" % e)
        try:
            ser.close()
        except Exception:
            pass
        ser = None
        time.sleep(0.4)

if ser is not None:
    try:
        ser.close()
    except Exception:
        pass

text = "".join(chunks)
with open(OUT, "w", encoding="utf-8") as f:
    f.write(text)
print(text)
print("\n[monitor] 结束，长度 %d 字符" % len(text))
