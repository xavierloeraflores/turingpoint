"""Boreal station furniture. Local axes are in metres, Z up."""

import math

import bpy
from mathutils import Vector


class _Mesh:
    """Accumulate solid parts directly in the finished prop's coordinate system."""

    def __init__(self, name):
        self.name = name
        self.vertices = []
        self.faces = []
        self.materials = []
        self.face_slots = []
        self.smooth = []

    def part(self, vertices, faces, material, smooth=()):
        offset = len(self.vertices)
        self.vertices.extend(vertices)
        face_mats = [material] * len(faces) if isinstance(material, str) else material
        for i, (face, mat) in enumerate(zip(faces, face_mats)):
            if mat not in self.materials:
                self.materials.append(mat)
            self.faces.append(tuple(offset + n for n in face))
            self.face_slots.append(self.materials.index(mat))
            self.smooth.append(i in smooth)

    def loft(self, rings, material, smooth=False, closed=False, smooth_caps=False):
        """Closed sweep of counterclockwise rings viewed from the final end."""
        count = len(rings[0])
        faces = []
        for j in range(len(rings) if closed else len(rings) - 1):
            next_start = (j + 1) % len(rings) * count
            for i in range(count):
                a = j * count + i
                b = j * count + (i + 1) % count
                faces.append((a, b, next_start + (i + 1) % count, next_start + i))
        sides = len(faces)
        if not closed:
            last = count * (len(rings) - 1)
            faces.extend([tuple(reversed(range(count))), tuple(range(last, last + count))])
        if smooth_caps:
            sides = len(faces)
        self.part([v for ring in rings for v in ring], faces, material,
                  range(sides) if smooth else ())

    def box(self, center, size, material, bevel=0, frame=None):
        """Stepped chamfers keep broad painted faces flat at small bevel widths."""
        x, y, z = center
        a, b, h = (d / 2 for d in size)
        cut = min(bevel, a * .4, b * .4, h * .6)
        if cut >= .008:
            # An inset octagon at each cap avoids coincident corner vertices.
            layers = [(-h, .72 * cut), (-h + cut, 0),
                      (h - cut, 0), (h, .72 * cut)]
        else:
            layers = [(-h, 0), (h, 0)]
        rings = []
        for dz, inset in layers:
            u, v = a - inset, b - inset
            k = cut - inset * (2 - math.sqrt(2))
            corners = ([(-u + k, -v), (u - k, -v), (u, -v + k), (u, v - k),
                        (u - k, v), (-u + k, v), (-u, v - k), (-u, -v + k)]
                       if cut else [(-u, -v), (u, -v), (u, v), (-u, v)])
            ring = [(x + dx, y + dy, z + dz) for dx, dy in corners]
            rings.append([frame(*p) for p in ring] if frame else ring)
        self.loft(rings, material)

    def tube(self, points, radius, material, sides=10, closed=False):
        """Sweep a continuous tube with miter rings at bends."""
        path = [Vector(p) for p in points]
        dirs = [(b - a).normalized() for a, b in zip(path, path[1:])]
        if closed:
            dirs.append((path[0] - path[-1]).normalized())
        reference = Vector((0, 0, 1)) if abs(dirs[0].z) < .9 else Vector((0, 1, 0))
        axis = dirs[0].cross(reference).normalized()
        rings = []
        for i, p in enumerate(path):
            if closed:
                normal = (dirs[i - 1] + dirs[i]).normalized()
            elif i == 0:
                normal = dirs[0]
            elif i == len(path) - 1:
                normal = dirs[-1]
            else:
                normal = (dirs[i - 1] + dirs[i]).normalized()
            axis = (axis - normal * axis.dot(normal)).normalized()
            across = normal.cross(axis)
            rings.append([p + radius * (math.cos(j * math.tau / sides) * axis +
                                        math.sin(j * math.tau / sides) * across)
                          for j in range(sides)])
        self.loft(rings, material, smooth=True, closed=closed)

    def finish(self):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.vertices, [], self.faces)
        for material in self.materials:
            mesh.materials.append(bpy.data.materials[material])
        for face, slot, smooth in zip(mesh.polygons, self.face_slots, self.smooth):
            face.material_index = slot
            face.use_smooth = smooth
        mesh.update()
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.collection.objects.link(obj)
        mesh.uv_layers.new(name="UV0")
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        bpy.ops.object.mode_set(mode='EDIT')
        try:
            bpy.ops.mesh.select_all(action='SELECT')
            bpy.ops.uv.smart_project(angle_limit=math.radians(62), island_margin=.002,
                                     scale_to_bounds=True)
        finally:
            bpy.ops.object.mode_set(mode='OBJECT')
            obj.select_set(False)
        return obj


