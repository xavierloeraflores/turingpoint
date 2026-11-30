"""Blender authoring source, in centimetres. Build with blender -b -P model.py -- OUT."""

import itertools
import math
import random
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

OUT = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
V = Vector
TAU = math.tau
HUBS = [(39 * x, 48 * y, 9) for x in (1, -1) for y in (-1, 1)]
PAINT, FRAME, STEEL, RUST, RUBBER, WIRE, OCHRE, CARBON, GLASS, LAMP, LENS, COPPER, INK, GREY, RED, LABEL = (
    range(16)
)


class Part:
    def __init__(self):
        self.vertices, self.faces, self.uvs, self.smooth = [], [], [], []
        self.rng = random.Random(731)

    def add(self, points, faces, finish, smooth=()):
        points = [V(p) for p in points]
        first = len(self.vertices)
        self.vertices.extend(points)
        low = V([min(p[i] for p in points) for i in range(3)])
        span = max(48, max(max(p[i] for p in points) - low[i] for i in range(3)) + 1)
        offset = [self.rng.uniform(0.015, 0.20) for _ in range(2)]
        for j, face in enumerate(faces):
            self.faces.append(tuple(first + k for k in face))
            self.smooth.append(j in smooth)
            n = (points[face[1]] - points[face[0]]).cross(points[face[2]] - points[face[0]])
            axis = max(range(3), key=lambda i: abs(n[i]))
            a, b = [(1, 2), (0, 2), (0, 1)][axis]
            tile = finish if isinstance(finish, int) else finish[j]
            coords = []
            for k in face:
                p = (points[k] - low) * (0.77 / span)
                coords.append(((tile % 4 + offset[0] + p[a]) / 4, 1 - (tile // 4 + offset[1] + p[b]) / 4))
            self.uvs.append(coords)

    def rings(self, rings, finish, smooth=False):
        n = len(rings[0])
        faces = [tuple(reversed(range(n)))]
        for i in range(len(rings) - 1):
            for j in range(n):
                k = (j + 1) % n
                faces.append((i * n + j, i * n + k, (i + 1) * n + k, (i + 1) * n + j))
        faces.append(tuple(range((len(rings) - 1) * n, len(rings) * n)))
        self.add([p for ring in rings for p in ring], faces, finish, range(1, len(faces) - 1) if smooth else ())

    def plate(self, points, depth, finish, edges=None):
        points = [V(p) for p in points]
        self.rings(
            [points, [p + V(depth) for p in points]],
            [finish] + [edges if edges is not None else finish] * len(points) + [finish],
        )

    def nameplate(self, corners):
        self.add(corners, [(0, 1, 2, 3)], LABEL)
        self.uvs[-1] = [
            ((3 + u) / 4, 1 - (3 + v) / 4) for u, v in ((0.98, 0.03), (0.02, 0.03), (0.02, 0.98), (0.98, 0.98))
        ]

    def box(self, center, size, finish, axis=(1, 0, 0)):
        x = V(axis).normalized()
        y = V((0, 0, 1)).cross(x).normalized()
        z = x.cross(y)
        pos = V(center) - z * size[2] / 2
        self.plate(
            [
                pos + x * (a * size[0] / 2) + y * (b * size[1] / 2)
                for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))
            ],
            z * size[2],
            finish,
        )

    def lathe(self, origin, axis, profile, finish, n=24, smooth=True):
        axis = V(axis).normalized()
        u = axis.cross(V((0, 1, 0)) if abs(axis.y) < 0.9 else V((1, 0, 0))).normalized()
        v = axis.cross(u)
        self.rings(
            [
                [
                    V(origin) + axis * h + r * (u * math.cos(TAU * j / n) + v * math.sin(TAU * j / n))
                    for j in range(n)
                ]
                for h, r in profile
            ],
            finish,
            smooth,
        )

    def cable(self, coords, radius, finish, n=8):
        p = [V(v) for v in coords]
        rings = []
        for i, center in enumerate(p):
            tangent = (p[min(i + 1, len(p) - 1)] - p[max(i - 1, 0)]).normalized()
            u = tangent.cross(V((0, 1, 0)) if abs(tangent.y) < 0.94 else V((1, 0, 0))).normalized()
            v = tangent.cross(u)
            rings.append(
                [center + radius * (u * math.cos(TAU * j / n) + v * math.sin(TAU * j / n)) for j in range(n)]
            )
        self.rings(rings, finish, smooth=True)

    def object(self, name, bevel=0):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.vertices, [], self.faces)
        mesh.update()
        uv = mesh.uv_layers.new(name="FinishAtlas")
        for face, coords, smooth in zip(mesh.polygons, self.uvs, self.smooth):
            face.use_smooth = smooth
            for i, coord in zip(face.loop_indices, coords):
                uv.data[i].uv = coord
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        mesh.materials.append(material)
        if bevel:
            mod = obj.modifiers.new("Machined edges", "BEVEL")
            mod.width, mod.segments, mod.angle_limit = bevel, 2, 0.64
            mod.harden_normals = True
            normals = obj.modifiers.new("Planar highlights", "WEIGHTED_NORMAL")
            normals.keep_sharp = True
        return obj


