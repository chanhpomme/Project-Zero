"""Vector artwork for the race fairings. The two sides read independently."""
import math
import random
import subprocess
from pathlib import Path

from vehicle_glb import png


# Compact stencil alphabet for service labels. The racing numerals are
# drawn separately with sheared outlines and a clipped shoulder.
LETTERS = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789- ", (
    "E99F999","E99E99E","F88888F","E99999E","F88E88F","F88E888","F88B99F",
    "999F999","F66666F","711119F","99ACAA9","888888F","9FF9999","9DDBB99",
    "6999996","E99E888","69999B7","E99EAA9","F88F11F","F666666","999999F",
    "9999966","9999FF9","9966699","9996666","F11248F","6999996","2622227",
    "E11F88F","E11611E","999F111","F88E11E","788F99F","F112244","F99F99F",
    "F99F11E","000F000","0000000")))
CARBON = ('212633', 128, 46, 238, -2)
RUBBER = ('0c101a', 156, 38, 158, -24)
NICKEL = ('a4b0ba', 81, 214, 249, 11)
STEEL = ('495265', 96, 188, 249, 6)
INK = ('ebeef0', 88, 52, 255, 1)
AMBER = ('ffa329', 96, 102, 255, 1)


class Drawing:
    def __init__(self, stream, side):
        self.stream, self.side = stream, side

    def path(self, paint, *points):
        print(self.side, *bytes.fromhex(paint[0]), *paint[1:], len(points),
              *(round(v, 2) for pt in points for v in pt), file=self.stream)

    def cut(self, paint, l, t, r, b, d=0):
        self.path(paint, (l+d,t),(r-d,t),(r,t+d),(r,b-d),(r-d,b),(l+d,b),(l,b-d),(l,t+d))

    def disc(self, paint, x, y, radius, sides=32):
        self.path(paint, *((x+math.cos(i*math.tau/sides)*radius, y+math.sin(i*math.tau/sides)*radius)
                           for i in range(sides)))

    def label(self, paint, name, x, y, scale, vertical=False):
        for i, letter in enumerate(name):
            for row, pattern in enumerate(LETTERS[letter]):
                for col in range(4):
                    if int(pattern,16) & (8 >> col):
                        def point(a, b):
                            u=(i*5+col+a+.16*(7-row-b))*scale
                            v=(row+b)*scale
                            return (x+v,y-u) if vertical else (x+u,y+v)
                        self.path(paint, point(0,0),point(1,0),point(1,1),point(0,1))

    def numeral(self, digit, x, y, size, paint):
        def stroke(*pts):
            self.path(paint,*((x+size*(u+.19*(1-v)), y+size*v) for u,v in pts))
        # Gap at each corner leaves a narrow stencil bridge on the substrate.
        for s in ("abcedf","bc","abged","abgcd","fgbc","afgcd","afgecd","abc","abcdefg","abcdfg")[int(digit)]:
            if s in 'agd':
                v={'a':.085,'g':.5,'d':.915}[s]
                stroke((.008,v),(.089,v-.085),(.53,v-.085),(.61,v),(.53,v+.085),(.089,v+.085))
            else:
                u=0 if s in 'fe' else .45
                v=0 if s in 'bf' else .41
                stroke((u,v+.106),(u+.08,v+.19),(u+.17,v+.19),(u+.17,v+.405),
                       (u+.08,v+.405),(u,v+.485))


