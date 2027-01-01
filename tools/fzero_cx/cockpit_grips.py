"""Blue Falcon AX hand grips, milled spokes and paddles in the yoke's local frame."""
import math


def _grip(m, mat):
    # Each station spans the outside and inside silhouette of the rubber
    # moulding, followed by the seam position and the radius in depth (mm).
    # The first and last sections turn inwards to wrap around the spoke ends.
    top = [
        (599,646,583,702,.31,12), (596,638,580,708,.31,16),
        (590,633,575,711,.31,18), (560,626,563,710,.31,20),
        (520,630,555,713,.31,20), (504,637,552,716,.29,20),
        (490,647,550,718,.21,20), (477,662,548,721,.13,20),
        (477,679,546,724,.33,20), (475,688,545,726,.36,20),
    ]
    # Each finger groove shares its two edges with the neighbouring pads.
    # The outer mould seam continues around both bent ends of the grip.
    grooves = []
    for outside, y, inside, rake, slope in [
            (472,696,541,37,-.40), (462,727,532,33,-.34),
            (452,765,522,24,-.24), (444,803,516,18,-.15),
            (439,841,513,12,-.07), (436,877,513,9,-.02),
            (436,916,516,6,.03)]:
        for dy in (-2.5, 2.5):
            dx = slope*dy
            grooves.append((outside+dx, y+dy, inside+dx, y+rake+dy, .343, 20))
    heel = [
        (437,939,520,934,.34,20), (438,955,524,937,.30,20),
        (440,979,531,938,.10,20), (450,995,536,936,.22,20),
        (463,1005,539,936,.31,20), (479,1012,542,936,.31,20),
        (497,1015,547,935,.31,20), (517,1014,550,935,.31,20),
        (552,1007,556,937,.31,18), (558,1003,559,940,.31,16),
        (561,997,562,946,.31,12)]
    rows = top + grooves + heel
    seam_start, seam_end = len(top)-3, len(top)+len(grooves)+2
    prev = None
    for j, (ax, ay, bx, by, split, radius) in enumerate(rows):
        groove = j-len(top)
        on_groove = 0 <= groove < len(grooves)
        depth = 1.05 if on_groove else 0
        # U identifies the two lips of each cut. The shader rolls the normal
        # into the recess using the grip's own tangent frame, even when turned.
        lip = (1 if groove % 2 == 0 else -1) if on_groove else 0
        channel = .65 if seam_start <= j <= seam_end else 0
        front = [(0,0), (.12*split,0), (.59*split,0),
                 (split-.015,channel), (split+.015,channel),
                 (.47,depth), (.69,depth), (.88,depth), (.974,depth), (1,0)]
        ring = []
        for t, cut in front:
            crown = 2*math.sqrt(t*(1-t))
            pos, _ = m.vertex(ax+(bx-ax)*t, ay+(by-ay)*t, radius*crown-6-cut)
            ring.append((pos,(lip if t >= .47 else 0, 0)))
        # Close the back with three facets. Keep the samples on the palm side.
        for t in (.75, .25):
            pos, _ = m.vertex(ax+(bx-ax)*t, ay+(by-ay)*t, -6-radius*math.sqrt(.75))
            ring.append((pos,(0,0)))
        if prev is not None:
            # Only the inner half has a finger cut. Terminate it with a
            # triangle at either end instead of doubling the entire ring.
            if lip == -1:
                ring[:5] = prev[:5]
                ring[10:] = prev[10:]
                m.tri(mat.GRIP, ring[4], prev[5], ring[5])
                m.band(mat.RECESS, prev[5:10], ring[5:10])
                m.tri(mat.GRIP, ring[10], prev[9], ring[9])
            else:
                seam = mat.RECESS if seam_start < j <= seam_end else mat.GRIP
                m.band(mat.GRIP, prev[:4], ring[:4])
                m.band(seam, prev[3:5], ring[3:5])
                m.band(mat.GRIP, prev[4:]+prev[:1], ring[4:]+ring[:1])
        if j in (0,len(rows)-1):
            center = m.vertex((ax+bx)/2, (ay+by)/2, -6)
            for i in range(len(ring)):
                m.tri(mat.RUBBER, center, ring[i-1], ring[i])
        prev = ring


