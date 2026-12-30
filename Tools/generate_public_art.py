#!/usr/bin/env python3
"""Original release-only CroS monochrome artwork; no external image inputs.

Run with Python 3 + Pillow, passing the public firmware directory.
The program regenerates only the named sprites and the boot wordmark.
It preserves API symbols, dimensions, stride and pixel format.
"""
from pathlib import Path
import argparse
import re
from PIL import Image, ImageDraw

BLACK=(22,22,22,255)
WHITE=(255,255,255,255)
GRAY=(205,205,205,255)
DARK=(85,85,85,255)
CLEAR=(0,0,0,0)
S=4

class Canvas:
    def __init__(self,draw,scale=1,offset=(0,0)):
        self.d=draw;self.scale=scale;self.ox,self.oy=offset
    def p(self,x,y):
        return (round((x*self.scale+self.ox)*S),round((y*self.scale+self.oy)*S))
    def bounds(self,b):
        return (*self.p(*b[:2]),*self.p(*b[2:]))
    def line(self,points,w=3,c=BLACK):
        self.d.line([self.p(*v) for v in points],fill=c,width=max(1,round(w*self.scale*S)),joint='curve')
    def rect(self,b,fill=WHITE,outline=BLACK,w=2.6,r=0):
        if r:self.d.rounded_rectangle(self.bounds(b),radius=round(r*self.scale*S),fill=fill,outline=outline,width=max(1,round(w*self.scale*S)))
        else:self.d.rectangle(self.bounds(b),fill=fill,outline=outline,width=max(1,round(w*self.scale*S)))
    def ell(self,b,fill=WHITE,outline=BLACK,w=2.6):
        self.d.ellipse(self.bounds(b),fill=fill,outline=outline,width=max(1,round(w*self.scale*S)))
    def poly(self,points,fill=WHITE,outline=BLACK,w=2.6):
        self.d.polygon([self.p(*v) for v in points],fill=fill)
        if outline:self.line(points+[points[0]],w,outline)
    def arc(self,b,start,end,w=3,c=BLACK):
        self.d.arc(self.bounds(b),start,end,fill=c,width=max(1,round(w*self.scale*S)))

def document(c,kind='text'):
    c.poly([(8,4),(28,4),(40,16),(40,44),(8,44)],WHITE)
    c.line([(28,4),(28,16),(40,16)],2.5)
    if kind in ('text','textpad','log'):
        for y,xe in [(23,32),(29,32),(35,26)]:c.line([(15,y),(xe,y)],2.7)
    elif kind=='pdf':
        for y in (23,29,35):c.line([(14,y),(34,y)],2.3)
        c.rect((14,20,20,38),BLACK,None)
    elif kind=='sheet':
        c.rect((14,20,34,38),GRAY)
        for x in (21,27):c.line([(x,20),(x,38)],1.7)
        for y in (26,32):c.line([(14,y),(34,y)],1.7)
    elif kind=='unknown':
        c.arc((16,19,31,31),180,445,3);c.line([(23,30),(23,34)],3);c.ell((21,37,25,41),BLACK,None)
    elif kind=='audio':
        c.line([(23,23),(23,36),(23,23),(32,20),(32,32)],3);c.ell((16,32,23,39),BLACK,None);c.ell((25,28,32,35),BLACK,None)
    elif kind=='picture':
        c.rect((14,21,34,37),WHITE)
        c.ell((26,24,30,28),BLACK,None);c.poly([(15,35),(22,26),(29,35)],GRAY)
    else:
        c.rect((15,21,33,38),GRAY);c.line([(18,30),(24,24),(30,30),(24,36),(18,30)],2)

