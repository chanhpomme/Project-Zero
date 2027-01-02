"""Fixed AX instruments, cowl and carbon-fibre fascia in the pilot's frame."""


if __package__:
    from .cockpit_deck import coaming, column
else:
    from cockpit_deck import coaming, column


def _socket(m, mat, outside, opening, centre, trim):
    """Follow both contours so the countersunk fasteners have room at the corners."""
    # A deep chamfered hood sits proud of the fascia. The upper and outer
    # sides shade the glass, which remains at the readouts' original depth.
    _, cy = centre
    side = trim == mat.CARBON
    previous = None
    for t, height, finish in (
        (-.32, -4, mat.RUBBER), (-.27, 1, mat.RUBBER), (-.16, 3, mat.RECESS),
        (.00, 13, mat.SHELL), (.055, 15, mat.TITANIUM), (.125, 16, mat.SHELL),
        (.22, 16, trim), (.55, 16.4, trim), (.63, 17, mat.TITANIUM),
        (.69, 17, mat.ALLOY), (.76, 16, mat.SHELL), (.86, 11, mat.RUBBER),
        (.98, 8.5, mat.RECESS), (1, 8, mat.RUBBER),
    ):
        def relief(y):
            thickness = (height-8) * (1 if side else .68)
            shade = (cy-y) / (120 if side else 48)
            return min(height, 8) + max(0, thickness) * (1.3+.64*shade)

        if m.cabin:
            heavy = m.cabin.style in ('tank','fork')
            if t == .55:
                finish = mat.TITANIUM if heavy else mat.BODY
            elif t == .125 or t == .69:
                finish = mat.BODY if heavy else mat.INLAY
            elif t == .63:
                finish = mat.INLAY if heavy else mat.SHELL
        ring = [m.vertex(x + t*(u-x), y + t*(v-y), relief(y))
                for (x, y), (u, v) in zip(outside, opening)]
        if previous:
            m.band(finish, previous, ring, True)
        previous = ring
    centre = m.vertex(*centre, 8)
    for i, vertex in enumerate(previous):
        m.tri(mat.GLASS, centre, previous[i-1], vertex)


def _sill_vertex(m, mat, run, drop, height):
    """Sweep the shoulder back along the hull. Run and drop follow the trim."""
    # A quadratic fillet takes the edge from the fascia's slope to the straight
    # side rail. Keep the two sides close to parallel in eye space as they
    # approach the seat. The lower wall rakes back beside the instrument bezel.
    bend = min(run, 76)
    top = 732 + .14*bend + .55*bend*bend/152 + .69*(run-bend)
    x = 57 - run - .46*max(0, drop-59)
    y = top + drop*(1 + .0013*run)
    d = mat.dash(x, y)
    # Inverse distance is linear along the side of the hull. The shoulder
    # shares the dashboard's depth and the last station extends past the lower frame even on a hard lean.
    depth = 1/(1/d + .0000019*run)
    return m.vertex(x, y, d-depth+height)


def _side_vent(m, mat):
    """Inset a louvred duct below the grab rail, following the sidewall."""
    def vertex(run, drop, height):
        return _sill_vertex(m, mat, run, drop, height)

    # Roll the lip back into the opening. The black throat follows the
    # curved wall in short spans to keep its corners below the slats.
    previous = None
    for inset, z, finish in ((0,-7,mat.RUBBER), (1,-2,mat.SHELL),
                             (3,0,mat.TITANIUM), (4,.5,mat.ALLOY),
                             (5,.5,mat.SHELL), (8,-3,mat.RUBBER)):
        l, r = 43+inset, 196-inset
        a, b = 91+inset, 136-inset
        k = 10-.7*inset
        rim = [vertex(u,v,z) for u,v in (
            (l,a+k), (l+k,a), (82,a), (121,a), (160,a), (r-k,a), (r,a+k),
            (r,b-k), (r-k,b), (160,b), (121,b), (82,b), (l+k,b), (l,b-k))]
        if previous:
            m.band(finish, previous, rim, True)
        previous = rim
    m.band(mat.RECESS, rim[:7], rim[13:6:-1])
    for i in range(7):
        u = 57+i*18
        previous = None
        for offset, z, finish in ((0,-3.6,mat.RECESS), (2,1.4,mat.SHELL),
                                  (4,2,mat.TITANIUM), (9,0,mat.SHELL), (11,-3.6,mat.RUBBER)):
            rib = [vertex(u+offset,99,z), vertex(u+offset+6,128,z)]
            if previous:
                m.band(finish, previous, rib)
            previous = rib


