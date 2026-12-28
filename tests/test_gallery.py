#!/usr/bin/env python3
"""Build and test the gallery without requiring a Nintendo console.

Only original synthetic DSiLink regression image fixtures; no personal or
protected images. The host maps SD/NAND camera names to temporary folders.
"""
from pathlib import Path
import shutil, subprocess, tempfile
root = Path(__file__).resolve().parents[1]
fixtures = root / "tests" / "gallery-fixtures"
if not fixtures.exists():
    fixtures = root / "base" / "DSiLink-0.5.1" / "tests" / "fixtures" / "gallery"
with tempfile.TemporaryDirectory() as tmp:
    d = Path(tmp)
    executable = d / "gallery_host"
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-fwrapv",
                    "-DDM_GALLERY_HOST_TEST", str(root/"src/gallery.c"),
                    str(root/"vendor/gallery/tjpgd.c"), str(root/"vendor/gallery/lodepng.c"),
                    str(root/"tests/gallery_host.c"), "-o", str(executable)], check=True)
    pictures = d / "sd:" / "pictures"
    pictures.mkdir(parents=True)
    for file in fixtures.glob("*"):
        shutil.copyfile(file, pictures / file.name)
    camera = d / "nand2:" / "photo" / "DCIM" / "100NIN02"
    camera.mkdir(parents=True)
    shutil.copyfile(fixtures/"640x480.jpg", camera/"HNI_0001.JPG")
    (pictures / "nested").mkdir()
    (pictures / "plain.txt").write_text("not an image")
    (pictures / "damaged.jpg").write_bytes(b"\xff\xd8bad-data")
    (pictures / "truncated.png").write_bytes(b"\x89PNG\r\n\x1a\n")
    shutil.copyfile(fixtures/"640x480.jpg", d/"sd:"/"escape.jpg")
    (pictures / "symlink.jpg").symlink_to(d/"sd:"/"escape.jpg")
    before = {f: f.read_bytes() for f in d.rglob("*") if f.is_file()}
    subprocess.run([str(executable)], cwd=d, check=True)
    assert before == {f: f.read_bytes() for f in d.rglob("*") if f.is_file()}, "Media tree changed"
