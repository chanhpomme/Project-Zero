"""Structural canopy parts built around the common steering and instrument hardpoints."""
import math


def shoulder(m, run, x, drop, depth):
    """Fit the outer line. Keep the centreline below the sightline and the gauges fixed."""
    fit = m.cabin
    side = min(1., max(0., (run+520)/495))
    bow = min(1., max(0., (-run-20)/560))
    # Keep an ergonomic minimum width at the pilot and a wider return for
    # large windscreens. The glass beam is measured at its widest point.
    beam = max(-32, min(77, (fit.beam-38)*2.1))
    depth += bow * (.36*fit.nose - 31)
    x += beam * side
    # Groovy Taxi has a laterally offset steering column. Twin Noritta's
    # inside rail faces its second pod, rather than a second outside skin.
    if fit.key == 'gtaxi':
        x += (34 if m.mirror else -34)*side
    elif fit.key == 'tnori' and not m.mirror:
        x += 35*side
    if fit.style == 'oval':
        depth += 64*side*(1-side)
        x += 26*math.sin(math.pi*side)
        side = 1-math.cos(side*math.pi*.5)
    elif fit.style == 'tank':
        x += 118*min(side,1-side)
        depth += min(50, max(0, .33*(run+350)))*bow
        side = min(1., 1.65*side)
    elif fit.style == 'blade':
        x -= 82*min(side,1-side)
        side **= 1.45
    elif fit.style == 'fork':
        # Recess between the two prow fairings.
        side += .53*max(0, 1-abs(run+174)/135)
    elif fit.style == 'wing':
        depth += 115*side*(1-side)
        side = min(1., (side*1.35)**2)
    elif fit.style == 'wedge':
        side = min(1., max(0., (side-.25)*1.6))
    return x, drop - fit.rise*side, depth


def chine(m, mat, run, edge, row):
    """Continue the seal into a thick rolled, folded or boxed painted hull."""
    f = m.cabin
    side = min(1., max(0., (run+510)/425))
    # The long outside nacelles on a forked hull rise independently of the
    # main pod. The broad flying wings run almost flat to the tips.
    height, width = {'fork': (51, 74), 'oval': (20, 54), 'wing': (9, 107),
                     'tank': (37, 68), 'blade': (24, 35), 'wedge': (16, 62)}[f.style]
    if f.key == 'tnori' and m.mirror:
        height *= .32
    if f.style == 'fork':
        height *= .5 + .66*max(0, 1-abs(run+125)/320)
    x, y, z = edge
    sign = 1 if m.mirror else -1
    # Blend radial directions around the nose. Keep x=0 on the centre seam.
    w = width * .001
    dx = sign*w*min(1., abs(x)*3.2)
    dz = -w*(1.-.73*side)
    h = (.004+.001*height*side)
    if f.style == 'oval':
        contour = [(0,.02),(.06,.27),(.17,.56),(.31,.77),(.50,.93),(.68,1),(.85,.93),(1,.68)]
    elif f.style in ('tank','fork'):
        contour = [(0,.02),(.04,.21),(.13,.74),(.20,.93),(.26,1),(.69,1),(.82,.98),(1,.65)]
    else:
        contour = [(0,.02),(.06,.30),(.16,.42),(.26,.53),(.43,.64),(.87,.98),(.94,1),(1,.79)]
    parts = [mat.RUBBER,mat.TITANIUM,mat.BODY,mat.BODY,mat.BODY,mat.BODY,mat.INLAY,mat.BODY]
    if f.style in ('tank','blade'):
        parts[2:5] = mat.SHELL, mat.INLAY, mat.TITANIUM
    elif f.style == 'wing':
        parts[4:6] = mat.INLAY, mat.BODY
    elif f.style == 'fork':
        parts[3:5] = mat.INLAY, mat.SHELL
    for (u,v), finish in zip(contour,parts):
        row.append((((x+dx*u, y+h*v, z+dz*u), (0,0)), finish))
    row.append((((x+dx, y-.018, z+dz), (0,0)), mat.SHELL))


