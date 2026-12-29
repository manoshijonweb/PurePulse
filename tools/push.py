# Sends the program to the watch over the home WiFi.     py tools/push.py            builds it first
#                                                        py tools/push.py file.bin   sends a finished one
# The first time it makes a key and tells you to upload once more with the cable, so that the watch knows the key.
# Needs: the Arduino IDE with the esp32 boards, and openssl (comes with Git for Windows).
import base64, glob, hashlib, http.client, json, os, shutil, subprocess, sys, tempfile, time

HOST, BOARD = os.environ.get("PUREPULSE", "purepulse.local"), "esp32:esp32:esp32c3:CDCOnBoot=cdc,PartitionScheme=huge_app"
SKETCH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "PurePulse_C3")
KEY, HEADER = os.path.join(os.path.expanduser("~"), ".purepulse", "update-key.pem"), os.path.join(SKETCH, "update_key.h")

def find(name, *places):
    return shutil.which(name) or next((p for q in places for p in glob.glob(q)), None) or sys.exit(f"{name} was not found.")

def openssl(*words, data=None):
    tool = find("openssl", r"C:\Program Files\Git\mingw64\bin\openssl.exe", r"C:\Program Files\Git\usr\bin\openssl.exe")
    return subprocess.run([tool, *words], input=data, capture_output=True, check=True).stdout

def ask(method, path, body=None, wait=15):
    line = http.client.HTTPConnection(HOST, timeout=wait)
    line.request(method, path, body, {"X-PurePulse": "1"})
    answer = line.getresponse(); text = answer.read(); line.close()
    return answer.status, json.loads(text or b"{}")

def key():
    """Makes the key when there is none. True when the watch still has to learn it through the cable."""
    if not os.path.exists(KEY):
        os.makedirs(os.path.dirname(KEY), exist_ok=True); openssl("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", KEY)
        print("Made a new key:", KEY, "\nKeep it secret, and keep a copy. Without it you need the cable again.")
    public = openssl("ec", "-in", KEY, "-pubout").decode().split()
    text = '// Made by tools/push.py. The public half of the key: the watch only takes programs signed with the other half.\n#define UPDATE_KEY "' + "\\n".join([" ".join(public[:3]), *public[3:-3], " ".join(public[-3:])]) + '\\n"\n'
    if os.path.exists(HEADER) and open(HEADER).read() == text: return False
    with open(HEADER, "w", newline="\n") as f: f.write(text)
    return True

def build():
    tool = find("arduino-cli", r"C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe", os.path.expanduser(r"~\AppData\Local\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"),
                "/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli")
    out = os.path.join(tempfile.gettempdir(), "purepulse_build"); print("Building, this takes a few minutes ...", flush=True)
    done = subprocess.run([tool, "compile", "--fqbn", BOARD, "--output-dir", out, SKETCH], capture_output=True, text=True, errors="replace")
    if done.returncode: sys.exit(done.stdout[-1500:] + done.stderr[-3000:])
    return os.path.join(out, "PurePulse_C3.ino.bin")

def push(name):
    program = open(name, "rb").read(); version, sha = program[0xB0:0xB4].hex(), hashlib.sha256(program).hexdigest()
    try: now = ask("GET", "/api/update")[1]
    except (OSError, ValueError): sys.exit(f"The watch does not answer at {HOST}. Is it on, and on the same WiFi as this computer?")
    if not now.get("on"): sys.exit("This watch does not know a key yet. Upload once with the cable, then this works.")
    print(f"On the watch: {now['version']}. New: {version}, {len(program) // 1024} of {now['room'] // 1024} KB.")
    if now["version"] == version: return print("The watch has this program already.")
    sign = base64.b64encode(openssl("dgst", "-sha256", "-sign", KEY, data=f"{now['code']}:{len(program)}:{sha}".encode())).decode()
    code, answer = ask("POST", "/api/update", json.dumps({"size": len(program), "sha": sha, "sign": sign}))
    if code != 200: sys.exit(f"The watch said no: {answer.get('error')}.")
    begin = time.time()
    try: code, answer = ask("POST", "/api/program", program, 60)
    except OSError: sys.exit("The connection broke. The watch keeps its old program. Please try again.")
    if code != 200: sys.exit(f"Not taken: {answer.get('error')}. The watch keeps its old program.")
    print(f"Sent in {time.time() - begin:.0f} seconds. The watch starts it now and tries it out.", flush=True)
    seen = False
    while time.time() - begin < 270:               # on trial until it has reached the internet
        time.sleep(3)
        try: now = ask("GET", "/api/update", wait=5)[1]
        except (OSError, ValueError): continue
        if now["version"] == version and not now["trial"]: return print(f"Done. The new program works, {time.time() - begin:.0f} seconds after the start.")
        if now["version"] == version: seen = True
        elif seen or time.time() - begin > 60: sys.exit("The new program did not work. The watch went back to the old one.")
    sys.exit("The watch has not come back. Look at its display.")

if __name__ == "__main__":
    if key(): sys.exit("The key for the watch is ready. Now upload the program once with the cable. After that this tool works without it.")
    push(sys.argv[1] if len(sys.argv) > 1 else build())