def armor(body):
    # Independent overlapping lames over a recessed, dark pressure shell.
    stations = [(-29, 10, 9), (-23, 16, 14), (-9, 18, 18), (5, 18.7, 19.4), (18, 16.5, 16.6), (29, 12.6, 10.5)]

    def arch(x, w, h):
        return [
            V((x, w * y, z * h))
            for y, z in [
                (-0.98, -0.42),
                (-1, 0.24),
                (-0.77, 0.72),
                (-0.38, 0.97),
                (0, 1.04),
                (0.38, 0.97),
                (0.77, 0.72),
                (1, 0.24),
                (0.98, -0.42),
            ]
        ]

    rows = [arch(*s) for s in stations]
    body.rings(
        [[V((p.x * (0.72 if p.x > 0 else 0.97), p.y * 0.955, p.z * 0.94 - 1.25)) for p in row] for row in rows],
        FRAME,
    )

    def seam(p, index, band):
        shift = (0, -1.7, 1.0, -2.4, 1.5, -2.4, 1.0, -1.7, 0)[band]
        return p + V((shift if index in (1, 2, 3, 4) else 0, 0, 0))

    for i, (a, b) in enumerate(itertools.pairwise(rows)):
        for j in range(8):
            quad = [
                seam(a[j], i, j),
                seam(b[j], i + 1, j),
                seam(b[j + 1], i + 1, j + 1),
                seam(a[j + 1], i, j + 1),
            ]
            middle = sum(quad, V((0, 0, 0))) / 4
            panel = [p.lerp(middle, 0.055) for p in quad]
            # Give the front brow and cheek armour their alternating spear-shaped ends.
            if i == 4:
                panel[1].x += 1.8 if j % 2 else -0.6
                panel[2].x += -0.6 if j % 2 else 1.8
            normal = (panel[1] - panel[0]).cross(panel[3] - panel[0]).normalized()
            if normal.dot(V((0, middle.y, middle.z + 3))) < 0:
                normal.negate()
            finish = GREY if (i, j) in ((0, 1), (1, 6), (3, 0)) else PAINT
            body.plate(panel, -normal * 0.72, finish, RUST)
            if i == 2 and j in (1, 6):
                # Service plate follows the individual armour facet.
                va, vb = (0.87, 0.25) if j == 1 else (0.13, 0.75)
                corners = [
                    panel[0].lerp(panel[1], u).lerp(panel[3].lerp(panel[2], u), v) + normal * 0.13
                    for u, v in ((0.80, va), (0.14, va), (0.14, vb), (0.80, vb))
                ]
                if j == 6:
                    corners = [corners[k] for k in (1, 0, 3, 2)]
                body.nameplate(corners)
            for k in (0, 2):
                p = panel[k].lerp(middle, 0.22)
                body.lathe(p, normal, [(0, 0.40), (0.15, 0.34)], STEEL, 8, False)
                body.lathe(p + normal * 0.15, normal, [(0, 0.14), (0.025, 0.14)], INK, 6, False)
    # The two halves follow the slope of the centreline plates.
    for sy in (-1, 1):
        for x in (-0.3, 3.4):
            pts = [
                (px, sy * y, 19.76 + 0.095 * px - 0.19 * y + 0.11)
                for px, y in [(x, 0.68), (x - 4.2, 5.65), (x - 6.2, 5.65), (x - 2, 0.68)]
            ]
            body.plate(pts, (0, 0, 0.055), INK)
    for sy in (-1, 1):
        # Lower cheek rail, heat exchanger slats and side service cabling.
        body.box((-1, sy * 14, -7.2), (34, 3, 2.4), STEEL)
        body.box((-6, sy * 18.45, 0.4), (15, 0.65, 4.5), FRAME)
        for x in range(-12, 1, 2):
            body.box((x, sy * 18.9, 0.4), (0.77, 0.5, 3.5), STEEL, axis=(1, 0, -0.28))
        for x in (-17, 11):
            for z in (-0.6, 1.1):
                body.lathe((x, sy * 18.3, z), (0, sy, 0), [(0, 0.55), (0.48, 0.46)], RUST, 6, False)
        for x in range(-19, 12, 3):
            body.box((x, sy * 16, -3.7), (1.25, 1.5, 6), FRAME, axis=(1, 0, 0.19))
        for j in range(2):
            body.cable(
                [
                    (-21, sy * (13 + j), 1),
                    (-23, sy * (18 + j), -5),
                    (-17, sy * (19 + j), -10 - j),
                    (-5, sy * (19 + j), -12 - j),
                    (8, sy * (15 + j), -9),
                    (14, sy * 14, -2),
                ],
                0.48,
                (WIRE, RUBBER)[j],
            )
    # Rear bulkhead, replaceable batteries and tail warning lights.
    body.box((-26, 0, -1), (6, 21, 12), FRAME)
    for s in (-1, 1):
        body.box((-29, s * 6.4, -0.3), (2, 8.8, 7.5), GREY)
        for y in (3.8, 5.4, 7, 8.6):
            body.box((-30.1, s * y, -0.4), (0.5, 0.8, 5), RUBBER)
        body.box((-30.45, s * 7, 3), (0.4, 3, 0.85), LAMP)
    body.box((-1, 0, -9), (32, 18, 5.8), FRAME)
    for x in range(-13, 14, 3):
        body.box((x, 0, -12), (1, 15, 0.8), RUST)