def _sill(m, mat, root, profile):
    # The window seal, upper ridge, recessed channel and inner return
    # each start on the same vertices as the front instrument panel.
    # A thin mounting flange separates the carbon wall from the instrument
    # pod. Fade the bevel into the underside of the rolled lip.
    joint = [(2, 1, mat.TITANIUM), (4, -1, mat.SHELL), (6, -6, mat.RUBBER),
             (11, -6, mat.RECESS), (14, -3, mat.TITANIUM), (17, -2, mat.SHELL)]
    wall = [(r, 0, mat.CARBON) for r in (24, 38, 56, 76, 105, 142, 183, 230, 288, 354, 430, 522, 676, 880, 1160)]
    lip = []
    previous = root
    for run, relief, material in joint + wall:
        t = min(1, run/76)
        t = t*t*(3-2*t)
        ring = []
        for i, (drop, height, _, dy, z, finish) in enumerate(profile):
            if drop >= 73:
                height += relief
                if drop > 73:
                    finish = material
            ring.append(_sill_vertex(m, mat, run, drop+t*(dy-drop), height+t*(z-height)))
            if i:
                m.band(finish, previous[i-1:i+1], ring[-2:])
        previous = ring
        lip.append((run, ring[0]))
    _side_vent(m, mat)
    return lip


