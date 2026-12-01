"""Boreal freight-court props. Blender metres, Z up, operator/traffic face -Y."""

from math import cos, pi, sin, tau

import bpy
from mathutils import Vector


class _Mesh:
    """Accumulate disconnected castings, fittings and skins directly in object space."""

    def __init__(self, name):
        self.name = name
        self.vertices = []
        self.faces = []
        self.slots = []
        self.appearance = []

    def loft(self, rings, material, *, smooth=False, wrap=False, uv_rows=None):
        """Connect matching perimeter rings. Their winding points toward the last ring."""
        start = len(self.vertices)
        count = len(rings[0])
        for ring in rings:
            self.vertices.extend(ring)
        if material not in self.slots:
            self.slots.append(material)
        slot = self.slots.index(material)

        def face(indices, soften=False, uv=None):
            self.faces.append(tuple(start + i for i in indices))
            self.appearance.append((slot, soften, uv))

        if not wrap:
            face(reversed(range(count)))
        for row in range(len(rings) if wrap else len(rings) - 1):
            after = (row + 1) % len(rings)
            for i in range(count):
                j = (i + 1) % count
                uv = None
                if uv_rows is not None:
                    uv = (uv_rows[row][i], uv_rows[row][i + 1],
                          uv_rows[after][i + 1], uv_rows[after][i])
                face((row * count + i, row * count + j, after * count + j, after * count + i), smooth, uv)
        if not wrap:
            face(range((len(rings) - 1) * count, len(rings) * count))

    def finish(self):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.vertices, [], self.faces)
        mesh.update()
        for material in self.slots:
            mesh.materials.append(bpy.data.materials[material])
        surface = mesh.uv_layers.new(name="UV0")
        for face, (slot, smooth, uv) in zip(mesh.polygons, self.appearance):
            face.material_index = slot
            face.use_smooth = smooth
            # One repeat per metre for the shared tiling materials. Orient projected
            # faces consistently; swept hose has its own continuous cylindrical UVs.
            if uv is None:
                axis = max(range(3), key=lambda k: abs(face.normal[k]))
                u, v = ((1, 2), (2, 0), (0, 1))[axis]
                sign = 1 if face.normal[axis] >= 0 else -1
                uv = [(sign * self.vertices[i][u], self.vertices[i][v]) for i in face.vertices]
            for loop, value in zip(face.loop_indices, uv):
                surface.data[loop].uv = value
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.collection.objects.link(obj)
        return obj


def _rect(x, y, hx, hy, cut):
    return [(x + u, y + v) for u, v in (
        (-hx + cut, -hy), (hx - cut, -hy), (hx, -hy + cut), (hx, hy - cut),
        (hx - cut, hy), (-hx + cut, hy), (-hx, hy - cut), (-hx, -hy + cut))]


def _shell(m, x, y, levels, mat):
    m.loft([[(u, v, z) for u, v in _rect(x, y, hx, hy, cut)]
            for z, hx, hy, cut in levels], mat)


def _block(m, x, y, z0, z1, width, depth, cut, mat):
    _shell(m, x, y, [(z, width / 2, depth / 2, cut) for z in (z0, z1)], mat)


def _front_plate(m, outline, y0, y1, mat):
    # In the X/Z drawing plane counterclockwise outlines face -Y.
    m.loft([[(x, y, z) for x, z in outline] for y in (max(y0, y1), min(y0, y1))], mat)


def _tube(m, path, radius, mat, sides=10):
    points = [Vector(p) for p in path]
    tangent = (points[1] - points[0]).normalized()
    ref = Vector((0, 0, 1)) if abs(tangent.z) < 0.8 else Vector((1, 0, 0))
    across = tangent.cross(ref).normalized()
    rings, uv_rows = [], []
    distance = 0.0
    for i, p in enumerate(points):
        tangent = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        across = (across - tangent * across.dot(tangent)).normalized()
        up = tangent.cross(across)
        rings.append([tuple(p + radius * (across * cos(k * tau / sides) + up * sin(k * tau / sides)))
                      for k in range(sides)])
        if i:
            distance += (p - points[i - 1]).length
        uv_rows.append([(k * tau * radius / sides, distance) for k in range(sides + 1)])
    m.loft(rings, mat, smooth=True, uv_rows=uv_rows)