def glyph(c,n):
    if n in ('files','folder'):
        c.poly([(4,10),(18,10),(22,15),(44,15),(44,40),(4,40)],GRAY)
        c.poly([(4,18),(40,18),(44,23),(39,42),(4,42)],WHITE)
        c.line([(10,24),(32,24)],2)
    elif n in ('text','textpad','log','pdf','unknown','sheet','audio','picture','wad'):document(c,n)
    elif n in ('package','package48','packages'):
        c.poly([(5,15),(24,5),(43,15),(43,35),(24,44),(5,35)],WHITE)
        c.line([(5,15),(24,25),(43,15)],3);c.line([(24,25),(24,44)],3)
        c.line([(14,10),(34,20),(34,29)],2.8)
    elif n in ('settings','normal','charging','low','unknownbattery'):
        c.rect((4,12,40,36),WHITE,BLACK,3,2);c.rect((40,20,45,28),BLACK,None)
        if n in ('settings','normal'):c.rect((9,17,31,31),GRAY,BLACK,1)
        elif n=='charging':c.poly([(25,14),(14,26),(23,26),(20,34),(34,21),(25,21)],BLACK,None)
        elif n=='low':c.rect((9,17,14,31),BLACK,None)
        else:
            c.arc((16,17,28,27),180,440,3);c.ell((21,30,25,34),BLACK,None)
    elif n=='about':
        c.ell((7,7,41,41),WHITE,BLACK,3)
        c.ell((21,12,27,18),BLACK,None);c.rect((21,22,27,34),BLACK,None,r=1)
    elif n=='appearance':
        c.rect((7,8,41,36),WHITE,BLACK,3,3)
        for i,t in enumerate([BLACK,DARK,GRAY,WHITE]):c.rect((11+i*6,14,17+i*6,29),t,None)
        c.line([(17,41),(31,41)],3)
    elif n=='brightness':
        c.ell((14,14,34,34),GRAY,BLACK,3)
        for p,q in [((24,3),(24,10)),((24,38),(24,45)),((3,24),(10,24)),((38,24),(45,24)),((9,9),(14,14)),((34,34),(39,39)),((9,39),(14,34)),((34,14),(39,9))]:c.line([p,q],2.8)
    elif n in ('wifi','transfer'):
        for b in [(3,9,45,51),(11,18,37,44),(19,27,29,37)]:c.arc(b,214,326,3.5)
        c.ell((21,35,27,41),BLACK,None)
        if n=='transfer':
            c.line([(34,29),(34,43)],3);c.poly([(29,36),(34,29),(39,36)],BLACK,None)
    elif n in ('lora','network'):
        pts=[(24,6),(8,24),(39,20),(16,40),(36,40)]
        for a,b in [(0,1),(0,2),(1,3),(1,2),(2,4),(3,4)]:c.line([pts[a],pts[b]],2.8)
        for x,y in pts:c.ell((x-4,y-4,x+4,y+4),WHITE,BLACK,2.5)
    elif n=='bluetooth':
        c.line([(11,11),(36,35),(24,44),(24,4),(36,14),(11,37)],3.3)
    elif n in ('disk','extDisk','intDisk'):
        c.rect((5,5,43,43),WHITE,BLACK,3,5);c.rect((12,7,34,20),GRAY,BLACK,2)
        c.rect((13,28,35,40),WHITE,BLACK,2)
        c.rect((28,8,32,18),BLACK,None)
    elif n=='diskUsage':
        c.ell((5,5,43,43),GRAY,BLACK,3);c.poly([(24,24),(24,5),(39,11),(43,24)],BLACK,None)
        c.line([(24,5),(24,24),(43,24)],2.5,WHITE)
    elif n=='sound':
        c.poly([(5,18),(15,18),(27,8),(27,40),(15,30),(5,30)],WHITE)
        c.arc((18,12,39,36),-67,67,3);c.arc((13,5,46,43),-67,67,2.5)
    elif n=='keyboard':
        c.rect((3,10,45,38),WHITE,BLACK,3,4)
        for y in (16,23):
            for x in (8,15,22,29,36):c.rect((x,y,x+4,y+4),BLACK,None)
        c.rect((12,31,36,34),BLACK,None)
    elif n in ('task','monitor'):
        c.rect((5,7,43,37),WHITE,BLACK,3,3)
        c.line([(9,23),(14,23),(19,13),(24,30),(29,20),(39,20)],3)
        c.line([(24,37),(24,42)],3);c.line([(15,43),(33,43)],3)
    elif n=='clipboard':
        c.rect((9,8,39,43),WHITE,BLACK,3,3);c.rect((16,4,32,13),GRAY,BLACK,2,3)
        for y in (21,29,37):
            c.rect((14,y-2,17,y+1),BLACK,None);c.line([(23,y),(33,y)],2.6)
    elif n=='notifications':
        c.poly([(8,33),(12,27),(12,17),(16,10),(24,7),(32,10),(36,17),(36,27),(40,33)],WHITE)
        c.line([(8,33),(40,33)],3);c.ell((20,36,28,43),BLACK,None)
        c.line([(24,4),(24,8)],3)
    elif n in ('power','startup'):
        c.arc((7,7,41,41),-55,235,4);c.line([(24,3),(24,23)],4)
    elif n=='screensaver':
        c.rect((4,8,44,36),WHITE,BLACK,3,3);c.line([(16,42),(32,42)],3);c.line([(24,37),(24,42)],3)
        c.poly([(27,12),(23,18),(24,24),(30,27),(35,24),(28,22)],BLACK,None)
        for q in [(13,16),(15,27),(37,13)]:c.ell((q[0]-1,q[1]-1,q[0]+1,q[1]+1),BLACK,None)
    elif n=='accessibility':
        c.ell((19,5,29,15),BLACK,None);c.line([(9,18),(24,21),(39,18)],3.4)
        c.line([(24,19),(24,29),(15,43)],3.4);c.line([(24,29),(33,43)],3.4)
    elif n=='screenshot':
        c.rect((5,11,43,37),WHITE,BLACK,3,4);c.rect((15,7,28,12),WHITE,BLACK,2)
        c.ell((16,16,32,32),GRAY,BLACK,3);c.ell((21,21,27,27),BLACK,None)
    elif n in ('trashEmpty','trashFull'):
        c.poly([(11,13),(37,13),(34,43),(14,43)],WHITE if n=='trashEmpty' else GRAY)
        c.line([(7,11),(41,11)],3);c.rect((18,5,30,10),WHITE,BLACK,2)
        for x in (19,24,29):c.line([(x,18),(x,37)],2)
        if n=='trashFull':c.poly([(13,11),(15,3),(24,7),(31,3),(36,11)],GRAY)
    elif n=='backup':
        c.rect((6,26,42,42),WHITE,BLACK,3,3);c.line([(10,33),(38,33)],2)
        c.rect((31,36,36,39),BLACK,None)
        c.line([(24,7),(24,28)],3);c.poly([(15,15),(24,5),(33,15)],BLACK,None)
    elif n=='player':
        c.rect((4,9,44,38),WHITE,BLACK,3,4);c.poly([(19,14),(19,31),(32,22)],BLACK,None)
        c.line([(11,43),(37,43)],3)
    elif n=='view':
        c.rect((5,6,43,42),WHITE,BLACK,3,3);c.ell((28,12,35,19),BLACK,None)
        c.poly([(7,35),(18,20),(28,31),(34,25),(41,35)],GRAY);c.line([(7,36),(41,36)],2)
    elif n=='radio':
        c.line([(33,12),(42,4)],3);c.rect((4,12,44,41),WHITE,BLACK,3,4)
        c.rect((9,17,37,24),GRAY,BLACK,2);c.ell((10,28,20,38),WHITE,BLACK,2)
        for x in (25,30,35):c.line([(x,29),(x,37)],2)
    elif n=='terminal':
        c.rect((4,8,44,40),WHITE,BLACK,3,3);c.rect((8,13,40,36),BLACK,None)
        c.line([(13,20),(19,25),(13,30)],2.6,WHITE);c.line([(24,30),(33,30)],2.6,WHITE)
    elif n=='calendar':
        c.rect((5,9,43,44),WHITE,BLACK,3,3);c.rect((7,12,41,20),GRAY,None)
        for x in (14,34):c.line([(x,4),(x,15)],3.5)
        for y in (25,32,38):
            for x in (13,22,31):c.rect((x,y,x+4,y+3),BLACK,None)
    elif n=='weather':
        c.ell((21,6,39,24),GRAY,BLACK,2.6)
        for p,q in [((30,2),(30,5)),((43,7),(40,10)),((42,16),(46,16))]:c.line([p,q],2.5)
        c.poly([(6,36),(6,28),(11,23),(17,23),(21,17),(28,17),(34,23),(39,25),(42,30),(42,36)],WHITE)
    elif n=='games':
        c.poly([(6,14),(42,14),(46,32),(41,39),(31,29),(17,29),(7,39),(2,32)],WHITE)
        c.line([(8,22),(20,22)],3);c.line([(14,16),(14,28)],3)
        c.ell((29,18,34,23),BLACK,None);c.ell((36,23,41,28),BLACK,None)
    elif n=='contacts':
        c.rect((9,5,40,43),WHITE,BLACK,3,2);c.ell((18,11,30,23),GRAY,BLACK,2)
        c.arc((13,22,35,40),180,360,3)
        for y in (15,25,35):c.line([(5,y),(12,y)],3)
    elif n=='minefield':
        c.ell((14,14,34,34),GRAY,BLACK,3)
        for p,q in [((24,3),(24,14)),((24,34),(24,45)),((3,24),(14,24)),((34,24),(45,24)),((7,7),(17,17)),((31,31),(41,41)),((7,41),(17,31)),((31,17),(41,7))]:c.line([p,q],3)
        c.ell((20,20,25,25),WHITE,None)
    elif n in ('sliding','wordSearch','blocks'):
        c.rect((5,5,43,43),WHITE,BLACK,3)
        for y in range(3):
            for x in range(3):
                if n=='sliding' and (x,y)==(2,2):continue
                if n=='blocks' and (x,y) not in [(0,0),(1,0),(1,1),(2,1),(2,2)]:continue
                b=(9+11*x,9+11*y,18+11*x,18+11*y)
                c.rect(b,GRAY if (x+y)%2==0 else WHITE,BLACK,1.5)
                if n=='wordSearch':c.line([(b[0]+2,b[1]+2),(b[2]-2,b[3]-2)],1.7)
    elif n in ('solitaire','memory','mahjong'):
        c.rect((5,10,29,42),GRAY,BLACK,2.5,3)
        c.rect((19,5,43,37),WHITE,BLACK,2.5,3)
        if n=='solitaire':c.poly([(31,12),(38,21),(31,30),(24,21)],BLACK,None)
        elif n=='memory':
            for x,y in [(12,20),(19,31),(27,14),(35,26)]:c.ell((x-2,y-2,x+2,y+2),BLACK,None)
        else:
            for y in (13,20,27):c.line([(25,y),(37,y)],2.5)
    elif n=='chess':
        c.poly([(8,39),(40,39),(36,43),(12,43)],GRAY)
        c.poly([(13,38),(16,30),(17,19),(10,10),(19,13),(24,5),(29,13),(38,10),(31,19),(32,30),(35,38)],WHITE)
        c.line([(17,23),(31,23)],3)
    elif n=='naval':
        c.poly([(5,28),(43,28),(35,39),(12,39)],GRAY)
        c.rect((15,17,33,28),WHITE,BLACK,2);c.line([(23,7),(23,17)],3);c.line([(23,8),(34,13)],3)
        c.line([(4,43),(14,41),(24,43),(34,41),(44,43)],2)
    elif n=='paddle':
        c.rect((5,10,10,31),BLACK,None);c.rect((38,18,43,39),BLACK,None);c.ell((20,20,27,27),BLACK,None)
        for y in (5,15,25,35,43):c.line([(24,y),(24,y+3)],1.7,GRAY)
    elif n=='space':
        c.poly([(24,5),(39,35),(29,31),(24,41),(19,31),(9,35)],WHITE)
        c.ell((20,17,28,25),GRAY,BLACK,2);c.line([(20,38),(20,45)],2.5);c.line([(28,38),(28,45)],2.5)
    elif n=='doom':
        # Generic original gate-and-target icon, not a game logo or a game asset.
        c.rect((5,5,43,43),BLACK,None, r=4)
        c.poly([(12,35),(12,18),(20,10),(28,10),(36,18),(36,35)],GRAY,WHITE,2.5)
        c.ell((18,18,30,30),BLACK,WHITE,2);c.line([(24,14),(24,22)],2,WHITE)
        c.line([(24,26),(24,34)],2,WHITE);c.line([(14,24),(21,24)],2,WHITE);c.line([(27,24),(34,24)],2,WHITE)
    elif n=='todo':glyph(c,'clipboard');c.line([(17,27),(21,31),(31,19)],3.4)
    elif n=='book':
        c.poly([(4,8),(17,8),(24,13),(31,8),(44,8),(44,39),(30,39),(24,43),(18,39),(4,39)],WHITE)
        c.line([(24,13),(24,43)],2.5)
        for y in (17,24,31):
            c.line([(9,y),(19,y)],2);c.line([(29,y),(39,y)],2)
    else:raise ValueError(f'No original artwork design for {n}')

