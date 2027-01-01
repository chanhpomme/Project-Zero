"""Bake local ambient occlusion into the cockpit's vertex colours."""
from bisect import bisect_left, bisect_right
from math import cos, inf, pi, sin, sqrt


def _directions(count):
    # Fibonacci points on a hemisphere, mirrored to light both grips identically.
    for i in range(count):
        x = (i + .5) / count
        r = sqrt(1 - x*x)
        angle = i * (3 - sqrt(5)) * pi
        a, b = cos(angle), sin(angle)
        for side in (-x, x):
            yield side, r*a, r*b, r, a, b


def _visibility(projected, triangles, radius):
    # Parallel rays: project once, then test only vertices within each triangle's
    # horizontal span. The two faces of a panel both occlude its surroundings.
    ordered = sorted(projected)
    depths = [radius] * len(projected)
    for i, j, k in triangles:
        x0, y0, z0, _ = projected[i]
        x1, y1, z1, _ = projected[j]
        x2, y2, z2, _ = projected[k]
        dx1, dy1, dx2, dy2 = x1-x0, y1-y0, x2-x0, y2-y0
        det = dx1*dy2 - dx2*dy1
        if abs(det) < 1e-13:
            continue
        lo = bisect_left(ordered, (min(x0, x1, x2),))
        hi = bisect_right(ordered, (max(x0, x1, x2), inf))
        low, high = min(y0, y1, y2), max(y0, y1, y2)
        for x, y, z, index in ordered[lo:hi]:
            if y < low or y > high:
                continue
            u = ((x-x0)*dy2 - (y-y0)*dx2) / det
            if u < 0 or u > 1:
                continue
            v = ((y-y0)*dx1 - (x-x0)*dy1) / det
            if v < 0 or u+v > 1:
                continue
            distance = z0 + u*(z1-z0) + v*(z2-z0) - z
            # Reject the originating surface, coincident seams and hits behind it.
            if .00008 < distance < depths[index]:
                depths[index] = distance
    return depths


def ambient(mesh, samples=24, radius=.030):
    """Return linear visibility by (position, normal), using paired directions and a radius in metres."""
    positions, keys, triangles = {}, {}, []
    for vertices in mesh.faces.values():
        indices = []
        for p, n, _, _ in vertices:
            i = positions.setdefault(p, len(positions))
            indices.append(i)
            keys[p, n] = i
        triangles.extend(zip(indices[::3], indices[1::3], indices[2::3]))
    # Split normals at hard edges share a visibility test but see different
    # hemispheres, so integrate the cosine term per normal.
    rays = [(i, *n) for (_, n), i in keys.items()]
    weights = [0.] * len(keys)
    occlusion = [0.] * len(keys)
    for dx, dy, dz, r, a, b in _directions(samples):
        projected = [(r*x - dx*(a*y+b*z), b*y - a*z, dx*x+dy*y+dz*z, i)
                     for (x, y, z), i in positions.items()]
        distance = _visibility(projected, triangles, radius)
        blocked = [(1 - d/radius)**2 for d in distance]
        for j, (i, nx, ny, nz) in enumerate(rays):
            weight = nx*dx + ny*dy + nz*dz
            if weight > 0:
                weights[j] += weight
                occlusion[j] += weight*blocked[i]
    return {key: 1 - .75 * shade / total for key, shade, total in zip(keys, occlusion, weights)}
