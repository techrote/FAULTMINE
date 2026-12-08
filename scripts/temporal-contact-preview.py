#!/usr/bin/env python3
"""Create small exact-frame nearest-neighbour review sheets and emit a log witness.
Presentation only: no change to canonical frames or receipts. Uses only stdlib.
"""
import argparse
import base64
import binascii
import json
import pathlib
import struct
import zlib

def rgba_bmp(path):
    data=path.read_bytes()
    if len(data)<122 or data[:2]!=b"BM":raise ValueError("not a BITMAPV4 frame")
    offset=struct.unpack_from("<I",data,10)[0]
    header,width,height,planes,bits,compression=struct.unpack_from("<IiiHHI",data,14)
    if header!=108 or width<=0 or height==0 or planes!=1 or bits!=32 or compression!=3:
        raise ValueError("unexpected canonical BMP structure")
    masks=struct.unpack_from("<IIII",data,54)
    shifts=[]
    for mask in masks:
        if mask not in (0x000000ff,0x0000ff00,0x00ff0000,0xff000000):raise ValueError("unexpected channel mask")
        shifts.append((mask.bit_length()-1)//8)
    height_abs=abs(height)
    if len(data)!=offset+width*height_abs*4:raise ValueError("BMP length mismatch")
    pixels=bytearray(width*height_abs*4)
    for y in range(height_abs):
        sy=y if height<0 else height_abs-1-y
        row=data[offset+sy*width*4:offset+(sy+1)*width*4]
        for x in range(width):
            for c,shift in enumerate(shifts):pixels[(y*width+x)*4+c]=row[x*4+shift]
    return width,height_abs,pixels

def png(width,height,pixels):
    def chunk(kind,payload):
        return struct.pack(">I",len(payload))+kind+payload+struct.pack(">I",binascii.crc32(kind+payload)&0xffffffff)
    rows=b"".join(b"\0"+pixels[y*width*4:(y+1)*width*4] for y in range(height))
    return b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",width,height,8,6,0,0,0))+chunk(b"IDAT",zlib.compress(rows,9))+chunk(b"IEND",b"")

def main():
    p=argparse.ArgumentParser();p.add_argument("campaign",type=pathlib.Path)
    p.add_argument("--out",type=pathlib.Path,required=True)
    p.add_argument("--log-witness",action="store_true")
    args=p.parse_args();args.out.mkdir(parents=True,exist_ok=True)
    plan=json.loads((args.campaign/"campaign.plan.json").read_text())
    thumbs_w,thumbs_h=96,64
    for entry in plan["works"]:
        directory=args.campaign/entry["directory"]
        frames=json.loads((directory/"contact-sheet.json").read_text())["frames"]
        width,height=thumbs_w*4,thumbs_h*3
        result=bytearray(width*height*4)
        for i,frame in enumerate(frames):
            sw,sh,source=rgba_bmp(directory/"frames"/f"frame-{frame:06d}.bmp")
            ox=(i%4)*thumbs_w;oy=(i//4)*thumbs_h
            for y in range(thumbs_h):
                sy=y*sh//thumbs_h
                for x in range(thumbs_w):
                    sx=x*sw//thumbs_w
                    to=((oy+y)*width+ox+x)*4;at=(sy*sw+sx)*4
                    result[to:to+4]=source[at:at+4]
        encoded=png(width,height,result)
        (args.out/(entry["directory"]+".png")).write_bytes(encoded)
        if args.log_witness:
            print("FAULTMINE_PREVIEW "+entry["directory"]+" "+base64.b64encode(encoded).decode("ascii"))
    print(json.dumps({"presentation_only":True,"works":len(plan["works"]),"frames_per_sheet":12,
                      "columns":4,"rows":3,"thumbnail":[thumbs_w,thumbs_h],"source":"exact exported CPU frames"}))
if __name__=="__main__":main()