def _radio_desk():
    m = _Mesh("SM_RadioDesk")
    # Cantilever worktop, shock feet, cabinet drawers and an open knee space.
    for x in (-1.18, 1.28):
        for y in (-.34, .34):
            m.box((x, y, .035), (.32, .27, .07), "Rubber", .02)
        m.box((x, 0, .109), (.24, .89, .105), "Steel", .025)
    m.box((-1.18, .01, .505), (.70, .80, .75), "Deck", .036)
    for z, h in ((.306, .265), (.561, .210), (.757, .154)):
        m.box((-1.18, -.405, z), (.623, .055, h), "Cladding", .014)
        m.box((-1.18, -.445, z + h * .19), (.260, .040, .043), "Steel", .008)
        m.box((-1.402, -.437, z + h * .18), (.045, .012, .029), "Orange")
    for y in (-.32, .32):
        m.tube([(1.28, y, .153), (1.28, y * .75, .83)], .068, "Alloy", 8)
    m.box((.05, .316, .69), (2.62, .13, .18), "Steel", .018)
    m.box((0, .012, .872), (3.07, .97, .116), "Steel", .035)
    m.box((0, 0, .962), (3.20, 1.15, .099), "Cladding", .025)
    m.box((.04, -.555, .959), (2.87, .035, .061), "Rubber", .012)

    # A folded console shell rakes the face back sixteen degrees. The local
    # control plane uses X across, Y uphill, Z towards the seated operator.
    slope = math.radians(16)
    s, c = math.sin(slope), math.cos(slope)

    def panel(x, uphill, depth):
        return (x, .008 + s * uphill - c * depth, 1.027 + c * uphill + s * depth)

    profile = [(-.022, 1.015), (.52, 1.015), (.52, 1.795),
               (.446, 1.861), (.242, 1.861)]
    # The YZ profile is counterclockwise when viewed from +X.
    m.loft([[(x, y, z) for y, z in profile] for x in (-1.46, 1.46)], "Deck")
    for x in (-1.466, 1.466):
        m.box((x, .426, .015), (.075, .848, .067), "Steel", .018, panel)
    m.box((0, .324, 1.861), (3.035, .43, .038), "Cladding", .011)
    m.box((0, .516, 1.374), (2.70, .030, .55), "Steel", .012)
    for x in (-.98, 0, .98):
        for i in range(5):
            m.box((x, .538, 1.245 + i * .068), (.77, .018, .025), "Deck")

    # A hooded spectrum display and an adjacent radio with two tuning wheels.
    m.box((-.515, .478, .034), (1.615, .588, .090), "Steel", .022, panel)
    m.box((-.515, .478, .084), (1.497, .482, .027), "Rubber", .009, panel)
    m.box((-.515, .766, .078), (1.674, .047, .155), "Cladding", .012, panel)
    for row in range(3):
        m.box((-.525, .345 + row * .122, .099), (1.37, .005, .003), "Deck", frame=panel)
    for col in range(11):
        x = -1.202 + col * .135
        m.box((x, .478, .099), (.005, .406, .003), "Deck", frame=panel)
    # Stepped spectral trace with a distinct carrier peak.
    trace = [(-1.18, .386), (-1.06, .388), (-1.00, .413), (-.94, .392),
             (-.82, .396), (-.76, .469), (-.714, .433), (-.637, .667),
             (-.583, .455), (-.514, .486), (-.453, .394), (-.366, .382),
             (-.283, .416), (-.19, .391), (.141, .388)]
    m.tube([panel(x, u, .105) for x, u in trace], .008, "Ice", 5)
    m.box((-.965, .63, .100), (.273, .018, .007), "Ice", frame=panel)

    m.box((.871, .471, .030), (.978, .622, .070), "Cladding", .020, panel)
    m.box((.864, .605, .071), (.793, .187, .030), "Steel", .012, panel)
    m.box((.697, .611, .089), (.375, .088, .012), "Ice", .004, panel)
    for i in range(5):
        m.box((.523 + i * .075, .592, .097), (.008, .040, .005), "Deck", frame=panel)
    m.box((.756, .62, .098), (.015, .086, .009), "Orange", frame=panel)
    for i in range(3):
        m.box((1.026 + i * .074, .603, .094), (.038, .076, .018),
              "Orange" if i == 0 else "Alloy", .005, panel)
    for x, r in ((.656, .095), (.976, .073)):
        m.tube([panel(x, .346, .061), panel(x, .346, .090)], r + .023, "Alloy", 16)
        m.tube([panel(x, .346, .088), panel(x, .346, .149)], r, "Rubber", 16)
        m.box((x, .346 + r * .53, .15), (.011, r * .68, .008), "Snow", frame=panel)
    for i in range(4):
        m.box((1.18, .245 + i * .052, .071), (.146, .014, .014), "Deck", frame=panel)

    # Separate low keyboard/routing pad and a gooseneck dispatch microphone.
    m.box((-.33, -.293, 1.039), (1.57, .415, .060), "Deck", .022)
    for row in range(3):
        for col in range(10):
            m.box((-.975 + col * .119 + row * .013, -.386 + row * .097, 1.080),
                  (.099, .070, .025), "Cladding" if col < 9 else "Orange", .004)
    for i in range(3):
        m.box((.277, -.387 + i * .095, 1.08), (.17, .068, .022), "Alloy", .004)
    m.box((.993, -.282, 1.038), (.43, .32, .064), "Steel", .024)
    m.tube([(1.07, -.25, 1.066), (1.07, -.24, 1.25), (1.02, -.28, 1.35),
            (.922, -.34, 1.411)], .023, "Alloy", 10)
    m.tube([(.947, -.323, 1.39), (.853, -.378, 1.457)], .047, "Rubber", 12)
    m.box((.882, -.354, 1.076), (.155, .077, .029), "Orange", .009)
    return m.finish()