def enamel(m, mat, run):
    """Split the inner face of the frame into flush inlays, without decals."""
    f = m.cabin
    if f.key == 'gtaxi':
        return [(.25,mat.BODY),(.5,mat.SHELL if run%40 < 20 else mat.WHITE),
                (.75,mat.WHITE if run%40 < 20 else mat.SHELL),(1.,mat.BODY)]
    if f.key == 'fsting':
        u = (run + 38) / 135
        wave = math.sin(math.tau*u)
        edge = .53 + .22*wave - .09*math.sin(math.tau*2*u)
        width = .02 + .26*(.5+.5*math.cos(math.tau*u))**2
        return [(edge-width*.5,mat.BODY),(edge+width*.5,mat.INLAY),(1.,mat.BODY)]
    if f.style == 'blade':
        return [(.14,mat.SHELL),(.19,mat.INLAY),(.73,mat.BODY),(1.,mat.CARBON)]
    if f.style == 'tank':
        return [(.24,mat.TITANIUM),(.84,mat.SHELL),(1.,mat.INLAY)]
    if f.style == 'wing':
        return [(.62,mat.BODY),(.76,mat.INLAY),(.89,mat.BODY),(1.,mat.SHELL)]
    if f.style == 'fork':
        return [(.14,mat.SHELL),(.80,mat.BODY),(.88,mat.TITANIUM),(1.,mat.SHELL)]
    return [(.16,mat.SHELL),(.28,mat.INLAY),(1.,mat.BODY)]


def post(m, mat, foot):
    """A swept hollow pillar with a flared shoe, stepped collars and gasket."""
    f = m.cabin
    if not f.sweep:
        return
    sign = 1 if m.mirror else -1
    x, y, z = foot
    thick = {'blade': 17, 'oval': 18, 'wedge': 24, 'fork': 22, 'tank': 31}[f.style]
    frame = mat.CARBON if f.style in ('blade','oval') else mat.SHELL
    # Section coordinates run across the beam and through its depth. The
    # inner faces are dark even on light hulls to shield the driver's eyes.
    section = [(-1,-.28,mat.RUBBER),(-1,.11,mat.SHELL),(-.91,.37,mat.TITANIUM),
               (-.80,.43,mat.ALLOY),(-.69,.42,mat.RUBBER),(-.65,.37,mat.RECESS),
               (-.56,.41,mat.SHELL),(-.52,.46,mat.TITANIUM),(.36,.46,frame),
               (.44,.51,mat.TITANIUM),(.62,.54,mat.INLAY),(.72,.52,mat.SHELL),
               (.85,.42,mat.BODY),(1,.17,mat.BODY),(1,-.22,mat.SHELL),(.88,-.37,mat.RUBBER)]
    # Submerge the shoe behind the rim. A constant-depth extension would
    # instead cut through the face of the dash and its ventilation slots.
    rings = [(-.06,1.52,mat.RUBBER),(-.012,1.52,mat.RUBBER),(-.004,1.52,mat.SHELL),
             (.002,1.52,mat.TITANIUM),(.008,1.46,mat.SHELL),(.020,1.42,None),
             (.026,1.36,mat.TITANIUM),(.031,1.32,mat.RECESS),(.035,1.31,mat.SHELL),
             (.040,1.30,mat.BODY),(.085,1.18,None),(.091,1.14,mat.TITANIUM),
             (.095,1.04,mat.SHELL),(.099,1.02,mat.RUBBER),(.104,1,mat.TITANIUM)]
    for i in range(1,21):
        rings.append((.104+.896*i/20,1.-.18*i/20,None))
    previous = None
    for t, width, collar in rings:
        rise = max(t,0)
        bow = rise*(1-rise)
        # Work in the modelling lens to control the blind spot on a turn,
        # then unproject into metres. No camera-facing geometry at runtime.
        depth = -z*(1-.64*rise - 1.65*min(0,t))
        run = abs(x)*696/-z + (f.sweep*3.2+160)*rise
        if f.style == 'oval':
            run += 620*bow
        elif f.style == 'blade':
            run += 130*max(0, t-.26)
        elif f.style == 'tank':
            run += 60*min(.34,rise)
        lift = (y*696/-z)*(1-t) + 695*t
        ring = []
        for u,v,_ in section:
            half = width*thick
            a = sign*(run+u*half)*depth/696
            b = lift*depth/696
            c = -depth+v*half*.001
            ring.append(((a,b,c),(0,0)))
        if previous:
            for i,(_,_,finish) in enumerate(section):
                m.band(collar or finish, [previous[i-1],previous[i]], [ring[i-1],ring[i]])
        previous = ring