def _cowl(m, mat):
    # The forward cowl ends at the outboard corners of the instruments.
    sections = [
        (57, 732), (72, 729), (150, 718), (231, 706),
        (290, 698), (365, 689), (426, 682), (458, 678),
        (470, 659), (482, 636), (503, 620), (521, 612),
        (543, 607), (570, 604), (598, 601), (608, 598),
        (640, 579), (647, 576), (655, 575), (750, 575),
    ]
    if m.cabin:
        # Rake the centre hood independently of the speedometer glass. The
        # meter retains its depth and angle so the column can pitch freely.
        shoulders = {
            'tank':  [(461,637),(476,610),(509,597),(570,597),(607,597)],
            'blade': [(488,650),(534,619),(590,596),(608,591)],
            'fork':  [(467,652),(472,610),(490,587),(525,586),(576,596),(608,596)],
            'oval':  [(472,650),(490,631),(522,616),(565,606),(597,601),(608,598)],
            'wedge': [(509,614),(586,614),(608,598)],
            'wing':  [(540,630),(575,626),(608,598)],
        }
        sections[8:16] = shoulders[m.cabin.style]
    # Each moulding has a front and side profile (drop, relief, finish).
    # Sharing the shoulder vertices keeps the rounded corner closed on lean.
    profile = [
        (0, -13, mat.RUBBER,       0, -10, mat.RUBBER),
        (2, -8, mat.SHELL,         2, -3, mat.SHELL),
        (4, -4, mat.TITANIUM,      4, 1, mat.TITANIUM),
        (6, -2, mat.ALLOY,         6, 3, mat.ALLOY),
        (8, -1.5, mat.TITANIUM,    8, 4, mat.TITANIUM),
        (10, -1, mat.RUBBER,      10, 4.5, mat.RUBBER),
        (11, 0, mat.ALLOY,        11, 4.5, mat.ALLOY),
        (13, .2, mat.ALLOY,       13, 4, mat.ALLOY),
        (15, 0, mat.TITANIUM,     15, 2, mat.TITANIUM),
        (19, -.3, mat.SHELL,      19, -2, mat.SHELL),
        (30, .2, mat.SHELL,       30, -2, mat.CARBON),
        (43, 0, mat.SHELL,        39, -2, mat.RECESS),
        (46, .3, mat.TITANIUM,    43, 2, mat.TITANIUM),
        (48, .7, mat.ALLOY,       45, 4, mat.ALLOY),
        (50, 0, mat.TITANIUM,     47, 5, mat.TITANIUM),
        (53, -.6, mat.SHELL,      51, 5, mat.SHELL),
        (55, 0, mat.TITANIUM,     53, 4, mat.TITANIUM),
        (57, .6, mat.ALLOY,       55, 2, mat.ALLOY),
        (59, 0, mat.TITANIUM,     57, 0, mat.TITANIUM),
        (62, -.6, mat.CARBON,     61, -6, mat.SHELL),
        (65, -1, mat.CARBON,      64, -10, mat.RECESS),
        (68, -1, mat.CARBON,      68, -10, mat.RUBBER),
        (73, -1, mat.CARBON,      73, -6, mat.TITANIUM),
        (87, -1, mat.CARBON,      87, -6, mat.CARBON),
        (140, -2, mat.CARBON,    140, -6, mat.CARBON),
        (230, -1, mat.CARBON,    210, -5, mat.CARBON),
        (370, -4, mat.CARBON,    370, -2, mat.CARBON),
    ]
    lip = []
    previous = None
    for x, top in sections:
        # Recess the centre pan below the steering column and the side panels.
        inset = min(1, max(0, (x-426)/70))
        ring = []
        for dy, z, *_ in profile:
            depth = z - inset * min(26, max(0, (dy-10)*.22))
            rake = max(0, (110-x)/53)*.46*max(0, dy-59)
            y = top+dy if dy < 370 else 1102
            ring.append(m.vertex(x-rake, y, depth))
        if previous:
            for i, (_, _, finish, *_) in enumerate(profile[1:]):
                if x > 458:
                    finish = mat.TITANIUM if i <= 2 else mat.SHELL if i <= 8 else mat.RECESS
                if m.cabin:
                    if i in (5, 6, 7, 14, 15):
                        finish = mat.BODY
                    if i in (4, 17):
                        finish = mat.INLAY
                    if i in (19, 20, 21) and x <= 458:
                        finish = mat.TITANIUM if m.cabin.style in ('tank','blade') else mat.BODY
                m.band(finish, previous[i:i+2], ring[i:i+2])
        else:
            lip = list(reversed(_sill(m, mat, ring, profile)))
        lip.append((57-x, ring[0]))
        previous = ring
    coaming(m, mat, lip)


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
    if m.cabin:
        # Vary the load-bearing case while preserving the ten LCD vertices
        # and mounting holes. Long cheek plates on the heavy machines, slim
        # tapered pods on the winged ones, rounded shoulders on bubble canopies.
        if m.cabin.style in ('tank','fork'):
            outside = [(-3,956),(65,829),(80,820),(396,772),(404,776),
                       (408,804),(366,960),(349,979),(19,1014),(-4,1005)]
        elif m.cabin.style == 'oval':
            outside = [(13,953),(69,851),(105,824),(369,776),(394,780),
                       (403,806),(358,949),(339,968),(66,1011),(26,1002)]
        elif m.cabin.style in ('blade','wing'):
            outside = [(2,975),(85,835),(95,828),(390,775),(401,779),
                       (404,792),(355,948),(347,963),(37,1007),(5,988)]
    _socket(m, mat, outside, opening, (223,889), mat.CARBON)
    for x, y, radius in [(46,974,9), (92,840,8), (385,791,8)]:
        m.bolt(x, y, radius, 8 + 8.2*(1.3+.64*(889-y)/120), .88, segments=8)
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
                if m.cabin and i == 2:
                    finish = mat.BODY
                m.band(finish, previous[i:i+2], ring[i:i+2])
        previous = ring


def console(m, materials):
    """Build both mirrored shoulders and a single speedometer on the centreline."""
    for m.mirror in (False, True):
        _cowl(m, materials)
        _outlets(m, materials)
        _wing(m, materials)
    m.mirror = False
    column(m, materials)
    outside = [(611,610), (640,583), (650,579), (850,579), (860,583),
               (889,610), (864,637), (858,640), (642,640), (636,637)]
    opening = [(627,610), (649,590), (652,589), (848,589), (851,590),
               (874,610), (856,628), (853,629), (645,629), (643,628)]
    _socket(m, materials, outside, opening, (750,608), materials.SHELL)
