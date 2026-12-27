import subprocess,re
bl=['BTIF_init']
for r in range(14):
    subprocess.run(['bash','build.sh','console=ttyS0,921600n1 initcall_debug initcall_blacklist='+','.join(bl),'rd.gz'],check=True)
    subprocess.run(['python3','try.py','16'],capture_output=True); subprocess.run(['python3','log.py','3'],capture_output=True)
    t=open('boot.log').read()
    i=t.find('Internal error')
    if i<0 and 'Kernel panic' not in t: print('no crash'); break
    m=re.search(r'\((\w+)\) from \[<\w+>\] \(do_one_initcall',t[i:]) if i>=0 else None
    pc=re.search(r'PC is at (\S+)',t[i:]) if i>=0 else None
    print(r,m and m[1],pc and pc[1],(re.search(r'Kernel panic[^\n]*',t) or [''])[0])
    if not m or m[1] in bl: break
    bl.append(m[1])
open('blacklist','w').write(','.join(bl)); print(bl)
