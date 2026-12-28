#!/usr/bin/env python3
"""Headless *DS compatibility mode* smoke driver for our homebrew NDS (no proprietary
BIOS, ROM or firmware). Obtain the melonDS DS libretro shared library from its SDK
release/buildbot separately; this script never downloads proprietary assets.

Example:
  python tests/retro_smoke.py DSiMedia.nds --core /path/melondsds_libretro.so \
      --work /tmp/dm-retro-test --actions tests/retro_actions.json --fixtures
The JSON actions array accepts {"run":120}, {"press":"A"}, {"touch":[10,20]}
(bottom-screen pixel coordinates), {"snapshot":"foo"}, {"audio_reset":true},
{"audio_nonzero":true}, {"tone":440}. Outputs PNG snapshots and diagnostics.
"""
import argparse
import ctypes as C
import json
import math
import os
import pathlib
import subprocess
import sys
from PIL import Image, ImageDraw

U = C.c_uint
I16 = C.c_int16
SIZE = C.c_size_t
VOID = C.c_void_p
B = C.c_bool
STR = C.c_char_p
EXPERIMENTAL = 0x10000

class Variable(C.Structure):
    _fields_ = [('key', STR), ('value', STR)]

class GameInfo(C.Structure):
    _fields_ = [('path', STR), ('data', VOID), ('size', SIZE), ('meta', STR)]

class GameInfoExt(C.Structure):
    _fields_ = [('full_path', STR), ('archive_path', STR), ('archive_file', STR),
                ('dir', STR), ('name', STR), ('ext', STR), ('meta', STR),
                ('data', VOID), ('size', SIZE), ('file_in_archive', B),
                ('persistent_data', B)]

class LogCallback(C.Structure):
    _fields_ = [('log', VOID)]

ENV = C.CFUNCTYPE(B,U,VOID)
VIDEO = C.CFUNCTYPE(None,VOID,U,U,SIZE)
SAMPLE = C.CFUNCTYPE(None,I16,I16)
BATCH = C.CFUNCTYPE(SIZE,C.POINTER(I16),SIZE)
POLL = C.CFUNCTYPE(None)
INPUT = C.CFUNCTYPE(I16,U,U,U,U)
LOG = C.CFUNCTYPE(None,C.c_int,STR)

KEYS = {'B':0,'Y':1,'SELECT':2,'START':3,'UP':4,'DOWN':5,'LEFT':6,'RIGHT':7,
        'A':8,'X':9,'L':10,'R':11}

def fixture_files(work):
    card = work/'melonDS DS'/'dldi_sd_card'
    music = card/'Music'
    album = music/'Album'
    corrupt = music/'Broken'
    photos = card/'Photos'
    for p in (album, corrupt, photos):
        p.mkdir(parents=True, exist_ok=True)
    # Non-musical synthetic test tones at distinct frequencies. No song assets.
    for name, freq, fmt, codec, dur in [('01-tone.mp3',440,'mp3','libmp3lame',2),
                                      ('03-tone.aac',880,'adts','aac',4),
                                      ('04-tone.m4a',660,'ipod','aac',4)]:
        subprocess.run(['ffmpeg','-hide_banner','-loglevel','error','-y','-f','lavfi',
                        '-i',f'sine=frequency={freq}:sample_rate=22050:duration={dur}',
                        '-ac','2','-c:a',codec,'-b:a','64k','-f',fmt,str(album/name)],
                       check=True)
    (album/'02-corrupt.mp3').write_bytes(b'bad track\x00'*50)
    (corrupt/'bad1.mp3').write_bytes(b'bad track\x00'*10)
    (corrupt/'bad2.aac').write_bytes(b'bad track\x00'*10)
    img=Image.new('RGB',(160,100),'#ed5f4c')
    draw=ImageDraw.Draw(img);draw.rectangle((80,0,159,99),fill='#236cbd')
    img.save(photos/'test.jpg',quality=90)
    img.transpose(Image.Transpose.FLIP_LEFT_RIGHT).save(photos/'test.png')
    return card

