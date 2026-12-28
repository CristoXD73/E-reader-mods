"""shots.py SECONDS PREFIX -- CMD... : run a kobosim command, then record when the screen changes"""
import sys,time,io,contextlib,hashlib; from importlib.machinery import SourceFileLoader; from importlib.util import module_from_spec,spec_from_loader
l=SourceFileLoader('k','bin/kobosim'); k=module_from_spec(spec_from_loader('k',l)); l.exec_module(k)
from PIL import Image; import numpy as np
secs=float(sys.argv[1]); pre=sys.argv[2]; cmd=sys.argv[4:]
def shot():
    k.screenshot('build/_s.png'); return np.asarray(Image.open('build/_s.png').convert('L'),dtype=np.int16)
p=shot(); t0=time.time()
if cmd[0]=='tap': k.tap(*map(float,cmd[1:]))
elif cmd[0]=='sh': print(k.sh(' '.join(cmd[1:]))[1].strip())
n=0
while time.time()-t0<secs:
    s=shot(); d=(abs(s-p)>12).mean()
    if d>0.0005: n+=1; print(f'{time.time()-t0:5.1f} s: {d*100:.0f}% of the screen changed'); Image.fromarray(s.astype('uint8')).resize((357,482)).save(f'build/{pre}{n}.png')
    p=s; time.sleep(.05)
