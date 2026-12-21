import ext4,stat
v=ext4.Volume(open('raw.img','rb')); out=open('tree.txt','w'); tot=0
def I(x):
    if hasattr(x,'value'): x=x.value
    return x if isinstance(x,int) else int.from_bytes(bytes(x),'little')
def size(i):
    try: return I(i.i_size)
    except Exception: return I(i.i_size_lo)|(I(i.i_size_high)<<32)
def walk(d,p):
    global tot
    for e,t in d.opendir():
        n=e.name_str if hasattr(e,'name_str') else bytes(e.name).decode()
        if n in('.','..','lost+found'): continue
        i=v.inodes[e.inode]; q=p+'/'+n; m=I(i.i_mode); sz=size(i)
        out.write(f'{m:o} {sz} {q}\n')
        if stat.S_ISDIR(m): walk(i,q)
        elif stat.S_ISREG(m): tot+=sz
walk(v.root,''); print('total MB',tot/1e6)
