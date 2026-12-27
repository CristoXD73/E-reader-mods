import re,glob
def load(p):
    d={}
    for l in open(p):
        m=re.match(r'(CONFIG_\w+)=(.*)',l.strip()); n=re.match(r'# (CONFIG_\w+) is not set',l.strip())
        if m: d[m[1]]=m[2]
        elif n: d[n[1]]='n'
    return d
live=load('live.config'); pub=load('/private/tmp/claude-501/s/519125256168/scratchpad/krn/cfg2/linux__v4.9__arch__arm__configs__aud8113tp1_defconfig')
print('live vs published differences:',[(k,pub.get(k),live.get(k)) for k in sorted(set(live)|set(pub)) if live.get(k,'n')!=pub.get(k,'n')][:25])
for p in sorted(glob.glob('*android-base*')+glob.glob('*android-recommended*')):
    r=load(p); bad=[(k,v,live.get(k,'absent')) for k,v in r.items() if live.get(k,'n')!=v and not(v=='n' and k not in live)]
    print('\n==',p,len(r),'items,',len(r)-len(bad),'match'); 
    for b in bad: print('   want %-45s %s  has %s'%b)
for k in ['ANDROID_BINDER_IPC_32BIT','NAMESPACES','MEMCG','ANDROID_LOW_MEMORY_KILLER','ION','SND_USB','SND_ALOOP','SND_DUMMY','SND_PCM','BT','SQUASHFS','OVERLAY_FS','UHID','ZRAM','SWAP','STAGING','MODULES','NR_CPUS','HZ']: print(k,live.get('CONFIG_'+k,'absent'))
