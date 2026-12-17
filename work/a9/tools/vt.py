import struct,sys
d=open(sys.argv[1],'rb').read(); shoff=struct.unpack_from('<I',d,32)[0]; n,si=struct.unpack_from('<HH',d,48); S=[struct.unpack_from('<10I',d,shoff+i*40) for i in range(n)]
def off(v):
    for s in S:
        if s[3] and s[1]!=8 and s[3]<=v<s[3]+s[5]: return s[4]+v-s[3]
W=lambda a:struct.unpack_from('<I',d,off(a))[0]
