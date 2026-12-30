"""The PC part of test_librarycard.py: test_librarycard_pc.py PORT, with the venv of send-to-xteink."""
import sys, time
sys.path.insert(0, r"C:\Users\YOU\Xteink-Simulator\send-to-xteink"); import library
library.base = "http://127.0.0.1:" + sys.argv[1]
library.take(b'<fulfillmentToken xmlns="http://ns.adobe.com/adept"><m xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>A Made-up Book</dc:title></m></fulfillmentToken>')
end, was = time.time() + 85, ""
while time.time() < end and was not in ("done", "failed"):
    s = library.state()
    if s["step"] != was: was = s["step"]; print(time.strftime("%X"), s, flush=True)
    time.sleep(.2)
time.sleep(3)