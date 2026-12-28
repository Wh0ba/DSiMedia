#!/usr/bin/env python3
"""Validate structural ROM integrity and credits. This is *not* hardware emulation."""
import argparse
import hashlib
import json
import pathlib
import struct

ARM9 = 0x20
ARM7 = 0x30

def crc16(data):
    v=0xFFFF
    for b in data:
        v^=b
        for _ in range(8):
            v=(v>>1)^(0xA001 if v&1 else 0)
    return v

def verify(path,require_dsi=False):
    rom=path.read_bytes()
    assert len(rom)>=512,'ROM shorter than base header'
    u16=lambda off:struct.unpack_from('<H',rom,off)[0]
    u32=lambda off:struct.unpack_from('<I',rom,off)[0]
    title=rom[:12].rstrip(b'\0').decode('ascii',errors='replace')
    code=rom[0xC:0x10].decode('ascii',errors='replace')
    unit=rom[0x12]
    assert title,'missing internal title'
    assert unit in (0,2,3),f'unsupported unit code {unit}'
    if require_dsi:assert unit in (2,3),'not DSi-capable ROM header'
    assert crc16(rom[:0x15e])==u16(0x15e),'base header CRC mismatch'
    assert crc16(rom[0xc0:0x15c])==u16(0x15c),'logo CRC mismatch'
    sections=[]
    for name,off in [('arm9',ARM9),('arm7',ARM7)]:
        start,entry,load,size=struct.unpack_from('<4I',rom,off)
        end=start+size
        assert start>=0x200 and start%4==0 and size>0 and end<=len(rom),(
            name,start,end,len(rom))
        assert 0x02000000<=load<0x04000000,(name,hex(load))
        assert load<=entry<load+size,(name,hex(entry),hex(load),size)
        sections.append({'name':name,'offset':start,'size':size,
                         'entry':f'{entry:08x}','load':f'{load:08x}'})
    a,b=sections
    assert not (a['offset']<b['offset']+b['size'] and b['offset']<a['offset']+a['size']),'ARM7/9 sections overlap'
    banner=u32(0x68)
    assert banner>=0x200 and banner+0x840<=len(rom),'missing/truncated launch banner'
    version=u16(banner)
    assert version in (1,2,3,0x103),('banner version',version)
    # Banner CRC at +2 covers common static icon + six titles
    assert crc16(rom[banner+0x20:banner+0x840])==u16(banner+2),'banner base CRC mismatch'
    english=rom[banner+0x340:banner+0x440].decode('utf-16le').split('\0')[0]
    assert 'dsimedia' in english.lower(),f'English banner not branded: {english}'
    assert 'abdulwahab' in english.lower(),f'English banner credit missing: {english}'
    result={'file':str(path),'bytes':len(rom),'sha256':hashlib.sha256(rom).hexdigest(),
            'internal_title':title,'gamecode':code,'unit_code':unit,'arm_binaries':sections,
            'banner':{'offset':banner,'version':hex(version),'english':english},
            'notes':'All checked lengths, offsets, entry addresses, header and banner CRCs valid; not a hardware execution proof.'}
    return result

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('rom',type=pathlib.Path)
    ap.add_argument('--require-dsi',action='store_true')
    args=ap.parse_args()
    print(json.dumps(verify(args.rom,args.require_dsi),indent=2))
