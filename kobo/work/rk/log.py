
import re,sys
d=open('ram.bin','rb').read(); i=[m.start() for m in re.finditer(rb'Linux version 4\.9\.77 \(',d)][-1]
L=[x.decode(errors='replace') for x in re.findall(rb'[\x09\x20-\x7e]{5,}',d[i-60:i+500000])]
L=[re.sub(r'^.{0,3}\(\d\)\[(\d+:[^\]]*)\]',r'[\1] ',x) for x in L if '[' in x]
open('boot.log','w').write('\n'.join(L)); n=int(sys.argv[1]); print(len(L)); print('\n'.join(x[:170] for x in L[-n:]))