def _case():
    m = _Mesh("SM_InsulatedFreightCase")
    # Crossmembers leave two genuine fork tunnels. End feet land on the lid pads below.
    for x in (-1.51, 0, 1.51):
        _shell(m, x, 0, [(0, .199, 1.086, .081), (.043, .214, 1.11, .085),
                         (.164, .225, 1.13, .092)], "Steel")
    _shell(m, 0, 0, [(.143, 1.66, 1.10, .14), (.209, 1.767, 1.209, .15),
                    (.283, 1.767, 1.209, .15)], "Deck")
    _shell(m, 0, 0, [(.253, 1.70, 1.15, .144), (.338, 1.737, 1.18, .15),
                    (.982, 1.737, 1.18, .15), (1.051, 1.705, 1.153, .13)], "Cladding")

    # Pressed side panels have stepped edges and room for the recessed folding grips.
    for side in (-1, 1):
        for x, width in ((-1.374, .42), (0, 1.79), (1.374, .42)):
            _front_plate(m, _rect(x, .637, width / 2, .288, .089),
                         side * 1.174, side * 1.199, "Deck")
            _front_plate(m, _rect(x, .637, width / 2 - .026, .258, .072),
                         side * 1.198, side * 1.207, "Cladding")
        _front_plate(m, _rect(0, .665, .34, .124, .052), side * 1.206, side * 1.217, "Steel")
        y = side * 1.225
        _tube(m, [(-.26, y, .701), (-.26, y, .639), (-.222, y, .602),
                  (.222, y, .602), (.26, y, .639), (.26, y, .701)], .023, "Alloy", 8)
        for x in (-.258, .258):
            _block(m, x, side * 1.222, .683, .73, .09, .04, .009, "Deck")

    # The compressed gasket is visible between the shell and the pale insulated lid.
    _shell(m, 0, 0, [(1.017, 1.77, 1.216, .149), (1.062, 1.77, 1.216, .149)], "Steel")
    _shell(m, 0, 0, [(1.062, 1.758, 1.202, .149), (1.092, 1.758, 1.202, .149)], "Rubber")
    _shell(m, 0, 0, [(1.092, 1.775, 1.220, .150), (1.137, 1.79, 1.245, .152),
                    (1.245, 1.79, 1.245, .152), (1.333, 1.702, 1.164, .129)], "Ice")

    for x in (-1.51, 0, 1.51):
        # The pads and feet share the same centerlines. Long flat contact faces stay dry.
        _shell(m, x, 0, [(1.329, .233, 1.123, .088), (1.388, .222, 1.119, .086),
                         (1.42, .207, 1.10, .081)], "Deck")

    for x in (-1.05, 1.05):
        # A single closed webbing belt follows the chamfer on either side of the lid.
        route = [(-1.093, .147), (1.093, .147), (1.205, .211), (1.208, 1.066), (1.245, 1.137),
                 (1.245, 1.239), (1.156, 1.334), (-1.156, 1.334), (-1.245, 1.239),
                 (-1.245, 1.137), (-1.208, 1.066), (-1.205, .211)]
        path = [(-1.098, .135), (1.098, .135), (1.218, .201), (1.225, 1.063), (1.25, 1.133),
                (1.25, 1.25), (1.161, 1.351), (-1.161, 1.351), (-1.25, 1.25),
                (-1.25, 1.133), (-1.225, 1.063), (-1.218, .201)]
        m.loft([[(x + .071, a, b), (x + .071, y, z), (x - .071, y, z), (x - .071, a, b)]
                for (y, z), (a, b) in zip(path, route)], "Orange", wrap=True)
        for side in (-1, 1):
            _front_plate(m, _rect(x, .941, .106, .136, .031), side * 1.211, side * 1.232, "Steel")
            _front_plate(m, _rect(x, .959, .067, .086, .02), side * 1.230, side * 1.247, "Alloy")
            _block(m, x, side * 1.24, .976, .996, .106, .018, .004, "Deck")

    for side in (-1, 1):
        for y in (-.80, .80):
            _block(m, side * 1.731, y, .286, 1.021, .082, .124, .023, "Deck")
        # A document wallet and its rain lip break the symmetry of the end stampings.
        _block(m, side * 1.738, -.19, .503, .811, .037, .72, .014, "Steel")
        _block(m, side * 1.76, -.19, .54, .777, .017, .64, .007, "Alloy")
        _block(m, side * 1.769, -.19, .757, .789, .028, .66, .009, "Deck")
    return m.finish()