def optic(body, center, radius):
    # Recessed objective, knurled focus ring and a convex, coated optical surface.
    c = V(center)
    length = radius / 4.6
    shell = [
        (-2.5, 0.94),
        (-1.5, 1.12),
        (-0.35, 1.12),
        (0.02, 1.04),
        (0.28, 1.09),
        (1.1, 1.09),
        (1.49, 1.0),
        (1.49, 0.87),
        (1.15, 0.83),
        (0.90, 0.77),
        (0.88, 0.70),
    ]
    n = 48
    rings = [
        [
            c + V((h * length, r * radius * math.cos(TAU * j / n), r * radius * math.sin(TAU * j / n)))
            for j in range(n)
        ]
        for h, r in shell
    ]
    finishes = (
        [FRAME]
        + [f for f in (FRAME, FRAME, STEEL, INK, RUST, STEEL, FRAME, STEEL, INK, FRAME) for _ in range(n)]
        + [GLASS]
    )
    body.rings(rings, finishes, True)
    for j in range(24):
        a = TAU * j / 24
        body.lathe(
            c + V((0, radius * 1.1 * math.cos(a), radius * 1.1 * math.sin(a))),
            (1, 0, 0),
            [(-1.42 * length, 0.22 * length), (-0.31 * length, 0.22 * length)],
            FRAME,
            6,
        )
    lens_radius = 0.81 * radius
    coords = [c + V((2.22 * length, 0, 0))]
    faces = []
    for k in range(1, 8):
        r = k / 7
        for j in range(n):
            a = TAU * j / n
            coords.append(
                c
                + V(
                    (
                        (0.95 + 1.27 * (1 - r * r)) * length,
                        lens_radius * r * math.cos(a),
                        lens_radius * r * math.sin(a),
                    )
                )
            )
            cur = 1 + (k - 1) * n + j
            nxt = 1 + (k - 1) * n + (j + 1) % n
            faces.append((0, cur, nxt) if k == 1 else (cur - n, nxt - n, nxt, cur))
    body.add(coords, faces, LENS, range(len(faces)))
    for j, face in enumerate(faces):
        body.uvs[j - len(faces)] = [
            (
                (2.5 + 0.485 * (coords[i].y - c.y) / lens_radius) / 4,
                (1.5 + 0.485 * (coords[i].z - c.z) / lens_radius) / 4,
            )
            for i in face
        ]