def ink_alpha(r,g,b,a):
    level=max(0,min(255,round(((255-(r+g+b)/3)*255)/233)))
    return round(a*level/255)

def ink_image(im):
    return Image.frombytes('RGBA',im.size,bytes(v for r,g,b,a in im.getdata() for v in (0,0,0,ink_alpha(r,g,b,a))))

def render(n,size,settings=False):
    im=Image.new('RGBA',(48*S,48*S),CLEAR);draw=ImageDraw.Draw(im);c=Canvas(draw)
    if settings:
        # Original matching control-panel tiles: a small offset shadow, white
        # rounded plate, black border, and a small bottom-left tab.
        c.rect((9,8,45,45),DARK,None,r=6)
        c.rect((4,4,42,41),WHITE,BLACK,2,r=6)
        c.rect((2,24,8,34),WHITE,BLACK,2,r=2)
        c=Canvas(draw,.69,(6.5,5.5))
    glyph(c,n)
    return im.resize((size,size),Image.Resampling.LANCZOS)

# Only externally supplied or uncertain rasters are changed. The original
# field utility and desktop disk artwork, plus original file-type art, remain.
TARGETS={
    'CrowBatteryArt.h':None,
    'CrowCoreArt.h':None,
    'CrowDesktopArt.h':None,
    'CrowFileArt.h':{'folderPixels','packagePixels','package48Pixels'},
    'CrowGamesArt.h':None,
    'CrowLauncherArt.h':None,
    'CrowNativeDoomArt.h':None,
    'CrowSystemArt.h':None,
    'CrowSystemFolderArt.h':None,
    'CrowVolumeArt.h':{'soundPixels'},
}
SYSTEM={'CrowCoreArt.h','CrowSystemArt.h','CrowSystemFolderArt.h'}
PANEL={'accessibility','screensaver','backup','settings'}
ARRAY=re.compile(r'(alignas\(\d+\)\s+static const (uint8_t|uint32_t) (\w+)\[([^\]]*)\]\s*=\s*\{)(.*?)(\};)',re.S)

