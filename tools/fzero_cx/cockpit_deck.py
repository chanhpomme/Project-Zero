"""Upper shell, canopy socket and steering column in the pilot's frame."""
import math

if __package__:
    from . import cockpit_shell
else:
    import cockpit_shell


def _mix(a, b, t):
    return tuple(x+t*(y-x) for x, y in zip(a, b))


# Distance along the instrument lip, half-beam, drop and forward distance
# in millimetres. The fairing rounds the nose and runs back past the seat.
# The same stations carry the seal, the outer paint and the inboard tray.
_STATIONS = (
    (-693,   0,  37, 747), (-598,  78,  37, 744), (-551, 117,  57, 739),
    (-486, 167,  70, 729), (-446, 195,  78, 717), (-425, 211,  90, 706),
    (-401, 233, 100, 692), (-369, 258, 104, 676), (-308, 299, 104, 648),
    (-233, 341, 103, 604), (-174, 372, 101, 565), ( -93, 410,  99, 511),
    ( -15, 438,  98, 458), (   0, 442,  98, 445), (  38, 450,  99, 412),
    (  76, 455, 102, 380), ( 142, 459, 109, 334), ( 230, 460, 120, 293),
    ( 354, 460, 131, 252), ( 430, 460, 138, 230), ( 522, 460, 144, 210),
    ( 676, 460, 153, 183), ( 880, 460, 164, 157), (1160, 460, 175, 130),
)


def _outer(run):
    for (a, *p), (b, *q) in zip(_STATIONS, _STATIONS[1:]):
        if run <= b:
            return _mix(p, q, (run-a)/(b-a))
    raise ValueError(f"No canopy station for {run}")


