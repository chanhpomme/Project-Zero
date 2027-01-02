"""Left/right surface-mounted cooling cassettes and segmented running lights."""
from collections import defaultdict
import math

from vehicle_glb import cross, sub, unit

# Corners, blade sweep, centre divider. Fits share construction with the cockpit frames.
STYLES = {'tank': (.06, 0, True), 'oval': (.24, 0, False), 'fork': (.12, .15, True),
          'wing': (.09, -.23, False), 'wedge': (.16, .18, False), 'blade': (.2, -.12, False)}


def fittings(glb, materials, recipe, style, accent, vanes):
    chamfer, sweep, split = STYLES[style]
    mats = dict(materials)
    mats['edge'] = glb.material('Anodised trim', tuple((c/255)**2.2 for c in accent)+(1,), .56, .32, .25)
    mats['bow'] = glb.material('Daylight / ceramic', (.55,.7,.95,1), .16, .2, emission=(.46,.69,.97))
    mats['stern'] = glb.material('Tail / ruby', (.51,.008,.01,1), .18, .19, emission=(1,.015,.008))

    for face in ('vent', 'bow', 'stern'):
        if face not in recipe:
            continue
        x, y, depth, width, length, du, dv = recipe[face]
        deck = face == 'vent'
        outward = -1 if face == 'bow' else 1
        groups = defaultdict(list)

        for sign in (-1, 1):
            # Measured in cm along the projected deck or transom. Rise is in mm.
            def point(u, v, rise):
                a, b = u*width, v*length
                d = (depth + a*du + b*dv)*.01 + rise*.001
                lateral = sign*(x+a)*.01
                return (lateral,d,(y+b)*.01) if deck else (lateral,(y+b)*.01,outward*d)

            def polygon(mat, pts):
                # Perimeter is CCW in (u,v). Mirror the normal on the other half.
                n = unit(cross(sub(pts[1],pts[0]), sub(pts[2],pts[0])))
                if sign * (-1 if deck else outward) < 0:
                    n = tuple(-c for c in n)
                vertices = [(p,n,(1,1,1,1),(0,0)) for p in pts]
                for i in range(2,len(vertices)):
                    groups[mats[mat]].append((vertices[0],vertices[i-1],vertices[i]))

            def rim(w, h, z, u=0, v=0):
                a = min(w,h*length/width)*chamfer*2
                b = a*width/length
                return [point(u+s,v+t,z) for s,t in ((a-w,-h),(w-a,-h),(w,b-h),(w,h-b),
                                                       (w-a,h),(a-w,h),(-w,h-b),(-w,b-h))]

            def bridge(lo, hi, material):
                for i in range(len(lo)):
                    polygon(material,[lo[i-1],lo[i],hi[i],hi[i-1]])

            bed = rim(.5,.5,10)
            cap = rim(.47,.46,16)
            slot = rim(.41,.405,16)
            floor = rim(.39,.38,12)
            bridge(rim(.5,.5,-21),bed,'seal')
            bridge(bed,cap,'gun')
            bridge(cap,slot,'edge' if deck else 'lip')
            bridge(slot,floor,'seal')
            polygon('seal',floor)
            if deck:
                count = max(4, min(vanes,round(length/4.5)))
                for i in range(count):
                    pitch = .68/count
                    v = -.34+i*pitch
                    extent = .33 if i in (0,count-1) else .375
                    for a,b in ((-extent,-.027),(.027,extent)) if split else ((-extent,extent),):
                        def blade(t, h):
                            return [point(s,v+pitch*(t+s*sweep),h) for s in (a,b)]
                        for (t,h),(end,z),mat in (((.1,12),(.72,26),'gun'),((.72,26),(.81,25),'lip'),
                                                  ((.81,25),(.86,12),'seal')):
                            polygon(mat,blade(t,h)+blade(end,z)[::-1])
                for s in (-.44,.44):
                    for t in (-.32,.32):
                        polygon('lip',[point(s+.38*math.cos(j*math.pi/3)/width,
                                             t+.38*math.sin(j*math.pi/3)/length,16.5) for j in range(6)])
            else:
                count = max(2,round(width/5))
                for i in range(count):
                    u = .72*((i+.5)/count-.5)
                    lens = rim(.298/count,.265,21,u)
                    bridge(rim(.336/count,.32,13,u),lens,'gun')
                    polygon('lamp' if i == count-1 and face == 'bow' else face,lens)
        glb.mesh({'vent':'Intercooler vanes','bow':'Running lights','stern':'Tail lights'}[face],groups)