def render_array(f,body,selected):
    seen=[]
    def change(m):
        decl,typ,name,dim,old,end=m.groups()
        if selected is not None and name not in selected:return m.group(0)
        side=int(dim.split('*')[0]) if re.fullmatch(r'\d+\*\d+',dim) else 48
        key=name.removesuffix('Pixels')
        if f=='CrowNativeDoomArt.h':key='doom'
        if f=='CrowBatteryArt.h' and key=='unknown':key='unknownbattery'
        im=render(key,side,f in SYSTEM or key in PANEL)
        if f in ('CrowGamesArt.h','CrowLauncherArt.h','CrowFileArt.h'):
            im=ink_image(im)
        rgba=list(im.getdata())
        if typ=='uint32_t':vals=[(a<<24)|(r<<16)|(g<<8)|b for r,g,b,a in rgba]
        else:vals=[v for r,g,b,a in rgba for v in (b,g,r,a)]
        assert len(vals)==len(re.findall(r'0[xX][0-9a-fA-F]+|\b[0-9]+\b',old)),(f,name,len(vals))
        lines=['  '+','.join('0' if not v else hex(v) for v in vals[i:i+16])+',' for i in range(0,len(vals),16)]
        seen.append(name)
        return decl+'\n'+'\n'.join(lines)+'\n'+end
    body=ARRAY.sub(change,body)
    if selected is not None:assert set(seen)==selected,(f,seen)
    else:assert seen,f
    # Remove legacy art provenance comments (but not other code or descriptors)
    body=re.sub(r'^// (?:User-supplied|User supplied|Native 48x48 artwork|Native LVGL rasters|Carbon battery SVGs|Word Search uses|The original|Original Inkline solid).*\n','',body,flags=re.M)
    body=body.replace('// Public-release original artwork generated with Tools/generate_public_art.py.\n// Symbols and native image dimensions are unchanged.\n','')
    body=body.replace('#pragma once','#pragma once\n// Public-release original artwork generated with Tools/generate_public_art.py.\n// Symbols and native image dimensions are unchanged.',1)
    return body,len(seen)