def paint_sheet(path, number, title, design):
    motif, dye, trim, digits = design
    body=(dye,82,112,255,0)
    accent=(trim,74,130,255,1)
    mark=(digits,83,60,255,1)
    rng=random.Random(number)
    with path.open('w') as stream:
        for i in range(2):
            d=Drawing(stream,i)
            d.cut(CARBON,0,0,1024,2048)
            d.cut(RUBBER,44,55,980,1993,115)
            d.cut(STEEL,51,62,973,1986,112)
            d.cut(body,60,71,964,1977,110)
            # Fore and aft service covers, with a bright machined return.
            for off,paint in ((0,RUBBER),(9,NICKEL),(13,CARBON)):
                d.path(paint,(60,1490+off),(262,1490+off),(413,1641+off),
                       (964,1641+off),(964,1867),(854,1977),(170,1977),(60,1867))
            if motif=='horn':
                for sign in (-1,1):
                    for inset,paint in ((0,STEEL),(26,accent),(68,body)):
                        d.path(paint,*((512+sign*(x-inset*.8),y+inset*2) for x,y in
                                       ((415,178),(395,608),(116,843),(255,604))))
                d.path(accent,(407,460),(512,535),(617,460),(512,775))
            elif motif=='comet':
                for k, width in enumerate((253,87,23)):
                    x=90+112*k
                    d.path(accent if k!=1 else mark,(x,94),(x+width,94),(895,790),(770+k*36,790))
                d.disc(mark,762,356,152)
                d.disc(body,712,385,141)
            elif motif=='fang':
                for k in range(4):
                    x=105+k*205
                    d.path(mark if k==1 else accent,(x,180),(x+195,105),(x+69,398),(x-28,860-91*k))
            elif motif=='orbit':
                for r,paint in ((346,accent),(280,body),(243,mark),(226,body),(180,accent)):
                    d.disc(paint,520,478,r,80)
                d.path(body,(95,600),(924,270),(924,380),(95,710))
                d.path(mark,(95,665),(924,305),(924,345),(95,705))
            elif motif=='cell':
                for col in range(3):
                    for row in range(2):
                        x=248+264*col
                        y=283+273*row+(col%2)*128
                        d.disc(accent,x,y,145,6)
                        d.disc(CARBON,x,y,113,6)
                        d.disc(body,x,y,74,6)
            elif motif=='bolt':
                d.path(accent,(468,124),(899,124),(564,398),(833,398),(160,821),
                       (394,508),(139,508))
                d.path(mark,(388,161),(108,457),(260,169))
            elif motif=='grid':
                for u in range(6):
                    for v in range(4):
                        x=126+u*122+v*16
                        y=170+v*121
                        d.path(accent if (u+v)%2 else CARBON,(x,y),(x+122,y),(x+138,y+121),(x+16,y+121))
                d.cut(mark,178,702,873,724)
            elif motif=='delta':
                for k in range(3):
                    y=166+k*205
                    d.path(mark if k==2 else accent,(102,y),(512,y+161),(922,y),(922,y+107),
                           (512,y+283),(102,y+107))
            else:
                raise ValueError(f'Unsupported motif {motif}')
            if i==0:
                height=504
                for j, digit in enumerate(f'{number:02}'):
                    d.numeral(digit,126+338*j,924,height,mark)
                d.cut(accent,75,823,309,840)
            else:
                # Read along the vehicle. Leave the scuff strip and the small bay ID exposed.
                d.cut(body,157,166,812,1502,45)
                d.cut(accent,182,168,248,1446)
                d.cut(mark,264,165,276,1446)
                scale=min(46,1254/(5*len(title)))
                d.label(mark,title,526-3.5*scale,1465,scale,True)
                for k in range(7):
                    y=932+73*k
                    d.path(accent,(760,y),(824,y-41),(824,y+9),(760,y+50))
            d.label(INK,f'{number:02}-'+('L' if not i else 'R'),230,1736,10)
            d.label(INK,'CAUTION',619,1760,6)
            d.cut(AMBER,616,1733,827,1744)
            for x in range(233,812,13):
                if rng.random()<.54:
                    d.cut(STEEL,x,1840,x+rng.choice((4,9,13)),1866)
            for x in (103,921):
                for y in (254,1172,1802):
                    for radius,p in ((26,RUBBER),(21,NICKEL),(17,STEEL),(9,RUBBER)):
                        d.disc(p,x,y,radius,6 if radius==9 else 24)


def race_finish(glb, output, number, name, design, small=False):
    key=glb.key
    drawing=Path(glb.tmp)/(key+'.art')
    raw=drawing.with_suffix('.maps')
    paint_sheet(drawing,number,name.upper(),design)
    reduction=4 if small else 2
    subprocess.run([glb.converter.with_name('finish'),drawing,raw,str(reduction),str(number)],check=True)
    master=output/'Finishes'/key
    master.mkdir(exist_ok=True,parents=True)
    ids=[]
    with raw.open('rb') as stream:
        for scale in (1,reduction):
            w,h=4096//scale,1024//scale
            for channel in ('BaseColor','Normal','ORM'):
                data=stream.read(w*h*4)
                if len(data)!=w*h*4:
                    raise ValueError(f'{key}: truncated finish')
                image=png(w,h,data)
                if scale==1:
                    (master/(channel+'.png')).write_bytes(image)
                else:
                    ids.append(glb.add('images',dict(name=key+' '+channel,bufferView=glb.view(image),mimeType='image/png')))
    glb.images['Race']=(ids[0],False,ids[1:])
    return glb.material('Ceramic enamel and metal inlay',(1,1,1,1),1,1,.29,image='Race')