def _field_generator():
    m = _Mesh("SM_FieldGenerator")
    # Sled runners with upswept toes carry the belly tank above the floor.
    profile = [(-2, .177), (-1.79, 0), (1.79, 0), (2, .177),
               (2, .24), (1.75, .165), (-1.75, .165), (-2, .24)]
    for y in (-.711, .711):
        m.loft([[(x, side, z) for x, z in profile] for side in (y + .125, y - .125)],
               "Steel")
    for x in (-1.49, 0, 1.49):
        m.box((x, 0, .193), (.19, 1.69, .10), "Alloy", .017)
    m.box((0, 0, .343), (3.78, 1.74, .247), "Steel", .036)
    m.box((0, 0, .486), (3.90, 1.80, .085), "Deck", .022)
    for y in (-.875, .875):
        for x in (-1.64, 1.64):
            m.box((x, y, .342), (.29, .019, .059), "Orange", .006)

    # Radiator head at -X. The folded cheek profile gives the housing a
    # pitched shoulder, differentiated from the orange service doors.
    radiator = [(-.79, .526), (.79, .526), (.79, 1.47), (.65, 1.69),
                (.53, 1.747), (-.53, 1.747), (-.65, 1.69), (-.79, 1.47)]
    m.loft([[(x, y, z) for y, z in radiator] for x in (-1.78, -.88)], "Deck")
    m.box((-1.787, 0, 1.09), (.036, 1.385, .949), "Rubber", .012)
    for i in range(10):
        z = .66 + i * .094
        section = [(-1.839, z), (-1.804, z + .046), (-1.789, z + .039),
                   (-1.823, z - .009)]
        m.loft([[(x, y, h) for x, h in reversed(section)] for y in (.65, -.65)], "Cladding")
    m.box((-1.843, 0, 1.094), (.024, .055, .898), "Steel", .005)
    for side in (-1, 1):
        y = side * .795
        m.box((-1.35, y, 1.085), (.69, .016, .741), "Rubber", .006)
        for i in range(7):
            m.box((-1.35, y + side * .014, .79 + i * .093), (.60, .033, .042), "Cladding", .006)

    engine = [(-.718, .528), (.718, .528), (.718, 1.485), (.548, 1.682),
              (-.548, 1.682), (-.718, 1.485)]
    m.loft([[(x, y, z) for y, z in engine] for x in (-.90, .588)], "Orange")
    for side in (-1, 1):
        for x in (-.525, .187):
            y = side * .728
            m.box((x, y, 1.033), (.666, .035, .793), "Steel", .011)
            m.box((x, y + side * .018, 1.031), (.637, .031, .764), "Orange", .011)
            m.box((x + .209, y + side * .039, 1.014), (.058, .041, .154), "Rubber", .009)
            for z in (.771, 1.294):
                m.box((x - .301, y + side * .031, z), (.046, .042, .094), "Alloy", .007)
        m.box((-.552, side * .768, 1.224), (.445, .030, .235), "Deck", .013)
        for dx in (-.101, .077):
            m.tube([(-.552 + dx, side * .780, 1.23), (-.552 + dx, side * .797, 1.23)],
                   .064, "Ice", 16)
            m.tube([(-.552 + dx, side * .799, 1.23), (-.528 + dx, side * .799, 1.256)],
                   .006, "Steel", 6)
    # Exposed alternator with fan-bell steps, cooling ribs and rubber mounts.
    for x in (.766, 1.52):
        for y in (-.339, .339):
            m.box((x, y, .584), (.253, .272, .110), "Rubber", .017)
            m.box((x, y, .679), (.173, .191, .118), "Alloy", .016)
    sections = [(.55, .41), (.64, .48), (.757, .48), (.835, .382),
                (1.416, .382), (1.53, .319), (1.634, .319), (1.68, .247)]
    rings = [[(x, r * math.cos(j * math.tau / 24), 1.008 + r * math.sin(j * math.tau / 24))
              for j in range(24)] for x, r in sections]
    m.loft(rings, "Steel", smooth=True)
    for x in (.68, .86, .963, 1.066, 1.169, 1.272, 1.375, 1.531):
        r = .492 if x == .68 else (.338 if x > 1.5 else .414)
        m.tube([(x - .012, 0, 1.008), (x + .012, 0, 1.008)], r, "Cladding", 24)
    # Turbine-pattern end grille over a dark recessed fan.
    m.tube([(1.673, 0, 1.008), (1.684, 0, 1.008)], .234, "Rubber", 24)
    for i in range(11):
        angle = math.tau * i / 11
        outline = [(r * math.cos(angle + turn), 1.008 + r * math.sin(angle + turn))
                   for r, turn in ((.073, 0), (.218, .23), (.220, .42), (.075, .26))]
        m.loft([[(x, y, z) for y, z in outline] for x in (1.682, 1.693)], "Cladding")
    m.tube([(1.682, 0, 1.008), (1.699, 0, 1.008)], .083, "Steel", 16)
    m.box((1.081, 0, 1.412), (.505, .471, .247), "Deck", .027)
    m.box((1.081, 0, 1.546), (.545, .504, .044), "Cladding", .012)
    for y in (-.165, .165):
        m.tube([(1.341, y, 1.448), (1.417, y, 1.448), (1.51, y, 1.372),
                (1.58, y, 1.291), (1.58, y, 1.245)], .027, "Rubber")
    # Exterior muffler, fuel filler and pipe supports break the roof outline.
    for x in (-.57, .18):
        m.tube([(x, .18, 1.665), (x, .18, 1.811)], .065, "Steel")
    m.tube([(-.679, .18, 1.808), (.337, .18, 1.808)], .116, "Alloy", 16)
    for x in (-.53, .15):
        m.tube([(x - .024, .18, 1.808), (x + .024, .18, 1.808)], .122, "Steel", 16)
    for x in (-.64, .36):
        lug = [(x - .102, -.31, 1.659), (x - .102, -.31, 1.721),
               (x - .059, -.31, 1.784), (x + .059, -.31, 1.784),
               (x + .102, -.31, 1.721), (x + .102, -.31, 1.659)]
        m.tube(lug, .021, "Alloy", 8)
    m.tube([(.317, .18, 1.808), (.488, .18, 1.808), (.565, .18, 1.885),
            (.565, .18, 1.976)], .052, "Steel", 12)
    m.tube([(.565, .18, 1.969), (.565, .18, 2.0)], .078, "Alloy", 12)
    m.tube([(-1.40, -.26, 1.743), (-1.40, -.26, 1.785)], .119, "Steel", 16)
    return m.finish()


