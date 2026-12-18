# Three local geometric covers for the album browser fixture.
import math, struct, sys, zlib
def block(kind,data):
    return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
n=400
def pixel(x,y):
    x,y=x/n-.5,y/n-.5
    i=int(sys.argv[1])
    if i==1:
        return (245,175,56) if math.sin((math.hypot(x+.2,y+.1)+x*.61)*115)>0 else (93,30,22)
    if i==2:
        return (164,220,255) if math.sin((math.hypot(x-.28,y+.1)-y*.4)*97)>0 else (35,58,162)
    h=math.sin(27*x+2*math.sin(y*18)+1.8*math.cos((x+y)*13))
    return (254,186,106) if math.hypot(x,y)<.139 else ((20,135,118) if h>0 else (10,40,56))
lines=b''.join(b'\0'+bytes(c for x in range(n) for c in pixel(x,y)) for y in range(n))
open(sys.argv[2],'wb').write(b'\x89PNG\r\n\x1a\n'+block(b'IHDR',struct.pack('>IIBBBBB',n,n,8,2,0,0,0))+block(b'IDAT',zlib.compress(lines))+block(b'IEND',b''))
