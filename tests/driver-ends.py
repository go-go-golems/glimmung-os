"""driver-ends.py ADDRESS LOG — asks without a pause while the USB driver ends every
700 ms. An answer can come late, and a connection can break, but no answer may be
wrong, and nobody but the driver may end."""
import http.client, json, sys, time

address, log = sys.argv[1:]
key = open("out/web-key").read().strip()
source = open("services/counter/service.js").read()
good = broken = wrong = 0
for _ in range(200):  # until the machine answers for the first time
    try:
        c = http.client.HTTPConnection(address, timeout=1)
        c.request("GET", "/services/counter", None, {"Glimmung-Key": key})
        c.getresponse().read()
        break
    except (OSError, http.client.HTTPException):
        time.sleep(0.05)
end = time.time() + 25
while time.time() < end:
    try:
        c = http.client.HTTPConnection(address, timeout=3)
        c.request("GET", "/services/counter/source", None, {"Glimmung-Key": key})
        r = c.getresponse()
        text = r.read().decode()
        if r.status == 200 and text == source:
            good += 1
        elif r.status == 200:
            wrong += 1
    except (OSError, http.client.HTTPException):
        broken += 1
text = open(log, errors="replace").read()
ends = text.count("the USB driver has ended")
others = [l for l in text.splitlines()
          if "has failed" in l or "stay taken" in l or "fault" in l
          or ("has ended" in l and "USB" not in l)]
print(f"{ends} ends of the driver, {good} right answers, {broken} broken "
      f"connections, {wrong} wrong answers", *others, sep="\n")
sys.exit(not (ends >= 8 and good >= 100 and broken <= 15 and not wrong and not others))