def nose_and_mount(body):
    body.lathe((22, 0, 0.5), (1, 0, 0), [(-2, 10.4), (1, 10.8), (5, 9.4)], FRAME, 12, False)
    for j in range(20):
        a = TAU * j / 20
        body.lathe(
            (26, 7.7 * math.cos(a), 0.6 + 7.7 * math.sin(a)),
            (1, 0, 0),
            [(0, 0.57), (1.9, 0.51)],
            STEEL,
            8,
            False,
        )
    optic(body, (28.3, 0, 0.6), 6.4)
    for sy in (-1, 1):
        body.box((24.6, sy * 9.7, -1.7), (5.1, 4.9, 5.6), FRAME)
        optic(body, (27.2, sy * 9.7, -1.7), 1.82)
        body.cable(
            [
                (28, sy * 9, 5),
                (28.5, sy * 10.6, 0.6),
                (26, sy * 9.3, -6.7),
                (23, sy * 6, -9.2),
                (19, sy * 4, -9.7),
            ],
            0.65,
            STEEL,
        )
        body.cable(
            [(25, sy * 11.5, -1.8), (25, sy * 12, -6), (21, sy * 10, -9.7), (17, sy * 7.5, -11.4)], 0.5, WIRE
        )
        body.box((7, sy * 5.8, -13), (10, 1.8, 8.5), GREY)
        body.lathe((7, sy * 5.9, -15), (0, sy, 0), [(0, 2.8), (1.4, 2.8), (1.7, 2.2)], STEEL, 12)
    body.box((9, 0, -16.4), (19, 9.9, 6.8), FRAME)
    body.box((24.5, 0, -7.9), (4.8, 11.7, 2), GREY)
    for y in (-4.2, -2.1, 0, 2.1, 4.2):
        body.box((27, y, -7.9), (0.32, 1.2, 0.82), INK)
    for sy in (-1, 1):
        body.box((10, sy * 5, -16.5), (14, 1.2, 5.8), PAINT)
        for x in (5, 8, 11, 14):
            body.box((x, sy * 5.7, -16.6), (1.25, 0.2, 3.3), INK)
        body.cable(
            [
                (-9, sy * 5, -10),
                (-10, sy * 6, -15),
                (-7, sy * 6, -19),
                (0, sy * 5.5, -19.5),
                (3, sy * 4.9, -17),
            ],
            0.47,
            (WIRE, RUBBER)[sy > 0],
        )
    body.lathe((18.5, 0, -16.4), (1, 0, 0), [(0, 3.8), (3, 3.8), (3.5, 3.3), (6.1, 3.1)], STEEL, 8, False)
    body.lathe((24.6, 0, -16.4), (1, 0, 0), [(0, 2.85), (0.15, 2.45)], INK, 24)
    body.lathe((24.78, 0, -16.4), (1, 0, 0), [(0, 1.5), (0.06, 1.3)], GLASS, 24)


def outrigger(body, hub):
    hx, hy, _ = hub
    sx, sy = math.copysign(1, hx), math.copysign(1, hy)
    a = V((sx * 12, sy * 12, 0))
    d = V((hx, hy, 0)) - a
    forward = d.normalized()
    side = V((-forward.y, forward.x, 0))

    def at(t, lateral=0, z=0):
        return a + t * d + side * lateral + V((0, 0, z))

    for h, w, f in ((4, 6.4, GREY), (-2.7, 4.9, FRAME)):
        body.box(at(0.5, 0, h), (d.length, w, 1.55), f, forward)
    for s in (-1, 1):
        for j in range(5):
            p, q = at(j / 5, s * 2.6, -2), at((j + 1) / 5, s * 2.6, 3.55)
            if j % 2:
                p.z, q.z = q.z, p.z
            body.box((p + q) / 2, ((q - p).length, 1.0, 1.25), RUST, q - p)
        for j in (0, 0.38, 0.76):
            body.box(at(j + 0.08, s * 3.25, 1.2), (6.8, 1, 5.5), FRAME, forward)
            for t in (j + 0.025, j + 0.13):
                body.lathe(at(t, s * 3.65, 2.35), s * side, [(0, 0.6), (0.4, 0.54)], STEEL, 6, False)
        body.lathe(at(0.11, s * 3.75, 0.8), s * side, [(0, 2.5), (0.6, 2.5), (0.9, 2)], RUST, 12)
        body.lathe(at(0.11, s * 4.65, 0.8), s * side, [(0, 1.2), (0.32, 1.06)], STEEL, 6, False)
    for j in range(4):
        body.box(at(0.17 + j * 0.205, 0, 5.1), (7, 6.65, 0.65), PAINT if j in (0, 3) else GREY, forward)
        for s in (-1, 1):
            body.lathe(at(0.12 + j * 0.205, s * 2.4, 5.43), (0, 0, 1), [(0, 0.35), (0.12, 0.32)], STEEL, 8)
    for t in (0.68, 0.72, 0.76):
        body.box(at(t, 0, 4.86), (0.76, 5.1, 0.10), OCHRE, forward)
    for j in (0, 1):
        body.cable(
            [
                at(t, (-1.7 + j * 3) + 0.8 * math.sin(t * math.pi), -2.2 - (3.9 + j) * math.sin(t * math.pi))
                for t in [k / 12 for k in range(13)]
            ],
            0.5,
            (WIRE, RUBBER)[j],
        )
        for t in (0.12, 0.19, 0.80, 0.86):
            z = -2.2 - (3.9 + j) * math.sin(t * math.pi)
            body.lathe(
                at(t, (-1.7 + j * 3) + 0.8 * math.sin(t * math.pi), z),
                forward,
                [(-0.54, 0.68), (0.54, 0.68)],
                STEEL,
                8,
            )
    center = V((hx, hy, 0))
    # Split motor can with exposed windings, ceramic ribs and a castellated base.
    body.lathe(
        center,
        (0, 0, 1),
        [(-10, 2.2), (-8.5, 3.8), (-3, 4.75), (4.4, 5.8), (7.3, 5), (8, 3.6)],
        FRAME,
        12,
        False,
    )
    for j in range(12):
        angle = TAU * j / 12
        r = V((math.cos(angle), math.sin(angle), 0))
        body.lathe(center + r * 4.45, (0, 0, 1), [(-4.3, 0.56), (4.1, 0.56)], COPPER, 8)
        if j % 2 == 0:
            body.box(center + r * 4.9 + V((0, 0, -1)), (1.6, 2.5, 9.5), PAINT, r)
    for z, r, f in ((-6.7, 4.1, RUST), (3.7, 5.7, STEEL), (6.35, 5.35, FRAME), (7.3, 4.85, STEEL)):
        body.lathe(center, (0, 0, 1), [(z, r), (z + 0.75, r), (z + 0.92, r - 0.2)], f, 24)
    body.lathe(center, (0, 0, 1), [(8, 2.8), (9.3, 2.5)], RUST, 16)


