#!/usr/bin/env python3
"""Check DSi extended-header ranges, TWL code segments, sizes and banner metadata."""
import argparse, pathlib, struct, hashlib, json

def verify(path):
    data=path.read_bytes()
    assert len(data)>=0x1000, 'DSi extended header truncated'
    dword=lambda field: struct.unpack_from('<I',data,field)[0]
    unit=data[0x12]
    assert unit in (2,3), f'DS-only header: unit code {unit}'
    header_size=dword(0x84)
    assert header_size>=0x1000
    assert header_size<=len(data)
    assert dword(0x210)<=len(data), 'DSi ROM size exceeds file'
    # Each standard or TWL section: (offset field, load field, size field).
    # 0x1C4 and 0x1D4 are not treated as DSi code entry points.
    parts={}
    for name,off,load,size in (
        ('ARM9',0x20,0x28,0x2c),('ARM7',0x30,0x38,0x3c),
        ('ARM9i',0x1c0,0x1c8,0x1cc),('ARM7i',0x1d0,0x1d8,0x1dc),
    ):
        start,ram,length=dword(off),dword(load),dword(size)
        end=start+length
        assert start>=header_size and start%4==0 and length>0 and end<=len(data), (name,start,end,len(data))
        assert 0x02000000<=ram<0x03000000 and length<=0x01000000, (name,hex(ram),length)
        parts[name]={'offset':start,'size':length,'ram':hex(ram)}
    banner_offset=dword(0x68)
    banner_size=dword(0x208)
    assert banner_size>=0x840
    assert banner_offset>=header_size and banner_offset+banner_size<=len(data)
    ranges=[(val['offset'], val['offset']+val['size'], name) for name,val in parts.items()]
    ranges.append((banner_offset,banner_offset+banner_size,'banner'))
    ranges.sort()
    for a,b in zip(ranges,ranges[1:]):
        assert a[1]<=b[0], ('overlap',a,b)
    english=data[banner_offset+0x340:banner_offset+0x440].decode('utf-16le').split('\0')[0]
    assert english.splitlines()==['DSiMedia','Photos & Music','Abdulwahab Fanar'], english
    return {'file':str(path), 'sha256':hashlib.sha256(data).hexdigest(), 'bytes':len(data),
            'unit_code':unit,'header_size':header_size, 'nds_rom_size':dword(0x210),
            'segments':parts, 'banner':english, 'banner_size':banner_size,
            'result':'All four standard/TWL ARM sections valid and disjoint; banner valid. Not a hardware test.'}

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('rom',type=pathlib.Path)
    print(json.dumps(verify(ap.parse_args().rom),indent=2))
