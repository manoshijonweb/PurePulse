# Gives the watch the time of this computer through the USB cable.   py tools/set_time.py COM11        needs: pip install pyserial
import json, sys, time, serial
with serial.Serial(sys.argv[1], 115200, timeout=1) as watch:
    now = time.time(); watch.write(("\ntime " + json.dumps({"t": round(now), "zone": time.localtime(now).tm_gmtoff // 60}) + "\n").encode())
    end = time.time() + 5; answer = ""
    while time.time() < end and not answer.startswith("Time:"): answer = watch.readline().decode("utf-8", "replace").strip()
    print(answer if answer.startswith("Time:") else "The watch did not answer")
