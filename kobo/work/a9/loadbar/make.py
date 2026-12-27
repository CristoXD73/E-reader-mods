# Writes work/a9/boot/loadbar_data.h: the words and the numbers of the loading bar, as text. Run: work/v/bin/python3 work/a9/loadbar/make.py
from frame import *
q=lambda l:'"'+l.replace('\\','\\\\').replace('"','\\"').replace('?','\\?')+'"'
o='/* made by work/a9/loadbar/make.py: the words and numbers of the loading bar, in the logo\'s characters */\n'
o+='static const char *const lb_ban[7]={\n'+',\n'.join(q(l) for l in BAN)+'};\n'
o+='static const unsigned char lb_dw[11]={'+','.join(str(DW[c]) for c in '0123456789%')+'};\n'
o+='static const char *const lb_dig[11][7]={\n'+',\n'.join('{'+','.join(q(l) for l in DIG[c])+'}' for c in '0123456789%')+'};\n'
assert len(BAN)==7 and all(len(DIG[c])==7 for c in DIG) and max(map(len,BAN))<=149
open('/Users/cristo/kobo-android/kobo/work/a9/boot/loadbar_data.h','w').write(o)