def _barrier():
    m = _Mesh("SM_PlowBarrier")
    # The continuous casting lifts above the two fork pockets, including their reveals.
    stations = [(-3.40, .035, .053), (-3.344, 0, 0), (-1.46, 0, 0), (-1.404, .132, 0),
                (-1.026, .132, 0), (-.97, 0, 0), (.97, 0, 0), (1.026, .132, 0),
                (1.404, .132, 0), (1.46, 0, 0), (3.344, 0, 0), (3.40, .035, .053)]
    rings = []
    for x, sill, trim in stations:
        half = [(.482 - trim, sill), (.50 - trim, sill + .021), (.50 - trim, .187),
                (.483 - trim, .222), (.326 - trim, .492), (.244 - trim, .673),
                (.183 - trim, 1.302 - trim), (.147 - trim, 1.346 - trim)]
        profile = half + [(-y, z) for y, z in reversed(half)]
        rings.append([(x, y, z) for y, z in profile])
    m.loft(rings, "Cladding")

    # A wind lip is thin on the traffic side and occasionally curls over the far edge.
    # Independent sections avoid a planar slab or a uniformly scalloped edge.
    drifts = [(-3.365, .075, .09, 1.336), (-3.28, .14, .157, 1.377),
              (-2.97, .144, .190, 1.419), (-2.62, .175, .202, 1.446),
              (-2.11, .155, .187, 1.429), (-1.64, .114, .207, 1.400),
              (-1.15, .14, .225, 1.44), (-.64, .165, .211, 1.455),
              (.03, .133, .195, 1.448), (.48, .166, .222, 1.48),
              (.90, .181, .218, 1.468), (1.42, .158, .196, 1.451),
              (1.92, .119, .177, 1.410), (2.42, .132, .204, 1.423),
              (2.93, .099, .170, 1.395), (3.20, .075, .151, 1.368),
              (3.34, .037, .109, 1.349)]
    rings = []
    for x, near, far, crest in drifts:
        # Edge roots tuck into the casting; the rounded crown crests slightly downwind.
        end_drop = max(0, abs(x) - 3.344)
        near_z = 1.343 - max(0, near - .14) * .8 - end_drop
        far_z = 1.341 - max(0, far - .144) * 1.40 - end_drop
        section = [(-near * .77, near_z - .028), (far * .75, far_z - .039),
                   (far, far_z + .001), (far * .86, far_z * .36 + crest * .64),
                   (far * .39, crest), (-near * .50, near_z * .17 + crest * .83),
                   (-near, near_z + .003)]
        rings.append([(x, y, z) for y, z in section])
    m.loft(rings, "Snow", smooth=True)

    # Reflector cassettes follow the upper face's batter, with two raised prismatic bars.
    for side in (-1, 1):
        def marker(points, inset, depth, mat):
            layers = (inset, inset + depth) if side == -1 else (inset + depth, inset)
            m.loft([[(x, side * (.244 - (z - .673) * .061 / .629 + d), z)
                     for x, z in points] for d in layers], mat)

        for x in (-2.53, 2.53):
            marker(_rect(x, .999, .324, .127, .033), -.006, .018, "Steel")
            for offset in (-.126, .087):
                p = x + offset
                marker([(p - .091, .907), (p + .038, .907), (p + .120, 1.090),
                        (p - .009, 1.090)], .011, .015, "Orange")
        # Two flush cast-in sockets mark the spreader attachment points over the pockets.
        for x in (-1.215, 1.215):
            for radius, inset, depth, mat in ((.042, -.004, .009, "Steel"), (.023, .004, .004, "Cladding")):
                circle = [(x + radius * cos(i * tau / 12), .873 + radius * sin(i * tau / 12))
                          for i in range(12)]
                marker(circle, inset, depth, mat)
    return m.finish()


