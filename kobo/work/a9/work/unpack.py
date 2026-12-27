import lzma,struct,sys
src=sys.argv[1]; n=0
with lzma.open(src) as f, open('raw.img','wb') as o:
    h=f.read(28)
    if h[:4]==b'\x3a\xff\x26\xed':
        _,_,_,fh,ch,bs,tb,tc,_=struct.unpack('<IHHHHIIII',h); print('sparse',bs,tb,tc); f.read(fh-28)
        for _ in range(tc):
            t,_,c,ts=struct.unpack('<HHII',f.read(12)); f.read(ch-12)
            if t==0xCAC1:
                left=c*bs
                while left: d=f.read(min(left,1<<22)); o.write(d); left-=len(d)
            elif t==0xCAC2: v=f.read(4); (o.seek(c*bs,1) if v==b'\0'*4 else o.write(v*(c*bs//4)))
            elif t==0xCAC3: o.seek(c*bs,1)
            else: f.read(ts-ch)
        o.truncate(tb*bs)
    else:
        o.write(h)
        while d:=f.read(1<<22): o.write(d)
