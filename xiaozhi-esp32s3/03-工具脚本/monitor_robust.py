# -*- coding: utf-8 -*-
# monitor_robust.py —— 容错版串口日志抓取
# 针对 CH340 间歇性掉线：自动重试打开、读取异常时重连，累计抓取足够时长
import serial, time, sys

PORT = "COM8"
BAUD = 115200
OUT = r"C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\04-编译产物\boot_log.txt"
TOTAL = 28.0          # 总抓取窗口（秒）
RESET = "--no-reset" not in sys.argv

chunks = []
deadline = time.time() + TOTAL
ser = None
reset_done = False

def open_port():
    for _ in range(20):
        try:
            s = serial.Serial(PORT, BAUD, timeout=1)
            return s
        except Exception:
            time.sleep(0.5)
    return None

while time.time() < deadline:
    if ser is None:
        ser = open_port()
        if ser is None:
            chunks.append("\n[monitor] 等待设备 %s 上线...\n" % PORT)
            time.sleep(0.5)
            continue
        # 首次成功打开后做一次硬复位（RTS 脉冲 EN）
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
        chunks.append("\n[monitor] 读取异常重连: %s\n" % e)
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
print(text)
print("\n[monitor] 抓取结束，长度 %d 字符" % len(text))