def boot_header():
    # Original wordmark on black: geometric bird silhouette and hand-drawn
    # monoline letters, no font file or uploaded artwork.
    im=Image.new('RGB',(328*S,113*S),(0,0,0));d=ImageDraw.Draw(im)
    w=(245,245,245);g=(185,185,185)
    def pl(p,col=w):d.polygon([(int(x*S),int(y*S)) for x,y in p],fill=col)
    def ln(p,width=8,col=w):d.line([(int(x*S),int(y*S)) for x,y in p],fill=col,width=width*S,joint='curve')
    def el(b,col=w):d.ellipse(tuple(int(v*S) for v in b),fill=col)
    # White crow in flight, independent geometric silhouette.
    pl([(12,70),(31,51),(47,14),(69,48),(93,36),(108,45),(92,51),(80,69),(58,79),(24,92),(37,74)],w)
    pl([(47,36),(60,54),(51,67),(39,76)],g);el((80,43,84,47),(0,0,0))
    # CroS lettering constructed from strokes.
    ln([(155,31),(141,23),(124,28),(117,40),(117,69),(127,82),(142,86),(156,78)],9)
    ln([(169,47),(169,83)],7);ln([(169,59),(180,47),(193,47)],9)
    ln([(207,52),(218,47),(229,52),(233,63),(233,73),(226,83),(214,84),(204,76),(203,63),(207,52)],8)
    ln([(303,31),(289,23),(273,26),(265,35),(265,46),(277,54),(292,57),(302,65),(302,76),(291,85),(276,85),(263,78)],9)
    im=im.resize((328,113),Image.Resampling.LANCZOS)
    words=[(r>>3)<<11|(g>>2)<<5|(b>>3) for r,g,b in im.getdata()]
    runs=[];last=words[0];count=0
    for v in words:
        if v==last and count<255:count+=1
        else:runs.extend((count,last&255,last>>8));last=v;count=1
    runs.extend((count,last&255,last>>8))
    assert sum(runs[::3])==328*113
    rows=['  '+','.join(hex(v) for v in runs[i:i+24])+',' for i in range(0,len(runs),24)]
    return '#pragma once\n// Original public-release CroS wordmark. RGB565 run-length encoding.\n#include <stdint.h>\n#include <stddef.h>\nnamespace crowBootArt {\nstatic constexpr uint16_t width = 328, height = 113;\nstatic constexpr size_t pixels = size_t(width) * height;\nalignas(4) static const uint8_t rle[] = {\n'+'\n'.join(rows)+'\n};\n}\n',im

