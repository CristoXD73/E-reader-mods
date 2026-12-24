from sort import P
from blocks import text
import re,struct
W=set()
for f in ('idx','syn'):   # every word of the dictionary: tells "addi-tion" from "Kalastaja-torppa"
    d=open(f'../dictionary/English/english.{f}','rb').read(); i=0
    while i<len(d): j=d.index(0,i); W.add(d[i:j].decode().lower()); i=j+(9 if f=='idx' else 5)
def split(b,i):
    s=b[i][4].rstrip()
    if not re.search(r'[A-Za-z][-\u00ad]$',s) or i+1>=len(b): return 0
    x=re.search(r"([A-Za-z]+)[-\u00ad]$",s).group(1); y=re.match(r"[\W\d]*([A-Za-z]*)",b[i+1][4]).group(1)
    if not y or y[0].isupper(): return 1
    known=lambda w: w in W or any(w.endswith(e) and w[:-len(e)] in W for e in('s','ed','ing','ly','er'))
    return 1 if len(x)>2 and len(y)>2 and known(x.lower()) and known(y) and not known((x+y).lower()) else 2
C=[(4,'Contents'),(7,'Introduction'),(9,'Foreword'),(10,'Gaining Control'),(11,'The Very Beginning'),(13,'Pre-Production'),(20,'Concept Art'),(30,'World Building'),(51,'Symbology'),(82,'Character & Costume Design'),(130,'Enemy & Combat Design'),(138,'Difficulty'),(144,'The Service Weapon'),(150,"Jesse's Abilities"),(156,'The Hiss'),(200,'The Final Battle'),(202,'Environment Design'),(204,'Executive Sector'),(238,'Maintenance Sector'),(282,'Research Sector'),(326,'Containment Sector'),(362,'The Expansions'),(386,'Archived Material'),(389,'Logo Design'),(419,'Supplemental Material')]
T={n:text(n) for n in P}
with open('all.lst','w') as f:
    for n in sorted(P): f.write(f"{n}\t{'read' if T[n] else 'whole'}\n")
    for n,t in C: f.write(f"#c\t{n}\t{t}\n")
    for n in sorted(P):
        for b in T[n]: f.write(f"#b\t{n}\t"+';'.join('%.4f,%.4f,%.4f,%.4f,%d,%d'%(*l[:4],max(1,len(l[4])),split(b,i)) for i,l in enumerate(b))+'\n')
print(len(P),'pages;',sum(1 for t in T.values() if t),'with text')
H=[(split(b,i),b[i][4].split()[-1],b[i+1][4].split()[0]) for t in T.values() for b in t for i in range(len(b)-1) if split(b,i)]
print(len(H),'lines end in a hyphen;',sum(h[0]==2 for h in H),'of them split words. Kept:',' '.join(h[1]+h[2] for h in H if h[0]==1)[:900])
