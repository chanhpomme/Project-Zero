"""Fixed AX instruments, cowl and carbon-fibre fascia in the pilot's frame."""


def _socket(m, mat, outside, opening, centre, trim):
    """Follow both contours so the countersunk fasteners have room at the corners."""
    previous = None
    for t, height, finish in (
        (0, -3, mat.RUBBER), (.035, 5, mat.RUBBER), (.095, 8, mat.SHELL),
        (.14, 9.5, mat.TITANIUM), (.20, 10, trim), (.65, 10.3, trim),
        (.73, 10.8, mat.TITANIUM), (.79, 10.8, mat.ALLOY),
        (.90, 9, mat.SHELL), (.94, 8.3, mat.RECESS), (1, 8, mat.RUBBER),
    ):
        ring = [m.vertex(x + t*(u-x), y + t*(v-y), height)
                for (x, y), (u, v) in zip(outside, opening)]
        if previous:
            m.band(finish, previous, ring, True)
        previous = ring
    centre = m.vertex(*centre, 8)
    for i, vertex in enumerate(previous):
        m.tri(mat.GLASS, centre, previous[i-1], vertex)


def _cowl(m, mat):
    # Each cross section runs from the windscreen seal over the lip and down
    # into the footwell. The outboard end continues beyond an ultrawide view.
    # x, top silhouette, drop of the chamfer at the outer shoulder
    sections = [
        (-1550, 966, 22), (-240, 864, 29),
        (-125, 816, 28), (-48, 775, 26), (0, 751, 25), (33, 737, 17),
        (57, 732, 6), (72, 729, 0), (150, 718, 0), (231, 706, 0),
        (290, 698, 0), (365, 689, 0), (426, 682, 0), (458, 678, 0),
        (470, 659, 0), (482, 636, 0), (503, 620, 0), (521, 612, 0),
        (543, 607, 0), (570, 604, 0), (598, 601, 0), (608, 598, 0),
        (640, 579, 0), (647, 576, 0), (655, 575, 0), (750, 575, 0),
    ]
    # Build the two steel mouldings into the shoulder. The inner cowl has a
    # continuous dark rolled edge behind the speedometer instead of the vents.
    profile = [
        (0, -13, mat.RUBBER), (2, -8, mat.SHELL), (4, -4, mat.TITANIUM),
        (6, -2, mat.ALLOY), (8, -1.5, mat.TITANIUM), (10, -1, mat.RUBBER),
        (11, 0, mat.ALLOY), (13, .2, mat.ALLOY), (15, 0, mat.TITANIUM),
        (19, -.3, mat.SHELL), (30, .2, mat.SHELL), (43, 0, mat.SHELL),
        (46, .3, mat.TITANIUM), (48, .7, mat.ALLOY), (50, 0, mat.TITANIUM),
        (53, -.6, mat.SHELL), (55, 0, mat.TITANIUM), (57, .6, mat.ALLOY),
        (59, 0, mat.TITANIUM), (64, -.6, mat.CARBON), (95, -1, mat.CARBON),
        (170, -2, mat.CARBON), (245, -1, mat.CARBON),
        (417, 1, mat.CARBON), (655, -10, mat.CARBON),
    ]
    previous = None
    for x, top, drop in sections:
        # Recess the centre pan below the steering column and the side panels.
        inset = min(1, max(0, (x-426)/70))
        ring = []
        for dy, z, _ in profile:
            shoulder = min(1, max(0, (dy-6)/5))
            depth = z - inset * min(26, max(0, (dy-10)*.22))
            ring.append(m.vertex(x, top+dy+shoulder*drop, depth))
        if previous:
            for i, (_, _, finish) in enumerate(profile[1:]):
                if x > 458:
                    finish = mat.TITANIUM if i <= 2 else mat.SHELL if i <= 8 else mat.RECESS
                m.band(finish, previous[i:i+2], ring[i:i+2])
        previous = ring


def _energy_meter(m, mat):
    """Recess a continuous lens into the left rail beside the console lamps."""
    # Follow the slope of the moulding and rake the ends like the adjacent vents.
    # U runs along the lens, so a moving fill edge stays parallel to both ends.
    def vertex(x, y, height):
        x_skew = x - .62*y
        return m.vertex(152+x_skew, 747+y-.14*x_skew, height, u=2048*(.5+x/136))

    def rim(w, h, z):
        return [vertex(x, y, z) for x, y in ((-w,-h), (w,-h), (w,h), (-w,h))]

    # The outer lip catches the course light. A dark inner gasket separates the
    # illuminated strip from its surround, even under the blue boost flash.
    outer = rim(72, 12.5, 1)
    for w, h, z, finish in [(71.5,12,3,mat.SHELL), (70.5,11,3.8,mat.TITANIUM),
                            (69.5,10,3.8,mat.ALLOY), (68,8.5,2.7,mat.RECESS)]:
        inner = rim(w, h, z)
        m.band(finish, outer, inner, True)
        outer = inner
    # A slight crown across the lens. Reuse the edge vertices of the gasket.
    middle = [vertex(x, 0, 3.2) for x in (-68, 68)]
    m.band(mat.ENERGY, inner[:2], middle)
    m.band(mat.ENERGY, middle, inner[3:1:-1])