def _spoke(m, mat, upper):
    # Both arms have a stepped face with a milled shoulder. The lower
    # spoke's raised centre faces down toward the heel of the grip.
    origin = (574,643) if upper else (541,999)
    span = (120,45) if upper else (150,-17)
    cross = (-12,50) if upper else (-6,-46)

    def arm(u, v, h):
        return m.vertex(origin[0]+u*span[0]+v*cross[0],
                        origin[1]+u*span[1]+v*cross[1], h)

    # Chamfer all four long edges and cap both ends inside their sockets.
    profile = [(.0,-16), (.0,-4), (.04,-1.7), (.10,0),
               (.88,0), (.96,-1.1), (1,-3.3), (1,-16)]
    start, end = [[arm(u,v,h) for v,h in profile] for u in (0,1)]
    for i in range(len(profile)):
        m.band(mat.ALLOY if 2 <= i <= 6 else mat.TITANIUM,
               (start[i-1],start[i]), (end[i-1],end[i]))
    for ring in (start, end):
        for i in range(2,len(ring)):
            m.tri(mat.TITANIUM, ring[0], ring[i-1], ring[i])

    u = .29 if upper else .24
    shoulder = [(u,.10),(u,.58),(u+.014,.64),(u+.043,.678),(.87,.678),(.87,.10)]
    inset = [(u+.037,.10),(u+.037,.50),(u+.05,.545),(u+.07,.56),(.83,.56),(.83,.10)]
    outer = [arm(x,y,-.20) for x,y in shoulder]
    inner = [arm(x,y,1.54) for x,y in inset]
    m.band(mat.TITANIUM if upper else mat.ALLOY, outer, inner, True)
    # The spoke face closes the underside of the raised shoulder.
    center = arm(.59,.34,1.54)
    for i in range(len(inner)):
        m.tri(mat.ALLOY, center, inner[i-1], inner[i])


def paddle(m, materials):
    """Build one strafe paddle. The caller sets m.mirror for the right side."""
    mat = materials
    # The return of the paddle curls around the back of the hub. Its hinge
    # is behind both the steering boss and the small right-hand boost switch.
    outline = [(551,826),(564,765),(567,757),(573,750),
               (581,745),(595,742),(612,741),(620,744),(629,756),
               (626,861),(616,868),(560,873),
               (553,869),(549,863),(547,855)]
    center = (590,806)
    prev = None
    for scale, h in [(.87,-38),(1,-32),(.995,-28),(.955,-25),(.86,-23.5)]:
        ring = [m.vertex(center[0]+(x-center[0])*scale,
                         center[1]+(y-center[1])*scale, h+.033*(590-x)) for x,y in outline]
        if prev:
            m.band(mat.GOLD, prev, ring, True)
        if not prev or scale == .86:
            face = m.vertex(*center, h+(1 if prev else 0))
            for i in range(len(ring)):
                m.tri(mat.GOLD, face, ring[i-1], ring[i])
        prev = ring
    tab = [(577,776),(650,768),(650,841),(575,842)]
    prev = None
    for scale,h in [(.88,-29),(.95,-41)]:
        ring = [m.vertex(613+(x-613)*scale, 807+(y-807)*scale, h) for x,y in tab]
        if prev:
            m.band(mat.SHELL, prev, ring, True)
        m.tri(mat.SHELL, ring[0], ring[1], ring[2])
        m.tri(mat.SHELL, ring[0], ring[2], ring[3])
        prev = ring
    # Keep the hinge tucked behind the rubber boss at x=634 / 866.
    prev = None
    for y in (760,852):
        ring = [m.vertex(634+12*math.cos(i*math.pi/4), y, -32+6*math.sin(i*math.pi/4))
                for i in range(8)]
        if prev:
            m.band(mat.TITANIUM, prev, ring, True)
        face = m.vertex(634,y,-32)
        for i in range(len(ring)):
            m.tri(mat.TITANIUM, face, ring[i-1], ring[i])
        prev = ring


def handles(m, materials):
    """Build the left and right assemblies in the shared steering frame."""
    for m.mirror in (False, True):
        _grip(m, materials)
        _spoke(m, materials, upper=True)
        _spoke(m, materials, upper=False)
    m.mirror = False
