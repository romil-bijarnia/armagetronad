"""Build the lower-detail Legacy models from the full LCMESH1 export.

Run with numpy and meshoptimizer 0.2.30a0. Only the export step needs them.
The source credit and licence in models/ apply to all three derivatives.
"""
import ctypes
import math
from pathlib import Path
import struct

import numpy as np
from rider import Rider, unit

MODELS = Path(__file__).resolve().parents[2] / "models"


def simplify(vertices, budget):
    # Blender also imports wheel() and does not need meshoptimizer.
    import meshoptimizer
    from meshoptimizer._loader import lib
    # The Python binding for this version omits the C signature for this function.
    # In particular, the error tolerance is a float and counts are size_t.
    P, N = ctypes.c_void_p, ctypes.c_size_t
    lib.meshopt_simplifyWithAttributes.argtypes = [
        P, P, N, P, N, N, P, N, P, N, P, N, ctypes.c_float, ctypes.c_uint, P
    ]
    lib.meshopt_simplifyWithAttributes.restype = N

    # The shell's optical data is interpolated over the mesh, so include
    # it in the collapse error.
    _, first, inverse = np.unique(vertices[:, :3].round(6), axis=0,
                                  return_index=True, return_inverse=True)
    points = vertices[first]
    indices = inverse.ravel().astype(np.uint32)
    output = np.empty_like(indices)
    weights = np.array([.025, .025, .025, .04, .04, .008, .15], dtype='f')
    count = meshoptimizer.simplify_with_attributes(
        output, indices, np.ascontiguousarray(points[:, :3]),
        np.ascontiguousarray(points[:, 3:]), weights,
        target_index_count=3 * budget, target_error=.12)
    assert count and count % 3 == 0
    triangles = points[output[:count]].reshape(-1, 3, 10)
    # Use the face normal on corners where collapsing a crease left the
    # original normal pointing through the new surface.
    edges = triangles[:, 1:, :3] - triangles[:, :1, :3]
    normals = np.cross(edges[:, 0], edges[:, 1])
    lengths = np.linalg.norm(normals, axis=1)
    live = lengths > 1e-10
    triangles = triangles[live]
    normals = normals[live] / lengths[live, None]
    for i in range(3):
        source = triangles[:, i, 3:6]
        bad = (source * normals).sum(axis=1) < 0
        source[bad] = normals[bad]
    return triangles.reshape(-1, 10)


def wheel(front, radius, level):
    """Revolve the review bike's profile about the game axle.

    Both sides share the same angular samples, even at the boundaries of
    different finishes. Each station gives the lateral position and radius
    of the rear section, followed by the slot and finish of the next band.
    The wider front lens uses the same profile with different proportions.
    """
    tread, carbon, titanium, satin, seat = 4, 3, 2, 1, 5
    section = [
        (0,      .645832, 3, tread),
        (.21848, .62265,  3, carbon),
        (.31211, .59112,  3, carbon),
        (.37453, .54073,  3, carbon),
        (.40539, .512,    2, titanium),
        (.41922, .502,    7, 0),
        (.45220, .482,    7, 0),
        (.47029, .462,    7, 0),
        (.47455, .436,    2, seat),
        (.47242, .424,    2, titanium),
        (.45220, .411,    2, satin),
        (.37134, .387,    2, satin),
        (0,      .346,    2, satin),
    ]
    if level == "authored":
        # Keep the original combined budget of 9,552 triangles. Give the
        # wider front ring more angular samples and one less barrel step.
        segments = 108 if front else 100
        if front:
            del section[10]
    elif level == "distant":
        segments = 12
        section = [section[i] for i in (0, 5, 8, 12)]
        section[2] = (*section[2][:2], 2, satin)
    else:
        segments = 36 if level == "sport" else 28
        section = [section[i] for i in (0, 2, 5, 8, 11)]
        section[3] = (*section[3][:2], 2, titanium)

    # The reduced barrels have one flat band across the middle. On the full
    # model the two halves meet at the recessed centre of the bore.
    half = np.array(section)
    points = half[:, :2]
    points[:, 0] *= 1.175 / 1.064 if front else 1
    points[:, 1] *= radius / section[0][1]
    middle = int(points[-1, 0] != 0)
    profile = np.vstack((points, points[-2+middle:0:-1] * [-1, 1]))
    bands = np.vstack((half[:len(half)-1+middle, 2:], half[-2::-1, 2:])).astype(int)
    assert len(profile) == len(bands)

    # For a non-uniformly sampled profile, average *unit* tangents so that
    # a broad sidewall cannot flatten the narrow shoulder or machined lip.
    direction = unit(np.roll(profile, -1, axis=0) - profile)
    dy, dr = unit(direction + np.roll(direction, 1, axis=0)).T
    angle = np.arange(segments) * math.tau / segments
    cos, sin = np.cos(angle), np.sin(angle)
    rings = np.zeros((len(profile), segments, 10), dtype='<f4')
    y, r = profile.T
    rings[:, :, 0] = r[:, None] * cos
    rings[:, :, 1] = y[:, None]
    rings[:, :, 2] = r[:, None] * sin
    rings[:, :, 3] = dy[:, None] * cos
    rings[:, :, 4] = -dr[:, None]
    rings[:, :, 5] = dy[:, None] * sin
    right = np.roll(rings, -1, axis=0)
    quads = np.stack((rings, right, np.roll(right, -1, axis=1),
                      np.roll(rings, -1, axis=1)), axis=2)
    quads[:, :, :, 8] = bands[:, 1, None, None]
    return {slot: quads[bands[:, 0] == slot][:, :, [0, 1, 2, 0, 2, 3]].reshape(-1, 10)
            for slot in (2, 3, 7)}


def export(name, budgets):
    # Regenerate the clothing and trim together to keep their moving seams
    # coincident. Independent material decimation would open gaps at joints.
    rider = Rider(name).build()
    with (MODELS / "lightcycle-authored.bin").open("rb") as source:
        data = bytearray(source.read(40))
        assert data[:16] == struct.pack("<8sII", b"LCMESH1", 4, 10)
        centres = struct.unpack_from("<6f", data, 16)
        wheels = [wheel(i, centres[3*i+2], name) for i in range(2)]
        for index in range(40):
            count, = struct.unpack("<I", source.read(4))
            vertices = np.frombuffer(source.read(count * 40), dtype='<f4').reshape(-1, 10)
            if count:
                group, material = divmod(index, 10)
                if group in (1, 2):
                    vertices = wheels[group-1][material]
                elif group == 3:
                    vertices = rider[material]
                else:
                    vertices = simplify(vertices, budgets[index])
            data.extend(struct.pack("<I", len(vertices)))
            data.extend(vertices.astype('<f4', copy=False).tobytes())
        assert not source.read(1)
    (MODELS / f"lightcycle-{name}.bin").write_bytes(data)
    print(name, (len(data)-200)//120, "triangles")


if __name__ == "__main__":
    # Part IDs are 10 * group + material in export_game.py.
    export("sport", {0: 2900, 2: 820, 7: 720})
    # Also used in local floor images. Keep curved rims and the fairing
    # silhouette smooth without resubmitting the full mesh.
    export("race", {0: 1120, 2: 150, 7: 200})
    export("distant", {0: 265, 2: 55, 7: 76})
