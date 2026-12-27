import re,sys
L=open('/private/tmp/claude-501/s/519125256168/scratchpad/a9/boot/log',errors='replace').read().split('\n')
bad=re.compile(r'HpInterface|^   out $|I/InputReader|onfig changes|service .* died|#[0-9][0-9] pc|^backtrace|StartOtaDexX|installd|Unable to (dis|en)able|CREATING STRING|overlayable|collecting certs|PackageParser|duplicate (user|shared) id|New shared user|^\\s+at |getTransport|SystemServiceManager: Starting|KernelUid|StrictMode: No act|Waiting for service|MemMap|option\[|cutils-trace|preloadDexCaches|recursive attempt|/unwind|I/Netd|preloaded|concurrent copying|F/DEBUG: +r\d|sentinel|F/DEBUG: +(ip|#)|runtime.cc:558|\*\*\* \*|Error while reading log|F/DEBUG: (Line|Build|Rev|ABI)|^backtrace|F/DEBUG: $')
i=0
pat=sys.argv[4] if len(sys.argv)>4 else 'Warmed up JCA'
for k,l in enumerate(L):
    if pat in l: i=k; break
o=[l[:int(sys.argv[3]) if len(sys.argv)>3 else 210] for l in L[i:] if not bad.search(l)]
a,b=int(sys.argv[1]),int(sys.argv[2]); print('\n'.join(o[a:b])); print('...',len(o),'lines')