def write_csi(path,n):
    p=Path(path);p.parent.mkdir(parents=True,exist_ok=True)
    # Render actual monochrome ink; leave white interiors transparent in the
    # black-only CSP icon format.
    im=render(n,48)
    mask=bytes(ink_alpha(r,g,b,a) for r,g,b,a in im.getdata())
    p.write_bytes(b'CROSIC1\n'+mask)

def main():
    ap=argparse.ArgumentParser();ap.add_argument('firmware',type=Path)
    ap.add_argument('--packages-dir',type=Path)
    ap.add_argument('--preview',type=Path)
    args=ap.parse_args()
    total=0
    for f,chosen in TARGETS.items():
        p=args.firmware/f;body,count=render_array(f,p.read_text(),chosen)
        p.write_text(body);total+=count
    p=args.firmware/'CrowBootArt.h';body,boot=boot_header();p.write_text(body)
    if args.packages_dir:
        write_csi(args.packages_dir/'ToDo/ExtDisk/CroS/AppData/todo/icon.csi','todo')
        write_csi(args.packages_dir/'FieldLibrary/ExtDisk/CroS/AppData/field-library/icon.csi','book')
    if args.preview:
        names=['about','appearance','brightness','wifi','lora','bluetooth','diskUsage','sound','keyboard','task','clipboard','notifications','startup','log','settings','screensaver','accessibility','backup','files','textpad','radio','player','view','terminal','calendar','weather','games','transfer','contacts','pdf','package','minefield','sliding','memory','wordSearch','solitaire','chess','naval','mahjong','paddle','blocks','space','doom','todo','book']
        prev=Image.new('RGB',(600,((len(names)+5)//6)*90+120),(239,239,239));d=ImageDraw.Draw(prev)
        for i,n in enumerate(names):
            icon=render(n,48,i<18);x=(i%6)*100+26;y=(i//6)*90+5
            prev.paste(icon,(x,y),icon);d.text((x-13,y+52),n,fill=(22,22,22))
        prev.paste(boot,((600-328)//2,prev.height-113));args.preview.parent.mkdir(parents=True,exist_ok=True);prev.save(args.preview)
    print(f'{total} original replacement sprites + boot wordmark, existing descriptors retained.')

if __name__=='__main__':main()