class Core:
    def __init__(self, lib, rom, work, overrides):
        self.core=C.CDLL(str(lib))
        self.keys=0
        self.pointer=None
        self.pixfmt=1
        self.frame=None
        self.screenshot_image=None
        self.frames=0
        self.audio=[]
        self.record_audio=False
        self.options={}
        self.overrides=overrides
        self.work=work
        self.keep={}
        self.shutdown=False
        self.errors=[]
        data=rom.read_bytes()
        self.rom_data=C.create_string_buffer(data)
        self.game=GameInfo(str(rom).encode(), C.addressof(self.rom_data), len(data), None)
        self.gameext=GameInfoExt(str(rom).encode(),None,None,str(rom.parent).encode(),
                                  rom.stem.encode(),b'nds',None,C.addressof(self.rom_data),
                                  len(data),False,True)
        self.gameextptr=C.pointer(self.gameext)
        self.cbs=[ENV(self.env), VIDEO(self.video), SAMPLE(self.sample),BATCH(self.batch),
                  POLL(lambda:None),INPUT(self.input), LOG(self.log)]
        core=self.core
        for name, ct, cb in zip(['environment','video_refresh','audio_sample','audio_sample_batch',
                                 'input_poll','input_state'],
                                [ENV,VIDEO,SAMPLE,BATCH,POLL,INPUT], self.cbs):
            f=getattr(core,'retro_set_'+name);f.argtypes=[ct];f.restype=None;f(cb)
        core.retro_load_game.argtypes=[C.POINTER(GameInfo)]
        core.retro_load_game.restype=B
        core.retro_set_controller_port_device.argtypes=[U,U]
        core.retro_init()
        core.retro_set_controller_port_device(0,1)
        if not core.retro_load_game(C.byref(self.game)):
            raise RuntimeError('Core declined ROM (read diagnostics above)')
        print('Core loaded',rom,flush=True)

    def setval(self, data, typ, val):
        C.cast(data,C.POINTER(typ))[0]=val
        return True

    def putstr(self,data,string):
        if string not in self.keep:
            self.keep[string]=string.encode()
        return self.setval(data,STR,self.keep[string])

    def env(self,cmd,data):
        try:
            if cmd in (2,17): return self.setval(data,B,False)
            if cmd==3: return self.setval(data,B,True)
            if cmd==7:
                self.shutdown=True; return True
            if cmd==9: return self.putstr(data,str(self.work/'system'))
            if cmd==10:
                self.pixfmt=C.cast(data,C.POINTER(C.c_int))[0];return self.pixfmt in (0,1,2)
            if cmd==16:
                v=C.cast(data,C.POINTER(Variable));n=0
                while v[n].key:
                    key=v[n].key.decode();desc=v[n].value.decode()
                    vals=desc.split('; ',1)[-1].split('|')
                    default=vals[0]
                    chosen=self.overrides.get(key,default)
                    if chosen not in vals:
                        print('Invalid option',key,chosen,'choices',vals);chosen=default
                    self.options[key]=chosen
                    n+=1
                print('Core options',self.options,flush=True)
                return True
            if cmd==15:
                v=C.cast(data,C.POINTER(Variable))
                key=v[0].key.decode()
                s=self.options.get(key,self.overrides.get(key))
                if s is None:return False
                self.keep[s]=s.encode();v[0].value=self.keep[s];return True
            if cmd==27:
                C.cast(data,C.POINTER(LogCallback))[0].log=C.cast(self.cbs[-1],VOID).value
                return True
            if cmd==30 or cmd==31 or cmd==79 or cmd==80:
                return self.putstr(data,str(self.work))
            if cmd==38:return self.putstr(data,'DSiMedia QA')
            if cmd==39:return self.setval(data,U,0)
            if cmd==(47|EXPERIMENTAL): return self.setval(data,U,3)
            if cmd==(49|EXPERIMENTAL): return self.setval(data,B,False)
            if cmd==(50|EXPERIMENTAL):return self.setval(data,C.c_float,60)
            if cmd==(51|EXPERIMENTAL): return True
            if cmd==52:return self.setval(data,U,0)
            if cmd==59:return self.setval(data,U,0)
            if cmd==61:return self.setval(data,U,1)
            if cmd==66:
                return self.setval(data,C.POINTER(GameInfoExt),self.gameextptr)
            if cmd==74:return self.setval(data,B,False)
            if cmd==(81|EXPERIMENTAL):return self.setval(data,U,32768)
            if cmd==24:return self.setval(data,C.c_uint64,(1<<1)|(1<<6))
            if cmd in (1,8,11,18,32,34,35,37,44,55,63,65,69,36|EXPERIMENTAL,42|EXPERIMENTAL):
                return True
            if cmd in (6,60):
                if data:
                    s=C.cast(data,C.POINTER(STR))[0]
                    print('Core message',s.decode(errors='replace') if s else '')
                return True
            return False
        except Exception as e:
            self.errors.append(e); print('Environment error',cmd,e,flush=True);return False

    def log(self,level,fmt):
        # libretro's logging API is variadic. Only retain the format text;
        # args may be absent or arbitrary types. Do not dereference them.
        if level>=2 and fmt:print('Core log:',fmt.decode(errors='replace').rstrip(),flush=True)

    def video(self,data,w,h,pitch):
        if not data or data==VOID(-1).value:return
        self.frames+=1
        bpp=4 if self.pixfmt==1 else 2
        if w*h>16000000 or pitch<w*bpp:return
        self.frame=(C.string_at(data,pitch*h),w,h,pitch,bpp)

    def screenshot(self,path):
        from PIL import Image
        import numpy as np
        if self.frame is None:raise RuntimeError('No rendered frame')
        raw,w,h,pitch,bpp=self.frame
        if bpp==4:
            im=Image.frombytes('RGB',(w,h),raw,'raw','BGRX',pitch,1)
        else:
            rows=np.frombuffer(raw,dtype='<u2').reshape(h,pitch//2)[:,:w]
            g_bits=6 if self.pixfmt==2 else 5
            r=(rows>>(g_bits+5))&31
            g=(rows>>5)&((1<<g_bits)-1);b=rows&31
            rgb=np.stack((r*255//31,g*255//((1<<g_bits)-1),b*255//31),axis=-1).astype('uint8')
            im=Image.fromarray(rgb)
        self.screenshot_image=im
        im.save(path)
        print('Screen',path,w,h,len(im.getcolors(1<<24) or []),'colors',flush=True)
        if len(im.getcolors(1<<24) or [])<2:
            raise AssertionError('Blank screen')

    def check_pixel(self, spec):
        x,y,color,tolerance=spec
        assert self.screenshot_image is not None, 'Snapshot before pixel assertion'
        pixel=self.screenshot_image.getpixel((x,y))
        expected=tuple(bytes.fromhex(color.lstrip('#')))
        print('Pixel',x,y,pixel,'expected',expected,flush=True)
        assert max(abs(a-b) for a,b in zip(pixel,expected))<=tolerance,(pixel,expected)

    def sample(self,l,r):
        if self.record_audio:self.audio.extend((l,r))

    def batch(self,ptr,count):
        if self.record_audio:
            self.audio.extend(C.cast(ptr,C.POINTER(I16*(2*count))).contents)
        return count

    def input(self,port,device,index,id):
        if port:return 0
        device &= 255
        if device==1:
            return self.keys if id==256 else (self.keys>>id)&1
        if device==6 and self.pointer:
            x,y=self.pointer
            if id==0:return -32767+int(x*65534/255)
            if id==1:return -32767+int((192+y)*65534/383)
            if id==2:return 1
            if id==3:return 1
        return 0

    def run(self,count):
        for _ in range(count):
            if self.shutdown:break
            self.core.retro_run()
        if self.errors:raise self.errors[0]

    def audio_check(self,tone=None,quiet=False):
        import numpy as np
        a=np.asarray(self.audio,dtype='float64').reshape(-1,2).mean(axis=1)
        if len(a)==0:raise AssertionError('No audio callback samples')
        rms=float(np.sqrt(np.mean(a*a)))
        print('Audio samples',len(a),'rms',rms,flush=True)
        if quiet:
            assert rms<100,rms
        else:
            assert rms>100,rms
        if tone is not None:
            f=np.fft.rfft(a*np.hanning(len(a)))
            freqs=np.fft.rfftfreq(len(a),1/32768.)
            index=int(np.argmax(np.abs(f[1:]))+1)
            print('Strongest frequency',freqs[index],flush=True)
            assert abs(freqs[index]-tone)<max(10,tone*.05),(freqs[index],tone)

    def close(self):
        self.core.retro_unload_game();self.core.retro_deinit()

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('rom',type=pathlib.Path)
    p.add_argument('--core',required=True,type=pathlib.Path)
    p.add_argument('--work',required=True,type=pathlib.Path)
    p.add_argument('--actions',type=pathlib.Path)
    p.add_argument('--fixtures',action='store_true')
    p.add_argument('--option',action='append',default=[])
    args=p.parse_args()
    work=args.work.resolve();work.mkdir(parents=True,exist_ok=True)
    (work/'system').mkdir(exist_ok=True)
    if args.fixtures:fixture_files(work)
    opts={'melonds_console_mode':'ds','melonds_homebrew_sdcard':'enabled',
          'melonds_homebrew_sync_sdcard_to_host':'enabled','melonds_homebrew_readonly':'disabled',
          'melonds_jit_enable':'disabled','melonds_network_mode':'disabled'}
    opts.update(dict(x.split('=',1) for x in args.option))
    core=Core(args.core.resolve(),args.rom.resolve(),work,opts)
    actions=json.loads(args.actions.read_text()) if args.actions else [{'run':180},{'snapshot':'boot'}]
    try:
        for action in actions:
            print('Action',action,flush=True)
            if 'run' in action:core.run(action['run'])
            if 'press' in action:
                core.keys=1<<KEYS[action['press']];core.run(action.get('hold',2));core.keys=0;core.run(action.get('wait',15))
            if 'touch' in action:
                core.pointer=tuple(action['touch']);core.run(action.get('hold',2));core.pointer=None;core.run(action.get('wait',15))
            if 'snapshot' in action:core.screenshot(work/(action['snapshot']+'.png'))
            if 'pixel' in action:core.check_pixel(action['pixel'])
            if 'audio_reset' in action:core.audio=[];core.record_audio=True
            if 'audio_nonzero' in action:core.audio_check()
            if 'audio_quiet' in action:core.audio_check(quiet=True)
            if 'tone' in action:core.audio_check(tone=action['tone'])
        print('Rendered frames:',core.frames,flush=True)
    finally:
        core.close()

if __name__=='__main__':main()
