"""Build the game rider in bike coordinates, from the controls up.

Widths, depths and offsets are in model units. The hard shell, fabric and
piping share edge samples. All three use the original rider material slots.
"""
import math
import numpy as np

SHELL, SUIT, LIGHT, VISOR = 0, 5, 7, -1
LEVELS = ("authored", "sport", "race", "distant")


def unit(v):
    return v / np.maximum(1.e-10, np.linalg.norm(v, axis=-1, keepdims=True))


def sample(rows, subdivisions):
    # Cubic interpolation through the sculpted cross sections.
    rows = np.asarray(rows, float)
    u = np.arange((len(rows) - 1) * subdivisions + 1) / subdivisions
    i = np.minimum(u.astype(int), len(rows) - 2)
    t = (u - i)[:, None]
    slope = np.gradient(rows, axis=0)
    values = (rows[i] + (rows[i+1]-rows[i]) * t*t*(3-2*t)
              + (slope[i]*(1-t) - slope[i+1]*t)*t*(1-t))
    return u, values


class Rider:
    def __init__(self, name):
        self.level = LEVELS.index(name)
        self.parts = {SHELL: [], SUIT: [], LIGHT: []}

    def surface(self, p, shift, roll, material, mirror=False, lod=(), helmet=False):
        # The columns wrap around the part. Identical seam positions and
        # weights keep the suit panels together in both directions of lean.
        tangent = np.roll(p, -1, axis=1) - np.roll(p, 1, axis=1)
        normal = unit(np.cross(tangent, np.gradient(p, axis=0)))
        rows, columns = p.shape[:2]
        data = np.zeros((rows, columns, 10), dtype='<f4')
        data[:, :, :3] = p
        data[:, :, 3:6] = normal
        if helmet:
            data[:, :, 6] = 1  # The shield overrides this tag below.
        # Group 3 uses optical.zw for full-bank lateral travel and the
        # sine of the local roll about the spine. Pinned contacts use zero.
        # The cubic fit can overshoot slightly as it reaches a fixed joint.
        data[:, :, 8] = np.maximum(shift, 0).reshape(-1, 1)
        data[:, :, 9] = np.where(data[:, :, 8] > 0, np.asarray(roll).reshape(-1, 1), 0)
        if lod and self.level:
            keep = np.array(lod[self.level-1])
            data = data[keep]
            material = material[(keep[:-1]+keep[1:])//2]
            rows = len(keep)
        i, j = np.indices((rows-1, columns))
        k = (j + 1) % columns
        quads = np.stack([data[i, j], data[i, k], data[i+1, k], data[i+1, j]], axis=2)

        def emit(m, piece):
            self.parts[m].append(piece)
            if mirror:
                twin = piece[:, ::-1].copy()
                twin[:, :, (1, 4)] *= -1
                self.parts[m].append(twin)

        # Close both ends even on the small models used for floor reflections.
        for ring in (data[0, ::-1], data[-1]):
            fan = np.stack([np.broadcast_to(ring[0], ring[1:-1].shape), ring[1:-1], ring[2:]], axis=1)
            edges = fan[:, 1:, :3] - fan[:, :1, :3]
            fan[:, :, 3:6] = unit(np.cross(edges[:, 0], edges[:, 1]))[:, None, :]
            emit(SHELL, fan)

        for m in np.unique(material):
            piece = quads[material == m][:, [0, 1, 2, 0, 2, 3]].reshape(-1, 3, 10)
            # Keep the face shield in the shell draw via a negative U.
            if m == VISOR:
                piece[:, :, 6] = -1
                m = SHELL
            emit(m, piece)

    def loft(self, rows, sides, *, mirror=False, stripe=0, stripe_start=0,
             plates=(), subdivisions=2, lod=()):
        # Each station is a centre, lateral and sagittal radii, the angle of
        # the optical seam, and the amount the joint travels into the turn.
        n = sides[self.level]
        if not n:
            return
        u, values = sample(rows, subdivisions if self.level == 0 else 1)
        center = values[:, :3]
        forward = unit(unit(np.gradient(center, axis=0)) + .22 * unit(center[-1] - center[0]))
        up = unit(np.cross(forward, (0, 1, 0)))
        outside = np.cross(up, forward)
        width, height, angle, shift = values[:, 3:].T
        theta = np.deg2rad(angle[:, None])
        if stripe:
            # Vary the seam angle but keep a consistent light width over
            # muscle, elbow and wrist. Widen distant trim for legibility.
            arc = np.hypot(width[:, None]*np.sin(theta), height[:, None]*np.cos(theta))
            half = np.minimum(.36, stripe/(2*np.maximum(.03, arc)))
            half = np.maximum(half, (0, 0, .16, .26)[self.level])
            theta = theta + np.concatenate((-half, half + np.arange(n-1)*(math.tau-2*half)/(n-1)), axis=1)
        else:
            theta = theta + math.tau*np.arange(n)/n
        material = np.full((len(u)-1, n), SUIT)
        relief = np.zeros_like(theta)
        arc = np.abs((np.arange(n) + n//2) % n - n//2) * 360/n
        edge = np.abs((np.arange(n) - .5 + n/2) % n - n/2) * 360/n
        for first, last, degrees in plates:
            # Wrap the pads around the outside while leaving the flexor side soft.
            material[(u[:-1] >= first) & (u[:-1] < last), :] = np.where(arc < degrees, SHELL, SUIT)
            if self.level < 2:
                taper = 2*np.minimum(u-first, last-u)
                lip = np.minimum(taper[:, None], (degrees-edge)*n/360)
                relief = np.maximum(relief, np.minimum(1, lip))
        relief *= .05*np.minimum(width, height)[:, None]
        lateral = (width[:, None] + relief)*np.cos(theta)
        vertical = (height[:, None] + relief)*np.sin(theta)
        p = (center[:, None, :] + outside[:, None, :]*lateral[:, :, None]
             + up[:, None, :]*vertical[:, :, None])
        if stripe:
            material[(u[:-1] >= stripe_start) & (u[:-1] > 0) & (u[:-1] < u[-2]), 0] = LIGHT
        self.surface(p, shift, -.48*shift, material, mirror, lod)

    def build(self):
        self.body()
        self.arms()
        self.legs()
        self.helmet()
        self.disc()
        self.joint(.881, .164, 1.570, .031, .154, .108, helmet=True)
        self.joint(-.207, .544, .739, .042, 0, 0)
        output = {}
        for m, parts in self.parts.items():
            triangles = np.vstack(parts)
            # A long edge on a small model can turn through a corner normal.
            edges = triangles[:, 1:, :3] - triangles[:, :1, :3]
            face = unit(np.cross(edges[:, 0], edges[:, 1]))
            normals = triangles[:, :, 3:6]
            # Leave a small margin for the deformation at full bank.
            bad = np.sum(normals*face[:, None], axis=-1) < .1
            normals[bad] = face[np.nonzero(bad)[0]]
            output[m] = triangles.reshape(-1, 10)
        # Store the distance to the nearest light seam in optical.y. The
        # shader can soften its spill across curved armour without sampling
        # another texture or lighting the whole silhouette. Work on unique
        # samples in tiles to bound the exporter's temporary memory.
        lights = np.unique(output[LIGHT][:, :3], axis=0)
        for m in (SHELL, SUIT):
            points, indices = np.unique(output[m][:, :3], axis=0, return_inverse=True)
            reach = np.empty(len(points))
            for start in range(0, len(points), 256):
                delta = points[start:start+256, None] - lights
                reach[start:start+256] = np.sqrt(np.einsum('ijk,ijk->ij', delta, delta).min(axis=1))
            output[m][:, 7] = np.minimum(.30, reach[indices.reshape(-1)])
        return output

    def body(self):
        # Fit the low racing crouch. The light seam follows the waist under
        # the ribs, leaving the shoulder blades clear for the disc carrier.
        rows = [
            (-.484, 1.218, .063, .104, -10, .000),
            (-.412, 1.228, .192, .178, -18, .000),
            (-.265, 1.226, .236, .196, -28, .000),
            (-.125, 1.284, .212, .175, -35, .000),
            ( .012, 1.340, .204, .161, -40, .004),
            ( .124, 1.374, .216, .152, -45, .016),
            ( .225, 1.386, .230, .157, -49, .038),
            ( .338, 1.381, .244, .184, -52, .064),
            ( .458, 1.378, .260, .197, -53, .088),
            ( .555, 1.383, .273, .190, -48, .104),
            ( .617, 1.391, .222, .166, -33, .110),
            ( .676, 1.390, .158, .126, -24, .113),
            ( .737, 1.372, .098, .083, -15, .115),
        ]
        if self.level == 3:
            rows[-1] = (.818, 1.441, .125, .106, -15, .143)
        u, values = sample(rows, 3 if self.level == 0 else 1)
        x, z, width, depth, angle, shift = values.T
        # Allocate more samples to the longer arc above the piping.
        lower, upper = ((5, 13), (2, 6), (1, 3), (1, 1))[self.level]
        half = np.deg2rad(angle)
        gap = (.032, .056, .102, .17)[self.level]
        a = np.linspace(-math.pi/2, half-gap, lower+1).T
        b = np.linspace(half+gap, math.pi/2, upper+1).T
        theta = np.hstack((a, b))
        top = theta.shape[1]-1
        theta = np.hstack((theta[:, :-1], math.pi - theta[:, :0:-1]))
        y = width[:, None] * np.cos(theta)
        h = depth[:, None] * np.sin(theta)
        p = np.stack((np.broadcast_to(x[:, None], h.shape), y, z[:, None] + h), axis=-1)
        material = np.full((len(u)-1, p.shape[1]), SUIT)
        cap = (10, 5, 2, 1)[self.level]
        material[u[:-1] >= 6, top-cap:top+cap] = SHELL
        material[(u[:-1] > 0) & (u[:-1] < 11), lower::2*upper+1] = LIGHT
        self.surface(p, shift, -.48*shift, material, lod=(range(13), [0, 2, 4, 6, 8, 10, 12], [0, 2, 5, 9, 12]))

        # Collar and the flexible seal underneath the chin guard.
        self.loft([
            (.566, 0, 1.382, .099, .094, 0, .104),
            (.632, 0, 1.401, .143, .124, 0, .111),
            (.680, 0, 1.410, .131, .117, 0, .122),
            (.743, 0, 1.427, .115, .106, 0, .134),
            (.814, 0, 1.456, .118, .129, 0, .150),
        ], (26, 10, 6, 0), plates=[(0, 2, 181)], lod=(range(5), [0, 2, 4], []))

    def arms(self):
        # The elbow flares outside the tank. Travel eases to zero before
        # the gauntlet so the fingers stay wrapped around the handlebar.
        arm = [
            (.436, .146, 1.408, .066, .082,  28, .089),
            (.522, .222, 1.425, .120, .121,  35, .099),
            (.569, .304, 1.404, .118, .115,  12, .104),
            (.594, .361, 1.368, .111, .112,  -4, .096),
            (.612, .405, 1.318, .095, .105, -10, .083),
            (.637, .446, 1.269, .093, .103, -16, .073),
            (.669, .492, 1.206, .083, .093, -23, .058),
            (.697, .525, 1.154, .081, .085, -23, .049),
            (.734, .551, 1.109, .087, .091, -17, .044),
            (.781, .577, 1.080, .088, .091, -12, .036),
            (.840, .603, 1.043, .089, .092,  -8, .023),
            (.906, .643,  .998, .076, .079,  -4, .012),
            (.969, .682,  .962, .070, .071,   1, .003),
            (.997, .698,  .950, .072, .074,   3, .000),
            (1.035,.711,  .944, .063, .064,   5, .000),
            (1.081,.713,  .936, .056, .052,   7, .000),
        ]
        if self.level == 3:
            arm[-1] = (1.171, .71, .889, .098, .079, 15, 0)
        self.loft(arm, (28, 12, 8, 4), mirror=True, stripe=.020, stripe_start=3,
           plates=[(0, 4, 102), (7, 9, 64), (9, 13, 81), (13, 14, 181)],
           lod=(range(16), [0, 2, 4, 6, 8, 10, 12, 15], [0, 2, 5, 8, 15]))

        # Gloves sit on a swept grip, with the knuckles just above it.
        self.loft([
            (1.004, .709, .943, .052, .051, 0, 0),
            (1.063, .707, .941, .084, .050, 0, 0),
            (1.106, .710, .943, .101, .047, 0, 0),
            (1.148, .711, .945, .106, .039, 0, 0),
            (1.174, .713, .938, .092, .027, 0, 0),
            (1.187, .713, .928, .061, .015, 0, 0),
        ], (18, 8, 5, 0), mirror=True, plates=[(1, 4, 153)], lod=(range(6), [0, 2, 5], []))
        for i in range(4):
            y = .645 + i * .044
            x = 1.164 - .014*i
            r = .023 if i < 3 else .021
            self.loft([
                (x-.024, y, .951, r, r, 0, 0),
                (x+.020, y, .947, r, r, 0, 0),
                (x+.050, y, .922, r, r, 0, 0),
                (x+.051, y, .883, r, r, 0, 0),
                (x+.034, y, .852, r, r, 0, 0),
                (x-.007, y, .842, r, r, 0, 0),
                (x-.023, y, .852, .009, .010, 0, 0),
            ], (10, 4, 0, 0), mirror=True, subdivisions=1, plates=[(0, 3, 181)], lod=([0, 2, 4, 6], [], []))
        self.loft([
            (1.079, .668, .943, .035, .032, 0, 0),
            (1.098, .632, .913, .032, .032, 0, 0),
            (1.121, .617, .878, .028, .029, 0, 0),
            (1.156, .621, .853, .027, .025, 0, 0),
            (1.176, .631, .856, .014, .014, 0, 0),
        ], (10, 4, 0, 0), mirror=True)

    def legs(self):
        # Keep the knees tucked behind the intake and the boots on the pegs.
        self.loft([
            (-.350, .135, 1.264, .083, .096,  12, 0),
            (-.340, .208, 1.192, .127, .145,   7, 0),
            (-.325, .276, 1.121, .128, .147,   4, 0),
            (-.306, .328, 1.041, .127, .145,   0, 0),
            (-.287, .375,  .950, .118, .133, -12, 0),
            (-.264, .401,  .883, .106, .114, -11, 0),
            (-.235, .421,  .810, .108, .103,   4, 0),
            (-.217, .430,  .750, .109, .091,  15, 0),
            (-.205, .431,  .685, .089, .071,  27, 0),
            (-.202, .439,  .649, .060, .046,  28, 0),
            (-.217, .444,  .630, .031, .015,  32, 0),
        ], (26, 10, 6, 4), mirror=True, stripe=.014,
           plates=[(0, 2, 85), (3, 5, 60), (6, 10, 125)],
           lod=(range(11), [0, 2, 4, 6, 8, 10], [0, 2, 5, 8]))

        self.loft([
            (-.195, .432, .731, .074, .080, -10, 0),
            (-.257, .455, .755, .088, .087, -16, 0),
            (-.310, .480, .790, .098, .091, -21, 0),
            (-.391, .516, .820, .108, .103, -27, 0),
            (-.490, .542, .832, .096, .104, -30, 0),
            (-.588, .552, .825, .084, .094, -25, 0),
            (-.670, .561, .812, .073, .087, -18, 0),
            (-.742, .562, .784, .067, .079,  -8, 0),
            (-.783, .556, .754, .072, .080,  -4, 0),
            (-.857, .556, .732, .072, .076,  -9, 0),
        ], (24, 10, 6, 4), mirror=True, stripe=.017,
           plates=[(0, 2, 98), (3, 7, 62), (7, 9, 181)],
           lod=(range(10), [0, 2, 4, 6, 9], [0, 4, 9]))

        self.loft([
            (-.750, .556, .738, .075, .073,  -4, 0),
            (-.786, .556, .738, .093, .093,  -4, 0),
            (-.837, .556, .737, .091, .091,   1, 0),
            (-.895, .556, .720, .089, .088,  10, 0),
            (-.940, .556, .680, .089, .077,  25, 0),
            (-.958, .560, .636, .081, .068,  28, 0),
            (-.969, .565, .583, .081, .068,  23, 0),
            (-.951, .567, .538, .075, .061,   2, 0),
            (-.946, .567, .508, .057, .039,   0, 0),
            (-.945, .567, .500, .020, .023,   0, 0),
        ], (20, 8, 6, 4), mirror=True, stripe=.022,
           plates=[(0, 2, 181), (3, 6, 118), (7, 9, 181)],
           lod=(range(10), [0, 3, 5, 7, 9], [0, 4, 9]))

    def helmet(self):
        # One continuous shell. The chin is cut high in back for the neck
        # seal and the eye shield sits between two swept, bevelled edges.
        rows = [
            # Rear X, front X, radius Y, Z at temple, front and rear Z offsets.
            # The underside clears the tank even at full lateral travel.
            (.803, 1.006, .068, 1.436, -.021, .019),
            (.787, 1.047, .095, 1.440, -.025, .033),
            (.775, 1.082, .117, 1.449, -.032, .047),
            (.762, 1.106, .134, 1.460, -.038, .057),
            (.749, 1.118, .146, 1.472, -.043, .066),
            (.735, 1.122, .153, 1.483, -.046, .071),
            (.725, 1.120, .157, 1.491, -.046, .073),
            (.713, 1.133, .162, 1.523, -.039, .063),
            (.702, 1.137, .165, 1.559, -.033, .041),
            (.694, 1.135, .166, 1.592, -.028, .020),
            (.691, 1.130, .166, 1.611, -.025, .010),
            (.690, 1.129, .165, 1.620, -.025, .007),
            (.696, 1.123, .163, 1.631, -.023, .001),
            (.719, 1.111, .156, 1.653, -.020, -.006),
            (.751, 1.090, .142, 1.683, -.014, -.010),
            (.783, 1.060, .118, 1.711, -.009, -.009),
            (.820, 1.023, .087, 1.732, -.004, -.005),
            (.867,  .974, .047, 1.745, -.001, -.001),
            (.918,  .922, .002, 1.749,  .000,  .000),
        ]
        u, values = sample(rows, 2 if self.level == 0 else 1)
        n = (48, 20, 12, 8)[self.level]
        t = math.tau*np.arange(n)/n
        back, front, radius, height, chin, nape = values.T[:, :, None]
        # Sweep the visor back towards the temple. Keep both corners on
        # sampled meridians so the glass and opaque shell share an edge.
        half = (9, 4, 2, 2)[self.level]
        angle = math.tau*half/n
        opening = np.deg2rad(np.interp(u, [0, 6, 8, 10, 18], [57, 57, 64, 73, 73]))
        distance = np.minimum(t, math.tau-t)
        arc = np.minimum(distance/angle, (math.pi-distance)/(math.pi-angle))
        t = t + (opening[:, None]-angle)*arc*np.sign(np.sin(t))
        c = np.cos(t)
        x = (front+back)/2 + (front-back)/2*c
        y = radius*np.sin(t)
        # A smooth blend at the temples avoids a crease in the reflection.
        z = height + .5*c*((chin-nape) + c*(chin+nape))
        p = np.stack((x, y, z), axis=-1)
        material = np.full((len(u)-1, n), SHELL)
        shield = (np.arange(n) < half) | (np.arange(n) >= n-half)
        material[(u[:-1, None] >= 6) & (u[:-1, None] < 10) & shield] = VISOR
        # Sample the glass and both sides of the narrow brow independently
        # at every distance. Otherwise the row reduction can lose the trim.
        material[(u[:-1, None] >= 10) & (u[:-1, None] < 11) & shield] = LIGHT
        self.surface(p, .154, .108, material, helmet=True, lod=(
            [0, 2, 4, 5, 6, 8, 10, 11, 12, 13, 14, 15, 16, 17, 18],
            [0, 4, 6, 8, 10, 11, 13, 15, 16, 18], [0, 6, 10, 11, 14, 16, 18]))

    def disc(self):
        # The carrier and its light ring tilt with the upper spine.
        n = (52, 20, 12, 8)[self.level]
        t = math.tau*np.arange(n)/n
        profile = [
            (.099, -.068), (.154, -.050), (.191, -.030), (.218, -.017),
            (.223, -.006), (.222, .002), (.204, .010), (.174, .025),
            (.161, .027), (.155, .016), (.130, .006), (.112, .005),
            (.098, -.001), (.001, -.001),
        ]
        r, z = np.array(profile).T[:, :, None]
        x, y = r*np.cos(t), r*np.sin(t)
        p = np.stack((.460 + .9997*x + .024*z, y, 1.583 - .024*x + .9997*z), axis=-1)
        material = np.full((len(profile)-1, n), SHELL)
        material[5:8] = LIGHT
        if self.level == 0:
            material[6] = SHELL
        self.surface(p, .076, -.036, material, lod=(
            [0, 1, 3, 4, 5, 7, 8, 10, 13], [0, 3, 5, 8, 13], [0, 5, 8]))

    def joint(self, x, y, z, radius, shift, roll, helmet=False):
        # Recessed circular fittings on the helmet and knee guards.
        if self.level > 1:
            return
        n = (24, 8)[self.level]
        t = math.tau*np.arange(n)/n
        r, h = radius*np.array([
            (.79, -.73), (1, -.26), (1, -.07), (.91, .05),
            (.53, .08), (.45, .08), (.41, .025), (.36, -.025),
        ]).T[:, :, None]
        points = np.stack((x + r*np.cos(t), np.broadcast_to(y+h, (len(h), n)),
                           z - r*np.sin(t)), axis=-1)
        material = np.full((len(h)-1, n), SHELL)
        if not helmet:
            material[4] = LIGHT
        self.surface(points, shift, roll, material, True, lod=([0, 3, 5, 7], [], []), helmet=helmet)
