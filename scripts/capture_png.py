"""Lossless conversion of the product SDL 32-bit BMP reference output to RGB PNG."""
import struct,sys,zlib
from pathlib import Path
src=Path(sys.argv[1]).read_bytes();assert src[:2]==b'BM'
offset=struct.unpack_from('<I',src,10)[0];w,h=struct.unpack_from('<ii',src,18);bpp=struct.unpack_from('<H',src,28)[0];compression=struct.unpack_from('<I',src,30)[0]
assert w>0 and h and bpp==32 and compression in (0,3)
if compression==3:assert struct.unpack_from('<III',src,54)==(0xff0000,0xff00,0xff)
height=abs(h);stride=w*4;rows=[]
for y in range(height):
 row=src[offset+(height-1-y if h>0 else y)*stride:offset+(height-y if h>0 else y+1)*stride];assert len(row)==stride
 rgb=bytearray(w*3);rgb[0::3]=row[2::4];rgb[1::3]=row[1::4];rgb[2::3]=row[0::4];rows.append(b'\0'+bytes(rgb))
def chunk(kind,data):return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data)&0xffffffff)
Path(sys.argv[2]).write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,height,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(b''.join(rows)))+chunk(b'IEND',b''))
