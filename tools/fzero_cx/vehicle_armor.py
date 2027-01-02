"""Fairings fitted in the GX body frame. Dimensions are centimetres, +Z aft."""
import math
from collections import defaultdict

from vehicle_glb import cross, sub, unit

WHITE = (1, 1, 1, 1)


def enamel(glb, name, rgb, metal=.43, rough=.32, coat=.3):
    return glb.material(name, tuple((c/255)**2.2 for c in bytes.fromhex(rgb))+(1,), metal, rough, coat)


class Mount:
    """A local frame on a sloping armor panel, independent of the original UV seams."""

    def __init__(self, faces, materials, location, sign=1):
        self.faces, self.materials = faces, materials
        self.x, self.z, self.y, self.width, self.length, self.du, self.dv = location
        self.sign = sign

    def point(self, x, z, h):
        return ((self.x+self.sign*x)*self.sign*.01, (self.y+h+self.du*x*self.sign+self.dv*z)*.01,
                (self.z+z)*.01)

    def face(self, material, local, tex=None):
        pts=[self.point(*p) for p in local]
        normal=unit(cross(sub(pts[2],pts[0]),sub(pts[1],pts[0])))
        vs=[(p,normal,WHITE,(0,0) if tex is None else tex[i]) for i,p in enumerate(pts)]
        group=self.faces[self.materials[material]]
        for j in range(2,len(pts)):
            group.append((vs[0],vs[j-1],vs[j]))

    def join(self, material, a, b):
        for j in range(len(a)):
            self.face(material,[a[j-1],a[j],b[j],b[j-1]])

    def lid(self, x, z, w, l, base, height, bevel, cap, edge='gun', cut=.16, layer=None):
        chamfer=min(l,w)*cut
        def rim(shrink,y):
            a,b,c=w*.5-shrink,l*.5-shrink,max(chamfer-shrink*.58,.05)
            return [(x+u,z+v,y) for u,v in ((c-a,-b),(a-c,-b),(a,c-b),(a,b-c),
                                              (a-c,b),(c-a,b),(-a,b-c),(-a,c-b))]
        foot=rim(0,base)
        belt=rim(0,height-bevel*.7)
        top=rim(bevel,height)
        self.join('seal',foot,belt)
        self.join(edge,belt,top)
        uv=None
        if layer is not None:
            uv=[((layer+.5+.99*(v-z)/(l-2*bevel))*.5,.5+.99*(u-x)/(w-2*bevel)) for u,v,_ in top]
        self.face(cap,top,uv)

    def stud(self,x,z,y,r):
        def loop(radius,level):
            return [(x+radius*math.cos(i*math.pi/3),z+radius*math.sin(i*math.pi/3),level) for i in range(6)]
        self.join('lip',loop(r,y),loop(.82*r,y+.26))
        self.join('gun',loop(.82*r,y+.26),loop(.43*r,y+.26))
        self.face('seal',loop(.43*r,y+.26))

    def cassette(self, x,z,w,l,top,n,split=False):
        self.lid(x,z,w,l,-1,top,.06*w,'seal','gun')
        step=l*.81/n
        for i in range(n):
            v=z-l*.396+step*i
            for a,b in ((-.4,-.035),(.035,.4)) if split else ((-.4,.4),):
                def corners(frac,h):
                    return [(x+t*w,v+frac*step,top+h*step) for t in (a,b)]
                for t,h,t1,h1,mat in ((.04,.02,.68,.26,'gun'),(.68,.26,.78,.26,'lip'),
                                      (.78,.26,.8,.02,'seal')):
                    self.face(mat,corners(t,h)+corners(t1,h1)[::-1])


def seated(deck, location):
    """Fit the foot to the *refined* plane. Ignore overhanging tails and fins."""
    x,z,y,w,l,du,dv=location
    gap=0.
    for triangles in deck.values():
        for tri in triangles:
            for pos,_,_,_ in tri:
                u,v=abs(pos[0])*100-x,pos[2]*100-z
                if abs(u)<=w*.5+1 and abs(v)<=l*.5+1:
                    delta=pos[1]*100-y-du*u-dv*v
                    if gap<delta<5:
                        gap=delta
    return x,z,y+gap+.27,w,l,du,dv


