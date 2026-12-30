#!/usr/bin/env python3
"""Render a PDF to a self-contained CroS PDF page file (.cpdf) with Poppler."""
import argparse
import os
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

def ppm(path):
    with path.open("rb") as f:
        # Poppler writes P6 with a single whitespace separator after maxval.
        def token():
            c = f.read(1)
            while c and (c.isspace() or c == b"#"):
                if c == b"#":
                    f.readline()
                c = f.read(1)
            a = bytearray()
            while c and not c.isspace():
                a.extend(c)
                c = f.read(1)
            return bytes(a)
        magic, w, h, maximum = token(), int(token()), int(token()), int(token())
        if magic != b"P6" or maximum != 255 or not (1 <= w <= 1600 and 1 <= h <= 1600):
            raise ValueError("Unexpected Poppler PPM dimensions/format")
        if w * h * 3 > 1600 * 1600 * 3:
            raise ValueError("Page too large")
        pixels = f.read(w * h * 3)
        if len(pixels) != w * h * 3 or f.read(1):
            raise ValueError("Incomplete page")
    # Resize wide pages to the actual 900-pixel CroS content area.
    ow = min(w, 900)
    oh = max(1, round(h * ow / w))
    if ow != w:
        # Pillow is optional; no added installation dependency.
        try:
            from PIL import Image
            im = Image.frombytes("RGB", (w, h), pixels)
            pixels = im.resize((ow, oh), Image.Resampling.LANCZOS).tobytes()
        except ImportError:
            pixels = b"".join(pixels[(y*h//oh*w+x*w//ow)*3:(y*h//oh*w+x*w//ow)*3+3]
                              for y in range(oh) for x in range(ow))
    data = bytearray(ow * oh * 2)
    for i in range(ow * oh):
        r, g, b = pixels[i*3:i*3+3]
        v = ((r & 248) << 8) | ((g & 252) << 3) | (b >> 3)
        data[i*2] = v & 255
        data[i*2+1] = v >> 8
    return ow, oh, data

def prepare(source, dest):
    if not source.is_file() or source.suffix.lower() != ".pdf":
        raise ValueError("Select an existing PDF file")
    if dest.suffix.lower() != ".cpdf":
        raise ValueError("Output must have a .cpdf extension")
    if dest.exists():
        raise FileExistsError(f"Will not replace existing {dest}")
    if not (shutil.which("pdftoppm") and shutil.which("pdfinfo")):
        raise RuntimeError("Install Poppler first: sudo apt install poppler-utils")
    info = subprocess.run(["pdfinfo", str(source.resolve())], check=True, capture_output=True,
                          text=True, env={**os.environ, "LC_ALL":"C"}).stdout
    match = re.search(r"^Pages:\s+(\d+)\s*$", info, re.M)
    count = int(match.group(1)) if match else 0
    if not 1 <= count <= 2048:
        raise ValueError("Supported page count: 1–2048")
    dest.parent.mkdir(parents=True, exist_ok=True)
    # One PDF page at a time, even for large manuals. Write to a temporary
    # sibling and publish only once every page and its index are complete.
    with tempfile.TemporaryDirectory(prefix="cros-pdf-") as work:
        prefix=Path(work)/"page"
        fd, tmp = tempfile.mkstemp(prefix=".cros-pdf-", dir=dest.parent)
        try:
            with os.fdopen(fd, "w+b") as out:
                out.write(b"CROSPDF1"+struct.pack("<I",count)+bytes(count*8))
                for page in range(1,count+1):
                    subprocess.run(["pdftoppm","-f",str(page),"-l",str(page),"-singlefile",
                                   "-scale-to","1600",str(source.resolve()),str(prefix)], check=True)
                    w,h,data=ppm(prefix.with_suffix(".ppm"))
                    offset=out.seek(0,2)
                    if offset+len(data)>0x7fffffff:
                        raise ValueError("Prepared document exceeds 2 GB; split the PDF")
                    out.write(data)
                    out.seek(12+(page-1)*8)
                    out.write(struct.pack("<IHH",offset,w,h))
                    print(f"Page {page}/{count}: {w} x {h}",flush=True)
                out.flush();os.fsync(out.fileno())
            if dest.exists():
                raise FileExistsError(f"Will not replace existing {dest}")
            os.replace(tmp,dest)
        finally:
            if os.path.exists(tmp):
                os.unlink(tmp)
    print(f"Ready: {dest} — copy to Ext Disk and open in Files")

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pdf",type=Path)
    parser.add_argument("output",type=Path,nargs="?")
    args=parser.parse_args()
    try:
        prepare(args.pdf,args.output or args.pdf.with_suffix(".cpdf"))
    except (OSError,ValueError,RuntimeError,subprocess.CalledProcessError) as e:
        parser.exit(1,f"ERROR: {e}\n")