def propeller():
    rotor = Part()
    for z, r, f in (
        (-4.15, 5.45, LENS),
        (-3.7, 5.46, LAMP),
        (-3.15, 5.45, LENS),
        (-0.55, 3.25, FRAME),
        (0.15, 2.75, STEEL),
        (1.18, 1.55, FRAME),
    ):
        rotor.lathe((0, 0, 0), (0, 0, 1), [(z, r), (z + 0.55, r * 0.97)], f, 32)
    rotor.lathe((0, 0, 0), (0, 0, 1), [(1.66, 1.38), (2.17, 1.2)], STEEL, 6, False)
    for s in (-1, 1):
        # Airfoil stations carry pitch, sweep and a faded tip stripe.
        stations = [
            (1.8, 0, 0.8, 0),
            (4.3, 0.05, 1.20, 0.12),
            (9.4, 0.35, 1.75, 0.5),
            (15, 1.17, 1.44, 0.86),
            (16, 1.4, 1.34, 0.9),
            (18.8, 2.05, 0.85, 0.97),
            (19.6, 2.25, 0.28, 0.98),
        ]

        def ring(row, side):
            x, y, w, z = row
            return [
                (side * x, side * (y + w * l), z + h * w)
                for l, h in [(-1, 0.32), (-0.45, 0.38), (0.45, 0.04), (1, -0.21), (0.1, -0.04), (-0.78, 0.18)]
            ]

        for j, (a, b) in enumerate(itertools.pairwise(stations)):
            rotor.rings([ring(a, s), ring(b, s)], OCHRE if j == 3 else CARBON)
    return rotor


def export(obj, hulls):
    objects = [obj] + [p.object(f"UCX_{obj.name}_{i:02}") for i, p in enumerate(hulls)]
    bpy.ops.object.select_all(action="DESELECT")
    for part in objects:
        part.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=str(OUT / (obj.name + ".fbx")),
        use_selection=True,
        axis_forward="-Y",
        axis_up="Z",
        add_leaf_bones=False,
        mesh_smooth_type="FACE",
        use_tspace=True,
        bake_anim=False,
    )
    for hull in objects[1:]:
        bpy.data.objects.remove(hull, do_unlink=True)


