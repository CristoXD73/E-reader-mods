# Draws the loading screen exactly like splash.h does, from splash_data.h (1 = black)
import re, sys
t=open('/Users/cristo/kobo-android/kobo/work/a9/boot/splash_data.h').read()
def arr(n):
    m=re.search(r'\b'+n+r'\[[^\]]*\]=\{([^;]*)\};',t); return [int(x) for x in re.findall(r'-?\d+',m.group(1))]
def un(d,n):
    o=[];i=0
    while len(o)<n: o+= [d[i+1]]*d[i]; i+=2
    return o[:n]
W,H=1072,1448; SP_C,SP_R,SP_CW,SP_CH,LG_C,LG_R,LG_CW,LG_CH,FL_ROW=100,68,8,14,176,53,6,10,84
spf,lgf=arr('sp_font'),arr('lg_font'); lg=un(arr('lg_data'),LG_R*LG_C)
if __name__=='__main__':
    print(len(spf)//14,len(lgf)//10)
    for r in range(14,40): print(''.join(chr(32+lg[r*LG_C+c]) for c in range(LG_C)))
