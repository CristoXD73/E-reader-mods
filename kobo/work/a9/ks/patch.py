# Makes keystore.patched from keystore (LineageOS 16 GSI arm, sha below).
# At 0x24cbe (after the software key engine is made) jump to the code that puts it
# in every slot, instead of failing for lack of a hardware key engine.
import struct,sys,hashlib
b=bytearray(open(sys.argv[1],'rb').read()); print('sha256',hashlib.sha256(b).hexdigest())
o=0x24cbe; assert b[o:o+2]==bytes.fromhex('1498')
src,dst=0x24cbe,0x24b90; imm=((dst-(src+4))>>1)&((1<<24)-1)
S=(imm>>23)&1; I1=(imm>>22)&1; I2=(imm>>21)&1; J1=(~(I1^S))&1; J2=(~(I2^S))&1
b[o:o+18]=struct.pack('<HH',0xF000|(S<<10)|((imm>>11)&0x3ff),0x9000|(J1<<13)|(J2<<11)|(imm&0x7ff))+bytes.fromhex('00bf')*7
open(sys.argv[2],'wb').write(b)