def _outlets(m, mat):
    # Set each light into its own chamfered well in the long upper slot.
    m.loft([(236,742), (250,722), (341,710), (344,712), (330,733), (238,745)],
           [(1, 1, -1, mat.SHELL), (.99, .98, 1, mat.TITANIUM),
            (.96, .90, 1.7, mat.SHELL), (.94, .84, 1, mat.RECESS)], mat.RECESS)
    # The driver's side has five small lamps, the map side has four wider ones.
    count = 4 if m.mirror else 5
    span = 80/count
    for i in range(count):
        x = 251 + i*span
        y = 738 - i*span*.135
        w = span-6
        m.loft([(x,y), (x+5,y-8), (x+5+w,y-8-w*.135), (x+w,y-w*.135)],
               [(1.15, 1.16, .6, mat.RECESS), (1, 1, 2, mat.SHELL),
                (.93, .91, 2.8, mat.GREEN)], mat.GREEN)
    # Dark throats and rounded steel lips catch the moving light independently.
    for i in range(4):
        x = 366 + i*16
        y = 728 - i*2
        shape = [(x,y-2), (x+15,y-20), (x+18,y-21), (x+26,y-22),
                 (x+26,y-20), (x+11,y-2), (x+8,y-1), (x,y)]
        m.loft(shape, [(1.02, 1.02, -1, mat.SHELL), (1, 1, 2, mat.SHELL),
                       (.96, .96, 2.7, mat.TITANIUM), (.87, .83, 2.5, mat.RUBBER),
                       (.79, .76, .9, mat.RECESS)], mat.RECESS)
    # Only the right access panel has a fastener. The left houses the gauge.
    panel = ([(53,778), (77,744), (235,721), (214,746)] if m.mirror else
             [(55,775), (77,744), (240,721), (221,751)])
    m.loft(panel,
           [(1, 1, -.5, mat.SHELL), (.99, .98, .9, mat.RECESS),
            (.97, .92, 1.8, mat.TITANIUM), (.96, .88, 1.9, mat.SHELL)], mat.SHELL)
    if m.mirror:
        m.bolt(70, 762, 6, 2, .88, segments=8)
    else:
        _energy_meter(m, mat)


def _wing(m, mat):
    outside = [(16,970), (83,837), (94,829), (383,777), (393,780),
               (404,793), (357,952), (343,967), (47,1005), (18,979)]
    opening = [(55,957), (111,844), (114,839), (365,798), (370,800),
               (382,812), (345,943), (332,955), (79,986), (57,964)]
    _socket(m, mat, outside, opening, (223,889), mat.CARBON)
    for x, y, radius in [(46,974,9), (92,840,8), (385,791,8)]:
        m.bolt(x, y, radius, 10.4, .88, segments=8)
    m.bolt(283, 991, 10, 1.8, .88, segments=8)
    # Deep bevel on the lower knee pad tapers towards the inboard edge of the
    # LCD. Extend the lower return beyond the camera even under a steering lean.
    m.loft([(0,1086), (71,1022), (243,1001), (307,1011), (216,1090), (17,1120)],
           [(1,1,-1,mat.SHELL), (.992,.974,2,mat.RECESS), (.971,.94,3,mat.TITANIUM),
            (.95,.90,2,mat.RUBBER), (.94,.88,1.8,mat.SHELL)], mat.SHELL)
    previous = None
    for x, y in [(216,1090), (275,1031), (341,969), (358,955),
                 (393,843), (412,793), (432,771), (474,752), (540,720), (750,720)]:
        ring = [m.vertex(x, y+dy, h) for dy, h in (
            (0,-1), (3,3), (6,4), (12,4), (16,2), (23,1.8), (97,2),
            (600,3))]
        if previous:
            for i in range(len(ring)-1):
                finish = mat.RECESS if i >= 5 else mat.TITANIUM if i == 1 else mat.SHELL
                m.band(finish, previous[i:i+2], ring[i:i+2])
        previous = ring


def console(m, materials):
    """Build both mirrored shoulders and a single speedometer on the centreline."""
    for m.mirror in (False, True):
        _cowl(m, materials)
        _outlets(m, materials)
        _wing(m, materials)
    m.mirror = False
    outside = [(611,610), (640,583), (650,579), (850,579), (860,583),
               (889,610), (864,637), (858,640), (642,640), (636,637)]
    opening = [(627,610), (649,590), (652,589), (848,589), (851,590),
               (874,610), (856,628), (853,629), (645,629), (643,628)]
    _socket(m, materials, outside, opening, (750,608), materials.SHELL)
