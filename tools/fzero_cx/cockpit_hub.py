"""Moulded AX steering hub, illuminated switches and instrument cluster.

The wheel's drafting plane uses the driver's view in the local AX cockpit studies.
All depths are measured from the silver spoke faces, positive towards the seat.
"""
import math


CX, CY = 750, 827


def _solid(m, contour, sections, centre, face):
    """Close the rear of the castings as well as the visible shoulders."""
    m.loft(contour, sections, face, centre)
    sx, sy, height, finish = sections[0]
    cx, cy = centre
    back = [m.vertex(cx+(x-cx)*sx, cy+(y-cy)*sy, height) for x, y in contour]
    center = m.vertex(cx, cy, height)
    for i, vertex in enumerate(back):
        m.tri(finish, center, back[i-1], vertex)


def _cover(m, mat):
    # Structural casting around the spoke ends, behind the sculpted centre cap.
    def casting(left, sections):
        contour = left + [(1500-x, y) for x, y in reversed(left)]
        _solid(m, contour, sections, (CX,CY), mat.SHELL)

    casting([(714,653), (658,663), (651,670), (621,820),
             (628,912), (652,992), (660,997), (709,1003)],
            [(.90,.96,-28,mat.RUBBER), (1,1,-17,mat.RUBBER),
             (.99,.994,-3,mat.SHELL), (.94,.96,4,mat.SHELL)])
    casting([(710,635), (701,637), (695,641), (690,650), (679,691),
             (675,700), (669,705), (625,732), (615,747),
             (600,897), (601,905), (606,912), (616,917),
             (661,940), (670,948), (674,956), (689,1010),
             (696,1016), (705,1018)],
            [(.94,.97,-22,mat.RECESS), (1,1,-10,mat.RUBBER),
             (.998,.997,-2,mat.SHELL), (.965,.977,8,mat.SHELL),
             (.885,.927,13,mat.SHELL), (.82,.881,14,mat.SHELL)])


def _turn(m, x, y, profile, segments, dome=None):
    """Turn a radial profile, retaining hard seams between different materials."""
    circle = [(math.cos(i*math.tau/segments), math.sin(i*math.tau/segments))
              for i in range(segments)]
    previous = None
    for radius, height, finish in profile:
        # Switch UVs describe the optical distance from the centre of the lens.
        # Both lenses use the same normalized radial coordinate for their glow.
        u = 350+640*radius/dome if dome else None
        if radius == 0:
            centre = m.vertex(x,y,height,u,v=CY)
            for i, vertex in enumerate(previous):
                m.tri(finish,centre,previous[i-1],vertex)
            break
        ring = [m.vertex(x+radius*dx,y+radius*dy,height,u,v=CY) for dx,dy in circle]
        if previous:
            m.band(finish,previous,ring,True)
        previous = ring


def _switch(m, mat, x, y, radius, base, segments):
    # The retaining lip sits proud of the face. The coloured lens has a steep
    # rolled edge and a continuous shallow crown to carry moving highlights.
    scale = radius/60
    lip = [(1.224,-2,mat.RECESS), (1.186,.9,mat.TITANIUM),
           (1.05,2.1,mat.SHELL), (1,.2,mat.TITANIUM)]
    _turn(m,x,y,[(r*radius,base+h*scale,f) for r,h,f in lip],segments)
    lens = [(1,.2), (.967,6.6), (.80,12.4), (.44,18.1), (0,20)]
    if radius > 20:
        lens.insert(3, (.64,15.4))
    _turn(m,x,y,[(r*radius,base+h*scale,mat.DOME) for r,h in lens],segments,radius)


def _print(m, finish, x, y, height, scale=1, angle=0):
    # Small italic BOOST legends on the flat inserts. All strokes are cut
    # directly into polygons so the letters survive a close inspection.
    c, s = math.cos(angle)*scale, math.sin(angle)*scale

    def stroke(points):
        vertices = []
        for a,b in points:
            u, v = a-26-.29*(b-4), b-4
            vertices.append(m.vertex(x+c*u-s*v,y+s*u+c*v,height))
        for i in range(2,len(vertices)):
            m.tri(finish,vertices[0],vertices[i-1],vertices[i])

    def bar(x0,y0,x1,y1):
        stroke([(x0,y0), (x1,y0), (x1,y1), (x0,y1)])

    for a in (0,10.6,21.2):
        bar(a+1.4,0,a+8.1,1.35)
        bar(a+1.4,6.65,a+8.1,8)
        stroke([(a,1.1),(a+1.4,0),(a+1.4,8),(a,6.9)])
        stroke([(a+8.1,0),(a+9.5,1.1),(a+9.5,6.9),(a+8.1,8)])
    bar(1.4,3.35,8.1,4.65)
    bar(33.2,0,41,1.35)
    stroke([(31.8,1.1),(33.2,0),(33.2,4.65),(31.8,3.55)])
    bar(33.2,3.35,39.6,4.65)
    stroke([(39.6,3.35),(41,4.45),(41,6.9),(39.6,8)])
    bar(31.8,6.65,39.6,8)
    bar(42.2,0,52,1.35)
    bar(46.35,1.35,47.85,8)