def fairings(glb, mats, deck, design):
    """Machined perimeter, bolted lid, lacquered inlay and separate ram-air inlet."""
    faces=defaultdict(list)
    style=design['shell']
    m=dict(mats)
    m['accent']=enamel(glb,'Hard anodised rails',design['art'][2],.56,.31)
    m['lacquer']=enamel(glb,'Lacquered shoulder',design['art'][1],.32,.34)
    mount=seated(deck,design['panel'])
    throat=seated(deck,design['duct'])
    for s in (-1,1):
        p=Mount(faces,m,mount,s)
        w,l=p.width,p.length
        h=min(1.7,w*.063)
        cut={'arc':.32,'dart':.23,'edge':.12,'rib':.08}[style]
        p.lid(0,0,w,l,-8,h,h*.73,'gun','gun',cut)
        if style=='rib':
            # Industrial chassis with exposed rub strips.
            for side in (-1,1):
                p.lid(side*w*.432,0,w*.078,l*.77,h,h*1.83,w*.023,'accent','gun')
                for t in (-.34,.34):
                    p.stud(side*w*.432,t*l,h*1.83,min(.7,.028*w))
            p.lid(0,0,w*.74,l*.92,h,h*1.51,h*.38,'art','lip',cut,0 if s==1 else 1)
        elif style=='dart':
            p.lid(-s*w*.058,l*.046,w*.75,l*.81,h,h*1.72,h*.42,'art','gun',cut,0 if s==1 else 1)
            for i in range(3):
                p.lid(s*w*.403,l*(.14*i-.13),w*.085,l*.114,h,h*1.63,h*.18,'accent','gun')
            p.lid(0,-l*.411,w*.56,l*.05,h,h*1.41,h*.21,'accent','gun')
        elif style=='arc':
            p.lid(0,0,w*.94,l*.97,h,h*1.44,h*.36,'accent','gun',.36)
            p.lid(0,0,w*.81,l*.88,h*1.43,h*1.83,h*.31,'art','lacquer',.32,0 if s==1 else 1)
        else:
            p.lid(0,-.045*l,w*.93,l*.855,h,h*1.46,h*.36,'art','gun',cut,0 if s==1 else 1)
            p.lid(0,.438*l,w*.58,l*.043,h,h*1.43,h*.19,'accent','gun')
            for side in (-1,1):
                p.stud(side*w*.36,.429*l,h,min(.81,.032*w))
        intake=Mount(faces,m,throat,s)
        a,b=intake.width,intake.length
        count=min(10,max(4,round(b/8)))
        intake.lid(0,0,a,b,-8,.9,.51,'lacquer','gun',cut)
        intake.cassette(0,0,.85*a,b*.85,1.26,count,style in ('rib','arc'))
        for t in (-1,1):
            intake.lid(0,t*b*.44,a*.52,.028*b,.88,1.2,.17,'accent','gun')
    glb.mesh('Fairings and induction ducts',faces)


def garage_locks(glb, materials, deck, location):
    """Flush mechanical fasteners on the modular body, clear of the cooling pack."""
    mount = seated(deck, location)
    faces = defaultdict(list)
    for sign in (-1, 1):
        p = Mount(faces, materials, mount, sign)
        w, length = min(13, p.width*.76), min(36, p.length*.8)
        p.lid(0, 0, w, length, -6, .68, .47, 'seal', 'gun', .28)
        p.lid(0, 0, w*.72, length*.88, .61, 1.08, .31, 'gun', 'lip', .27)
        for end in (-1, 1):
            p.stud(0, end*length*.29, 1.09, w*.13)
        p.lid(0, 0, w*.28, length*.23, 1, 1.28, .15, 'heat', 'gun')
    glb.mesh('Garage / captive latches', faces)