def atlas_material():
    mat = bpy.data.materials.new("M_Drone")
    mat.use_nodes = True
    nodes, link = mat.node_tree.nodes, mat.node_tree.links.new
    bsdf = nodes.get("Principled BSDF")

    def texture(name, raw):
        node = nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(str(OUT / f"T_Drone_{name}.png"))
        if raw:
            node.image.colorspace_settings.name = "Non-Color"
        return node.outputs["Color"]

    color = texture("Base", False)
    link(color, bsdf.inputs["Base Color"])
    link(color, bsdf.inputs["Emission Color"])
    channels = nodes.new("ShaderNodeSeparateColor")
    link(texture("RME", True), channels.inputs[0])
    link(channels.outputs[0], bsdf.inputs["Roughness"])
    link(channels.outputs[1], bsdf.inputs["Metallic"])
    power = nodes.new("ShaderNodeMath")
    power.operation = "MULTIPLY"
    power.inputs[1].default_value = 7
    link(channels.outputs[2], power.inputs[0])
    link(power.outputs[0], bsdf.inputs["Emission Strength"])
    normal = nodes.new("ShaderNodeNormalMap")
    link(texture("Normal", True), normal.inputs["Color"])
    link(normal.outputs[0], bsdf.inputs["Normal"])
    return mat


bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"
bpy.context.scene.unit_settings.scale_length = 0.01
material = atlas_material()
body = Part()
armor(body)
nose_and_mount(body)
body_hulls = []
for center, size in [((0, 0, 2), (53, 31, 25)), ((8, 0, -15), (30, 11, 9))]:
    hull = Part()
    hull.box(center, size, FRAME)
    body_hulls.append(hull)
for hub in HUBS:
    outrigger(body, hub)
    root = V((math.copysign(13, hub[0]), math.copysign(13, hub[1]), 1))
    end = V((hub[0], hub[1], 1))
    hull = Part()
    hull.box((root + end) / 2, ((end - root).length - 4, 6.5, 6.5), FRAME, end - root)
    body_hulls.append(hull)
chassis = body.object("SM_DroneChassis", 0.13)
export(chassis, body_hulls)
rotor = propeller().object("SM_DroneRotor", 0.055)
disc, can = Part(), Part()
disc.lathe((0, 0, 0), (0, 0, 1), [(-0.9, 19.6), (2.2, 19.6)], FRAME, 20)
can.lathe((0, 0, 0), (0, 0, 1), [(-17, 4), (-6, 5.8), (1, 5.8)], FRAME, 12)
export(rotor, [disc, can])

# Optional studio render of the same modular meshes and textures exported above.
if "--render" in sys.argv:
    scene = bpy.context.scene
    for i, hub in enumerate(HUBS):
        copy = rotor if i == 0 else rotor.copy()
        if i:
            bpy.context.collection.objects.link(copy)
        copy.location = hub
        copy.rotation_euler.z = (0.65, 1.8, -0.8, 0.28)[i]
    scene.world = bpy.data.worlds.new("Studio")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.28, 0.31, 0.37, 1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.22
    bpy.ops.mesh.primitive_plane_add(size=20000, location=(0, 0, -30))
    ground = bpy.data.materials.new("Charcoal")
    ground.use_nodes = True
    ground.node_tree.nodes.get("Principled BSDF").inputs["Base Color"].default_value = (0.013, 0.017, 0.022, 1)
    bpy.context.object.data.materials.append(ground)

    def aim(obj, point):
        obj.rotation_euler = (V(point) - obj.location).to_track_quat("-Z", "Y").to_euler()

    for loc, energy, size, tint in [
        ((72, -80, 125), 185000, 85, (1, 0.90, 0.78)),
        ((-75, 60, 100), 220000, 65, (0.74, 0.85, 1)),
        ((88, 90, 50), 44000, 55, (1, 0.78, 0.59)),
        ((110, -45, 2), 40000, 48, (0.80, 0.88, 1)),
    ]:
        bpy.ops.object.light_add(type="AREA", location=loc)
        light = bpy.context.object
        light.data.energy, light.data.shape, light.data.size, light.data.color = energy, "DISK", size, tint
        aim(light, (0, 0, 0))
    bpy.ops.object.camera_add(location=(168, -96, 63))
    scene.camera = bpy.context.object
    aim(scene.camera, (0, 0, -1))
    scene.camera.data.type = "ORTHO"
    scene.camera.data.ortho_scale = 158
    scene.camera.data.clip_end = 1000
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 20
    scene.cycles.use_denoising = True
    scene.render.resolution_x, scene.render.resolution_y = 1440, 920
    scene.render.resolution_percentage = 100
    scene.render.filepath = str(OUT / "CombatDrone.png")
    bpy.ops.render.render(write_still=True)