def _reel():
    m = _Mesh("SM_HoseReel")
    axle_z = .904
    for x in (-.531, .531):
        _shell(m, x, 0, [(0, .127, .526, .039), (.037, .129, .526, .039),
                         (.069, .093, .488, .037)], "Deck")
    for y in (-.371, .371):
        _block(m, 0, y, .055, .132, 1.23, .124, .024, "Steel")
        # One folded A-frame on each cheek leaves a broad opening under the axle.
        frame = [(-.61, .118), (-.442, .118), (-.073, .773), (.073, .773),
                 (.442, .118), (.61, .118), (.149, .947), (.108, 1.003),
                 (-.108, 1.003), (-.149, .947)]
        _front_plate(m, frame, y - .048, y + .048, "Deck")

    def lathe(contour, mat, wrap=False, n=36):
        # Radius/axle-position contour. Increasing angle winds the face toward -Y.
        rings = [[(r * cos(tau * i / n), y, axle_z + r * sin(tau * i / n))
                  for i in range(n)] for r, y in contour]
        m.loft(rings, mat, wrap=wrap)

    lathe([(.267, .249), (.267, -.249)], "Steel")
    for side in (-1, 1):
        # Spun channel rim has an open center. Stamped spokes flare into its inner lip.
        profile = [(.482, .246), (.524, .246), (.564, .260), (.577, .282),
                   (.571, .307), (.551, .312), (.53, .287), (.482, .278)]
        lathe([(r, side * y) for r, y in (profile if side == -1 else reversed(profile))], "Orange", True)
        for i in range(5):
            theta = pi / 2 + i * tau / 5
            spoke = [(r * cos(theta + a), axle_z + r * sin(theta + a)) for r, a in
                     ((.104, -.33), (.477, -.145), (.509, -.165), (.509, .165),
                      (.471, .139), (.104, .33))]
            _front_plate(m, spoke, side * .255, side * .276, "Orange")
        y0, y1 = sorted((side * .244, side * .312), reverse=True)
        lathe([(.151, y0), (.151, y1)], "Orange", n=24)
        y0, y1 = sorted((side * .299, side * .444), reverse=True)
        lathe([(.096, y0), (.096, y1)], "Alloy", n=20)

    # The nearly full drum shows one continuous outer winding over a dark hose pack.
    # Rounded ends on the buried layers read as circles of hose between the spokes.
    pack_end = [(.245, .203), (.258, .228), (.277, .247), (.300, .251),
                (.321, .243), (.335, .229), (.351, .244), (.373, .251),
                (.392, .245), (.409, .225), (.414, .204)]
    lathe(pack_end + [(r, -y) for r, y in reversed(pack_end)], "Rubber", True)
    turns, per_turn, hose_radius = 6.81, 32, .035
    path = []
    samples = round(turns * per_turn)
    for i in range(samples + 1):
        t = i / samples
        a = -.58 + (t - 1) * turns * tau
        path.append((.442 * cos(a), .232 - .464 * t, axle_z + .442 * sin(a)))
    # Peel off the last turn tangentially, inside the cheek, then sag into the holster.
    path.extend([(.419, -.234, .708), (.488, -.229, .758), (.548, -.205, .786),
                 (.610, -.167, .777), (.660, -.116, .734), (.683, -.060, .655),
                 (.691, .004, .546), (.699, .080, .479), (.707, .159, .461),
                 (.710, .231, .483), (.705, .282, .556), (.698, .312, .661)])
    _tube(m, path, hose_radius, "Rubber", 8)

    # Parked dispensing pistol and metal goose-neck, outboard of the right cheek.
    _front_plate(m, [(.497, .108), (.575, .108), (.642, .751), (.569, .769)], .298, .364, "Deck")
    _block(m, .600, .333, .722, .834, .223, .098, .021, "Steel")
    _tube(m, [(.697, .31, .637), (.695, .332, .733)], .047, "Alloy")
    _tube(m, [(.695, .332, .720), (.678, .359, .811), (.640, .395, .906)], .061, "Orange")
    _tube(m, [(.651, .39, .883), (.626, .401, .943), (.585, .397, .983),
              (.486, .349, 1.018)], .029, "Alloy")
    _tube(m, [(.642, .392, .902), (.601, .422, .875), (.599, .419, .804),
              (.623, .390, .761), (.684, .338, .731)], .014, "Steel", 8)

    # Crank on the operator face, supply swivel on the back.
    _front_plate(m, [(-.240, .676), (-.194, .656), (.063, .881),
                     (.058, .94), (.010, .960), (-.239, .733)], -.432, -.458, "Alloy")
    _tube(m, [(-.211, -.451, .702), (-.211, -.489, .702)], .028, "Steel")
    _tube(m, [(-.211, -.482, .702), (-.211, -.606, .702)], .045, "Rubber")
    _tube(m, [(0, .415, axle_z), (0, .476, axle_z)], .076, "Steel", 6)
    _tube(m, [(0, .465, axle_z), (0, .526, axle_z), (.018, .562, axle_z),
              (.054, .578, axle_z), (.141, .578, axle_z)], .038, "Alloy")
    _tube(m, [(.118, .578, axle_z), (.154, .578, axle_z)], .050, "Deck", 8)
    # Keep the bounds centered even though the crank and nozzle are asymmetric.
    for axis in (0, 1):
        middle = (min(v[axis] for v in m.vertices) + max(v[axis] for v in m.vertices)) / 2
        m.vertices = [tuple(value - middle if k == axis else value for k, value in enumerate(v))
                      for v in m.vertices]
    return m.finish()


def build():
    """Construct the three joined, ground-centered static mesh objects in the current collection."""
    return [_case(), _barrier(), _reel()]