def coaming(m, mat, lip):
    """Bridge the front fascia and side sills to the base of the windscreen."""
    # The first edge comes from the actual console mesh. Shape the crown,
    # recessed gasket channel and rounded outboard fairing in cross-section.
    profile = (
        (.035,  1, mat.RUBBER), (.065,  2, mat.TITANIUM), (.090,  2, mat.DECK),
        (.220,  3, mat.DECK), (.525,  2, mat.DECK), (.565,  1, mat.DECK),
        (.592, -2, mat.RUBBER), (.635, -2, mat.RECESS), (.652,  3, mat.RUBBER),
        (.679,  6, mat.DECK), (.700,  7, mat.TITANIUM), (.722,  7, mat.SHELL),
        (.751,  5, mat.RUBBER), (.770,  5, mat.RECESS), (.803,  9, mat.FAIRING),
        (.843, 11, mat.FAIRING), (.904, 12, mat.FAIRING), (.951, 11, mat.FAIRING),
        (.987,  7, mat.FAIRING), (1.00,  1, mat.FAIRING), (1.00, -9, mat.RUBBER),
    )
    tray = []
    previous = None
    if m.cabin and m.cabin.key in ('gtaxi', 'fsting'):
        # Sample the taxi checks and the Stingray's flame stripe along the
        # original lip. Keep every joint at the original hardpoint.
        pitch = 20 if m.cabin.key == 'gtaxi' else 6
        dense = []
        for (u,p),(v,q) in zip(lip,lip[1:]):
            dense.append((u,p))
            for run in range(min(420,(u-1)//pitch*pitch), max(-490,v), -pitch):
                dense.append((run, (_mix(p[0], q[0], (run-u)/(v-u)), (0,0))))
        lip = dense + lip[-1:]
    for run, edge in lip:
        x, drop, depth = _outer(run)
        if m.cabin:
            x, drop, depth = cockpit_shell.shoulder(m, run, x, drop, depth)
        end = ((x if m.mirror else -x)*.001, -drop*.001, -depth*.001)
        # The channel under the canopy climbs toward the pilot's elbows.
        # Keep the instrument tray below it. The upstand is visible from
        # inside the ship even with the near and far lips in silhouette.
        side = min(1, max(0, (run+175)/575))
        wall = .026*side*side*(3-2*side)
        bands = []
        for t, rise, finish in profile:
            if m.cabin and t > .904:
                break
            a, b, c = _mix(edge[0], end, t)
            y = b+.001*rise + wall*min(1, max(0, (t-.635)/.17))
            if m.cabin and finish == mat.FAIRING:
                # Split the paint band just once, from the seal to the bead.
                if t == .904:
                    start = bands[-1][0][0]
                    for fraction, material in cockpit_shell.enamel(m, mat, run):
                        pos = _mix(start, (a,y,c), fraction)
                        bands.append(((pos, (0,0)), material))
            else:
                bands.append((((a, y, c), (t, 0)), finish))
        if m.cabin:
            base = bands[-1][0][0]
            if run == 0:
                foot = base
            cockpit_shell.chine(m, mat, run, base, bands)
        row = [edge]
        for i, (vertex, finish) in enumerate(bands):
            row.append(vertex)
            if previous:
                m.band(finish, previous[i:i+2], row[-2:])
        tray.append((run, row[3][0], row[5][0]))
        previous = row
    if m.cabin:
        cockpit_shell.post(m, mat, foot)
    _demister(m, mat, tray, -338, -112, m.cabin.vanes if m.cabin else 9)
    _demister(m, mat, tray, 101, 344, max(4, m.cabin.vanes-2) if m.cabin else 7)
    _latch(m, mat, tray)


def _on_tray(tray, run, t, rise):
    """Sample across the shoulder in the space between the two rails."""
    for (a, p, q), (b, r, s) in zip(tray, tray[1:]):
        if b <= run <= a:
            x, y, z = _mix(_mix(p, q, t), _mix(r, s, t), (run-a)/(b-a))
            return (x, y+.001*rise, z), (0, 0)
    raise ValueError(f"No tray station for {run}")


def _demister(m, mat, tray, start, end, count):
    """Flush outlet with individual turned vanes and an inset black throat."""
    pitch = (end-start)/count

    def vertex(u, t, h):
        return _on_tray(tray, start + pitch*(u+.40*t), t, h)

    previous = None
    for i in range(count+1):
        row = []
        for j, (t, h, finish) in enumerate((
                (.01, -2, mat.RUBBER), (.07, 2, mat.SHELL), (.10, 3, mat.TITANIUM),
                (.14, 3, mat.SHELL), (.18, 1.8, mat.RECESS), (.81, 1.8, mat.RECESS),
                (.84, 3, mat.SHELL), (.90, 3, mat.TITANIUM), (.94, 1.5, mat.SHELL),
                (.99, -2, mat.RUBBER))):
            row.append(vertex(i, t, h))
            if previous and j:
                m.band(finish, previous[j-1:j+1], row[-2:])
        # Return the two open ends into the tray.
        if i in (0, count):
            flange = [vertex(i+(.08 if i else -.08), t, -2) for t in (.07,.10,.14,.18,.81,.84,.90,.94)]
            m.band(mat.SHELL, row[1:-1], flange)
        previous = row
    for i in range(count):
        previous = None
        for offset, rise, finish in ((.05, 1.4, mat.RECESS), (.18, 4, mat.DECK),
                                     (.31, 4.5, mat.TITANIUM), (.43, 4.5, mat.SHELL),
                                     (.59, 1.4, mat.RUBBER)):
            rib = [vertex(i+offset,t,rise) for t in (.15,.84)]
            if previous:
                m.band(finish, previous, rib)
            previous = rib


def _latch(m, mat, tray):
    """A short saddle clamp at each corner of the canopy frame."""
    previous = None
    for width, span, h, finish in (
            (43, .64, -2, mat.RECESS), (41, .61, 2.8, mat.RUBBER),
            (34, .58, 7, mat.SHELL), (31, .54, 8, mat.TITANIUM),
            (26, .48, 9, mat.DECK), (19, .41, 9, mat.SHELL)):
        rim = [_on_tray(tray, 16+width*u, .5+span*t, h) for u, t in (
            (-1,-.72), (-.7,-1), (.7,-1), (1,-.72),
            (1,.72), (.7,1), (-.7,1), (-1,.72))]
        if previous:
            m.band(finish, previous, rim, True)
        previous = rim
    m.band(mat.DECK, rim[:4], rim[7:3:-1])
    for t in (.26, .75):
        previous = None
        for radius, h, finish in ((1.15,8,mat.RECESS), (1,9.7,mat.RUBBER),
                                  (.78,10.3,mat.ALLOY), (.48,10.5,mat.TITANIUM),
                                  (.40,9.5,mat.RECESS)):
            bolt = [_on_tray(tray, 16+radius*10*math.cos(i*math.tau/8),
                             t+radius*.12*math.sin(i*math.tau/8), h) for i in range(8)]
            if previous:
                m.band(finish, previous, bolt, True)
            previous = bolt
        m.band(mat.RECESS, bolt[:4], bolt[7:3:-1])


def _carrier(m, mat):
    """Faceted cradle beneath the speedometer, recessed around the shaft."""
    # The mounting flange wraps the boot. Leave the space below the
    # instrument pods dark and return the two side braces into that space.
    rim = [(750,657), (623,657), (547,680), (506,736), (487,868),
           (424,1008), (409,1110), (750,1110)]
    previous = None
    for t, h, finish in (
            (0,-21,mat.RECESS), (.042,5,mat.DECK), (.058,7,mat.SHELL),
            (.11,8,mat.DECK), (.15,6,mat.RUBBER), (.17,6,mat.RECESS),
            (.19,9,mat.SHELL), (.23,10,mat.DECK), (.8,6,mat.DECK)):
        row = []
        for i, (x, y) in enumerate(rim):
            angle = i*math.pi/(len(rim)-1)
            u, v = _mix((x,y), (750-170*math.sin(angle), 837-148*math.cos(angle)), t)
            row.append(m.vertex(u, v, h))
        if previous:
            m.band(finish, previous, row)
        previous = row
    for x, y in ((565,725), (517,964)):
        m.bolt(x,y,10,8,.95,segments=6)


def column(m, mat):
    """Concentric bearing and folded steering boot around the yoke shaft."""
    # Use the spindle's tilted orthonormal frame. Keep the wide mounting
    # ring on the stationary console while the smaller shaft turns inside.
    for m.mirror in (False, True):
        _carrier(m, mat)
    m.mirror = False
    c = 1/math.hypot(1, mat.TILT)
    s = c*mat.TILT
    previous = None
    for depth, radius, finish in (
            (495, 142, mat.RECESS), (471, 137, mat.DECK), (466, 134, mat.SHELL),
            (464, 132, mat.TITANIUM), (464, 128, mat.SHELL), (469, 126, mat.RUBBER),
            (469, 118, mat.RECESS), (457, 112, mat.DECK), (455, 107, mat.TITANIUM),
            (455, 103, mat.SHELL), (459, 101, mat.RUBBER), (449, 98, mat.DECK),
            (444, 96, mat.DECK), (443, 93, mat.SHELL), (448, 88, mat.RUBBER),
            (435, 84, mat.DECK), (432, 80, mat.SHELL), (438, 76, mat.RUBBER),
            (424, 72, mat.DECK), (421, 69, mat.SHELL), (427, 65, mat.RUBBER),
            (412, 60, mat.SHELL), (410, 57, mat.TITANIUM), (410, 52, mat.SHELL),
            (415, 49, mat.RUBBER), (415, 19, mat.RECESS)):
        row = []
        for i in range(32):
            a = math.tau*i/32
            # Flatten the top of the bearing below the speedometer hood.
            x = radius*math.cos(a)
            y = radius*math.sin(a) * (.79 if math.sin(a) > 0 else 1)
            row.append(((x*.001, (c*y-s*depth)*.001, (-s*y-c*depth)*.001), (0, 0)))
        if previous:
            m.band(finish, previous, row, True)
        previous = row