def _field_cot():
    m = _Mesh("SM_FieldCot")
    # Two folding X trestles. Offset the crossed legs along X at each pivot.
    for x in (-.826, .847):
        for side in (-1, 1):
            leg_x = x + side * .030
            m.box((leg_x, side * .432, .027), (.145, .156, .054), "Rubber", .012)
            m.tube([(leg_x, side * .432, .042), (leg_x, -side * .455, .712)],
                   .031, "Alloy", 10)
        m.tube([(x - .071, 0, .367), (x + .071, 0, .367)], .052, "Deck", 12)
        m.tube([(x - .076, 0, .367), (x - .065, 0, .367)], .031, "Orange", 10)
        m.tube([(x, -.512, .708), (x, .512, .708)], .036, "Steel", 10)
    for side in (-1, 1):
        y = side * .506
        m.tube([(-1.24, y, .743), (.38, y, .743), (.68, y, .788),
                (1.234, y, .843)], .039, "Alloy", 12)
        # Downfolding lock struts link each trestle to the central rail.
        for x, knee in ((-.824, -.40), (.847, .40)):
            m.tube([(x, side * .249, .184), (knee, side * .374, .439),
                    (0, y, .718)], .018, "Steel", 8)
            m.tube([(knee, side * .367, .439), (knee, side * .389, .439)],
                   .031, "Deck", 10)
    for x, z in ((-1.236, .744), (1.236, .841)):
        m.tube([(x, -.505, z), (x, .505, z)], .039, "Alloy", 12)

    # A lightly cupped canvas sling gains height at the head. Doubled edge
    # binding and a darker underside make the tension visible from the side.
    xs = [-1.235, -1.13, -.91, -.62, -.32, 0, .32, .56, .78, 1.02, 1.235]
    ys = [-1, -.86, -.54, 0, .54, .86, 1]

    def fabric(x, t):
        span = max(0, 1 - (x / 1.24) ** 2)
        width = .521 - .020 * span + .007 * math.cos(x * 7)
        crown = .794 + .112 * max(0, (x - .37) / .865)
        sag = (.015 + .067 * span) * (1 - t * t)
        return (x, t * width, crown - sag)

    def cloth_patch(columns, rows, point, thickness, top, underside, edge):
        vertices = [point(x, t) for x in columns for t in rows]
        n = len(vertices)
        vertices += [(x, y, z - thickness) for x, y, z in vertices]
        stride = len(rows)
        faces, mats = [], []
        for i in range(len(columns) - 1):
            for j in range(stride - 1):
                a = i * stride + j
                cell = (a, a + stride, a + stride + 1, a + 1)
                faces.extend([cell, tuple(n + v for v in reversed(cell))])
                mats.extend([top, underside])
        rim = ([i * stride for i in range(len(columns))] +
               list(range(n - stride + 1, n)) +
               [i * stride + stride - 1 for i in reversed(range(len(columns) - 1))] +
               list(reversed(range(1, stride - 1))))
        for a, b in zip(rim, rim[1:] + rim[:1]):
            faces.append((b, a, a + n, b + n))
            mats.append(edge)
        m.part(vertices, faces, mats, range(len(faces) - len(rim)))

    cloth_patch(xs, ys, fabric, .055, "Ice", "Deck", "Cladding")
    for side in (-1, 1):
        for x in (-1.05, -.64, -.21, .22, .65, 1.06):
            _, y, z = fabric(x, side)
            m.box((x, y, z - .044), (.064, .038, .090), "Deck", .006)

    # Folded thermal blanket drapes across the foot rail, showing three hems.
    wrap_rows = [-1, -.96, -.90, -.72, 0, .72, .90, .96, 1]

    def blanket(x, t):
        _, _, z = fabric(x, t)
        drop = max(0, (abs(t) - .90) / .10)
        pleat = .009 * math.cos((x + .98) * 15 + t * 1.4)
        return (x, t * .559, z + .093 + pleat - .173 * drop)

    blanket_x = [-1.17, -1.10, -.94, -.76, -.64, -.584]
    cloth_patch(blanket_x, wrap_rows, blanket, .061, "Deck", "Steel", "Cladding")
    def strap(u, t):
        px, _, pz = blanket(u, t)
        return (px, t * .56, pz + .006)

    for x in (-1.09, -.685):
        cloth_patch([x - .024, x + .024], wrap_rows, strap, .008, "Orange", "Deck", "Orange")
        _, y, z = strap(x, -.97)
        m.box((x, y - .004, z), (.062, .023, .020), "Alloy", .004)

    # Pinched, rounded pillow corners, a sewn perimeter welt and a domed top.
    rings = []
    for factor, height in ((.86, -.133), (1, -.068), (1.014, -.053),
                           (.994, -.038), (.82, .034), (.52, .073), (.22, .087)):
        ring = []
        for i in range(24):
            a = i * math.tau / 24
            cs, sn = math.cos(a), math.sin(a)
            dx = .242 * math.copysign(abs(cs) ** .59, cs) * factor
            dy = .443 * math.copysign(abs(sn) ** .58, sn) * factor
            pinch = .010 * math.sin(3 * a + .48) * factor ** 2
            ring.append((.955 + dx - .028 * dy, dy + .012 + pinch,
                         .946 + height + .118 * dx - .009 * dy + pinch))
        rings.append(ring)
    m.loft(rings, "Snow", smooth=True, smooth_caps=True)
    seam = rings[2]
    m.tube(seam, .005, "Ice", 6, closed=True)
    return m.finish()


def build():
    """Build the operator desk (front -Y), generator and cot (head +X)."""
    active = bpy.context.view_layer.objects.active
    mode = active.mode if active else 'OBJECT'
    if mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')
    selected = list(bpy.context.selected_objects)
    for obj in selected:
        obj.select_set(False)
    try:
        return [_radio_desk(), _field_generator(), _field_cot()]
    finally:
        for obj in selected:
            obj.select_set(True)
        bpy.context.view_layer.objects.active = active
        if mode != 'OBJECT':
            bpy.ops.object.mode_set(mode=mode)
