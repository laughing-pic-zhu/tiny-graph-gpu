#!/usr/bin/env python3
import serial, sys, struct, time

if len(sys.argv) < 3:
    print("Usage: python send_bin.py <file> <port> [baud]")
    sys.exit(1)

fn = sys.argv[1]
port = sys.argv[2]
baud = int(sys.argv[3]) if len(sys.argv) > 3 else 115200

with open(fn, 'rb') as f:
    data = f.read()

print("Opening", port, "at", baud)
ser = serial.Serial(port, baud, timeout=30)  # 增加超时，因为写入慢

# Give the MCU time to reset (opening the port usually toggles DTR -> reset)
# and then wait for it to print its welcome line.
max_wait = 5.0
t0 = time.time()
ready = False
print("Waiting for device welcome message ({}s)...".format(max_wait))
ser.reset_input_buffer()
while time.time() - t0 < max_wait:
    line = ser.readline().decode(errors='ignore').strip()
    if line:
        print("DEVICE:", line)
        if "ready" in line.lower():
            ready = True
            break
    else:
        time.sleep(0.05)

if not ready:
    print("Warning: device didn't announce ready within {}s. Proceeding anyway.".format(max_wait))
    time.sleep(0.2)

# Send command and length
try:
    ser.write(b'W')
    ser.write(struct.pack('<I', len(data)))
    ser.flush()
except Exception as e:
    print("Failed to write command:", e)
    ser.close()
    sys.exit(1)

# 等待 SIZ 确认
line = ser.readline().decode(errors='ignore').strip()
if line:
    print("DEVICE:", line)
if not line.startswith("SIZ="):
    print("Error: Expected SIZ confirmation, got:", line)
    ser.close()
    sys.exit(1)

# 每次发送256字节，等待Arduino确认后再发下一块
chunk = 256  # 必须与Arduino的BLOCK_SIZE一致
sent = 0
print("Start sending {} bytes...".format(len(data)))

while sent < len(data):
    tosend = data[sent:sent+chunk]
    ser.write(tosend)
    ser.flush()
    sent += len(tosend)
    
    # 等待Arduino的进度响应
    line = ser.readline().decode(errors='ignore').strip()
    if line:
        print("DEVICE:", line)
        if line.startswith("ERR"):
            print("Programming failed!")
            ser.close()
            sys.exit(1)
    
    # 显示进度
    pct = sent * 100 // len(data)
    print(f"Sent: {sent}/{len(data)} ({pct}%)")

# 等待最终结果
print("Waiting for completion...")
while True:
    line = ser.readline().decode(errors='ignore').strip()
    if line:
        print("DEVICE:", line)
        if "OK" in line:
            print("Programming successful!")
            break
        if "ERROR" in line:
            print("Programming failed!")
            break
    else:
        # 超时了
        print("Timeout waiting for response")
        break

ser.close()
print("Done.")