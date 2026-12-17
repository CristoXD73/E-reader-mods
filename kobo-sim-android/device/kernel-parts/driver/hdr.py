import re,sys
o=['/* generated */']
for l in open(sys.argv[1]):
    m=re.search(r'->(\w+) #?(-?\w+)',l)
    if m: o.append('#define %s %s'%(m[1],m[2]))
open(sys.argv[2],'w').write('\n'.join(o)+'\n'); print(sys.argv[2],len(o)-1)