def _legends(m, mat):
    for side in (-1,1):
        plaque = [(CX+x,CY+side*d) for x,d in
                  [(-26,79),(26,79),(51,102),(40,107),(30,120),
                   (25,122),(-25,122),(-30,120),(-40,107),(-51,102)]]
        m.loft(plaque, [(1.18,1.34,13,mat.RECESS),(1.12,1.22,20.2,mat.SHELL),
                        (1.04,1.07,21.25,mat.TITANIUM),(1,1,21.5,mat.RECESS)],mat.RECESS,(CX,CY+side*102))
        _print(m,mat.WHITE,CX,CY+side*108,21.9)
        for x,d in ((-4.55,98), (4.55,98), (0,90.7)):
            m.tri(mat.WHITE,*[m.vertex(CX+x+dx,CY+side*(d-dy),21.9)
                              for dx,dy in ((-4,0),(4,0),(0,6.45))])


def _plate(m, mat):
    """Partition the annular plate into sectors with actual recessed lamp wells."""
    pitch = math.radians(10.4)
    inner, outer = 72.5,114.5
    # Each sector includes half of the metal web on both sides of the slot.
    for hand, finish in ((-1,mat.ENERGY),(1,mat.SPEED)):
        def radial(a,r):
            return CX+hand*r*math.cos(a),CY+r*math.sin(a)

        for index in range(7):
            angle = pitch*(3-index)

            def capsule(radius, height):
                ring = []
                for end, offset in ((107,0),(81,math.pi)):
                    for j in range(-2,3):
                        t = j*math.pi/4+offset
                        a,b = end+math.cos(t)*radius,math.sin(t)*radius
                        x = CX+hand*(a*math.cos(angle)-b*math.sin(angle))
                        y = CY+a*math.sin(angle)+b*math.cos(angle)
                        ring.append(m.vertex(x,y,height,u=350+80*(index+1),v=CY))
                return ring

            # Fan the four outer corners around the rounded ends. The flat
            # metal web needs only a single quad along each side of the lamp.
            rim = capsule(5.85,20)
            for r, sign, i in ((outer,1,0), (inner,-1,5)):
                a = m.vertex(*radial(angle-sign*pitch/2,r),20)
                b = m.vertex(*radial(angle+sign*pitch/2,r),20)
                for j in range(4):
                    m.tri(mat.ALLOY, a if j<2 else b, rim[i+j], rim[i+j+1])
                m.tri(mat.ALLOY, a, b, rim[i+2])
            for sign, i, j in ((-1,0,9), (1,4,5)):
                side = [m.vertex(*radial(angle+sign*pitch/2,r),20) for r in (outer,inner)]
                m.band(mat.ALLOY, side, (rim[i],rim[j]))
            edge = capsule(4.05,19.4)
            m.band(mat.RECESS,rim,edge,True)
            center = m.vertex(*radial(angle,94),19.85,u=350+80*(index+1),v=CY)
            for i,v in enumerate(edge):
                m.tri(finish,center,edge[i-1],v)

        # Complete half of each upper and lower arc between the lamp banks.
        # Their inner contours tuck under the two black legend inserts.
        for side in (-1,1):
            arc = [side*(3.5*pitch+(math.pi/2-3.5*pitch)*i/7) for i in range(8)]
            m.band(mat.ALLOY,[m.vertex(*radial(a,inner),20) for a in arc],
                             [m.vertex(*radial(a,outer),20) for a in arc])

    _turn(m,CX,CY,[(120,11,mat.RECESS),(120,16,mat.RECESS),
                   (116,19.5,mat.SHELL),(114,20.1,mat.ALLOY)],36)
    for x,y in [(689,755),(811,755),(684,895),(816,895)]:
        _turn(m,x,y,[(13.5,19.3,mat.RECESS),(12,21,mat.RECESS),
                     (7.5,22,mat.ALLOY),(6.6,21.45,mat.RECESS),
                     (0,22.0,mat.TITANIUM)],12)


def hub(m, materials):
    """Build the complete cluster on the wheel's moving steering node."""
    m.mirror = False
    mat = materials
    _cover(m,mat)
    _plate(m,mat)
    _legends(m,mat)
    _switch(m,mat,CX,CY,60,20,36)

    # Independent thumb switch on the cantilevered right ear.
    _solid(m, [(863,752),(921,762),(931,766),(938,773),(943,783),(944,795),
               (935,833),(931,838),(865,862)],
           [(1,1,-9,mat.RUBBER),(1,1,-2,mat.TITANIUM),
            (.965,.973,2,mat.TITANIUM),(.915,.93,4,mat.ALLOY)],
           (903,797), mat.ALLOY)
    _switch(m,mat,917,793,18.5,4,16)
    _print(m,mat.RECESS,915,827,4.45,.70,-.31)
