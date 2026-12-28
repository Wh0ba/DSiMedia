#!/usr/bin/env python3
"""UI entrypoint integration with mock audio state and real image/playlist modules."""
from pathlib import Path
from PIL import Image, ImageDraw
import subprocess, tempfile, shutil, sys, hashlib
root=Path(__file__).resolve().parents[1]
out=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else None
if out: out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory() as temp:
    t=Path(temp); e=t/"ui_host"
    subprocess.run(["cc","-std=c11","-O2","-Wall","-Wextra","-Werror",
                    "-Wno-unused-function","-Wno-unused-variable","-Wno-maybe-uninitialized",
                    "-DHOST_TEST","-DDM_GALLERY_HOST_TEST",
                    str(root/"tests/ui_host.c"),str(root/"src/dm_ui.c"),str(root/"src/playlist.c"),
                    str(root/"src/gallery.c"),str(root/"vendor/gallery/tjpgd.c"),str(root/"vendor/gallery/lodepng.c"),"-o",str(e)],check=True)
    # Test media is synthetic; no recordings are bundled.
    for d in ["sd:/Music","sd:/Pictures","sd:/DSiMedia","nand2:/photo/DCIM/100NIN02"]:
        (t/d).mkdir(parents=True)
    for name in ["Track10.m4a","Track1.mp3","Track2.aac"]:
        (t/"sd:/Music"/name).write_bytes(b"test fixture - mocked audio only")
    im=Image.new("RGB",(640,400),(124,187,211)); d=ImageDraw.Draw(im)
    d.ellipse((455,35,530,110),fill=(247,204,114))
    d.polygon([(0,260),(158,60),(327,259),(420,128),(640,294),(640,400),(0,400)],fill=(58,101,128))
    d.polygon([(0,310),(190,184),(344,300),(475,211),(640,292),(640,400),(0,400)],fill=(57,127,107))
    d.polygon([(0,342),(185,310),(355,344),(640,312),(640,400),(0,400)],fill=(30,85,77))
    im.save(t/"sd:/Pictures/Landscape.png")
    im.save(t/"nand2:/photo/DCIM/100NIN02/HNI_0001.JPG",quality=91)
    media={p:hashlib.sha256(p.read_bytes()).hexdigest() for p in t.rglob("*") if p.is_file() and p!=e}
    subprocess.run([str(e),str(t)],cwd=t,check=True)
    assert all(hashlib.sha256(p.read_bytes()).hexdigest()==digest for p,digest in media.items())
    if out:
        names=["music-top","music-bottom","photos-top","photos-bottom"]
        canvas=Image.new("RGB",(256*4+24,192*4+30),(19,30,40))
        for i,name in enumerate(names):
            pic=Image.open(t/(name+".ppm")).resize((512,384),Image.Resampling.NEAREST)
            canvas.paste(pic,((i//2)*524+6,(i%2)*399+6))
        canvas.save(out/"DSiMedia-UI-Preview.png")
