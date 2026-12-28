"""act.py tap X Y | swipe X1 Y1 X2 Y2 [--max S] : does it in the simulator and measures how long until the screen first changes and until it stops changing"""
import sys,time,hashlib; sys.dont_write_bytecode=True
from importlib.machinery import SourceFileLoader; from importlib.util import module_from_spec, spec_from_loader
l=SourceFileLoader("k","/Users/cristo/kobo-android/kobo/bin/kobosim"); k=module_from_spec(spec_from_loader("k",l)); l.exec_module(k)
import io,contextlib; from PIL import Image; import numpy as np
a=sys.argv[1:]; mx=25
if '--max' in a: i=a.index('--max'); mx=float(a[i+1]); del a[i:i+2]
f='/Users/cristo/kobo-android/kobo/build/act.png'
def shot():
    with contextlib.redirect_stdout(io.StringIO()): k.screenshot(f)
    return np.asarray(Image.open(f).convert('L'),dtype=np.int16)[45:,:]
b=shot(); t0=time.time()
with contextlib.redirect_stdout(io.StringIO()): getattr(k,a[0])(*map(int,a[1:]))
t1=time.time(); first=last=None; p=b; n=0
while time.time()-t0<mx:
    s=shot(); t=time.time()
    if (abs(s-p)>12).sum()>60: last=t; n+=1; first=first or t
    p=s
    if last and t-last>3: break
    time.sleep(.05)
print(f"{' '.join(a)}: "+(f"first change {first-t0:.1f} s, settled {last-t0:.1f} s, {n} pictures" if first else f"nothing changed in {mx:.0f} s"))
