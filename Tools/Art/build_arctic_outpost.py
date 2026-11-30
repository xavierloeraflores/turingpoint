"""Build Boreal Outpost in UE editor Python. Layout dimensions are in metres.

After regenerating the level, use Build Paths and save, or bake it headlessly
with UnrealEditor-Cmd and the following arguments after the .uproject path:

    -run=ResavePackages -BuildNavigationData -Map=/Game/Operations/ArcticOutpost
    -ProjectOnly -AllowCommandletRendering -IgnoreChangelist
    -ini:Engine:[/Script/NavigationSystem.NavigationSystemV1]:bWaitForAsyncLoadingBeforeBuildingNavigationAutomatically=False

The commandlet finishes compiling static meshes before building navigation.
The override releases the editor's async-loading gate for this invocation.
"""
import math
import random

import unreal as ue


LEVEL = "/Game/Operations/ArcticOutpost"
KIT = "/Game/Operations/Boreal"
assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
if assets.does_asset_exist(LEVEL):
    assert levels.load_level(LEVEL)
else:
    assert levels.new_level(LEVEL, is_partitioned_world=False)
for old in actors.get_all_level_actors():
    if old.actor_has_tag("BorealGraybox"):
        actors.destroy_actor(old)

parent = ue.load_asset("/Engine/BasicShapes/BasicShapeMaterial")
palette = {}
for name, rgb in {
    "Snow": (.72, .81, .86), "Ice": (.40, .54, .62), "Steel": (.075, .11, .13),
    "Cladding": (.29, .37, .39), "Orange": (.87, .17, .034), "Deck": (.16, .21, .23),
}.items():
    path = KIT + "/MI_" + name
    mat = ue.load_asset(path) if assets.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
        "MI_" + name, KIT, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    ue.MaterialEditingLibrary.set_material_instance_parent(mat, parent)
    ue.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mat, "Color", ue.LinearColor(*rgb, 1))
    assets.save_loaded_asset(mat, False)
    palette[name] = mat

meshes = {name: ue.load_asset("/Engine/BasicShapes/" + name) for name in ("Cube", "Cylinder", "Sphere")}
group = "Station"


def position(p):
    return ue.Vector(*(v * 100 for v in p))


def actor(cls, label, p, yaw=0, pitch=0):
    rot = ue.Rotator(pitch=pitch, yaw=yaw)
    item = actors.spawn_actor_from_class(cls, position(p), rot)
    if not item:
        raise RuntimeError("Could not place " + label)
    item.tags = ["BorealGraybox"]
    item.set_actor_label(label)
    item.set_folder_path("Boreal/" + group)
    return item


def block(label, p, size, material, yaw=0, pitch=0, mesh="Cube", solid=True):
    item = actor(ue.StaticMeshActor, label, p, yaw, pitch)
    comp = item.static_mesh_component
    comp.set_static_mesh(meshes[mesh])
    comp.set_material(0, palette[material])
    comp.set_collision_profile_name("BlockAll" if solid else "NoCollision")
    item.set_actor_scale3d(ue.Vector(*size))
    return item


def lettering(label, p, yaw, size):
    comp = actor(ue.TextRenderActor, label, p, yaw).text_render
    comp.set_text(label)
    comp.set_world_size(size * 100)
    comp.set_horizontal_alignment(ue.HorizTextAligment.EHTA_CENTER)


def local(x, y, yaw, p):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return x + p[0]*c - p[1]*s, y + p[0]*s + p[1]*c, p[2]


def faceted_mesh(name, triangles):
    """Scenery uses independent flat-shaded facets, with clockwise UE front faces."""
    path = KIT + "/SM_" + name
    if assets.does_asset_exist(path):
        return ue.load_asset(path)
    verts, normals, indices = [], [], []
    for face in triangles:
        a, b, c = [ue.Vector(*p) for p in face]
        normal = (c - a).cross(b - a).normal()
        i = len(verts)
        verts.extend([a, b, c])
        normals.extend([normal] * 3)
        indices.append(ue.IntVector(i, i+1, i+2))
    uvs = [ue.Vector2D(0, 0), ue.Vector2D(1, 0), ue.Vector2D(0, 1)] * len(indices)
    buffers = ue.GeometryScriptSimpleMeshBuffers(vertices=verts, normals=normals, uv0=uvs, triangles=indices)
    dynamic = ue.DynamicMesh()
    ue.GeometryScript_MeshEdits.append_buffers_to_mesh(dynamic, buffers)
    options = ue.GeometryScriptCreateNewStaticMeshAssetOptions(enable_collision=False)
    mesh, outcome = ue.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dynamic, path, options)
    if not mesh:
        raise RuntimeError(f"Could not build {name}: {outcome}")
    assets.save_loaded_asset(mesh, False)
    return mesh


def polar(radius, angle, z):
    return radius * math.cos(angle), radius * math.sin(angle), z


# Glacial escarpment beyond the station wall. The irregular ridgeline wraps the whole site.
group = "Ice shelf"
rng = random.Random(71)
rings = [[], [], []]
for i in range(80):
    a = math.tau * i / 80
    peak = 43 + 22*math.sin(5*a+.5) + 12*math.sin(11*a) + rng.uniform(-12, 14)
    rings[0].append(polar(135+rng.uniform(0, 10), a, -2))
    rings[1].append(polar(205+rng.uniform(-16, 16), a+.019, peak*.38))
    rings[2].append(polar(258+rng.uniform(-23, 23), a, peak))
faces = []
for near, far in zip(rings, rings[1:]):
    for i in range(80):
        j = (i+1) % 80
        faces.extend([(near[i], near[j], far[i]), (near[j], far[j], far[i])])
meshes["Ridge"] = faceted_mesh("IceShelf", faces)
block("Glacial escarpment", (0, 0, 0), (100, 100, 100), "Ice", mesh="Ridge", solid=False)
block("Pack ice beyond station", (0, 0, -1.1), (560, 560, 1), "Ice", solid=False)

group = "Perimeter"
block("Snow apron - 200 m", (0, 0, -.5), (200, 200, 1), "Snow")
for yaw in (0, 90, 180, 270):
    def edge(label, x, y, z, size, material):
        block(label, local(0, 0, yaw, (x, y, z)), size, material, yaw)
    edge("Perimeter retaining wall", 0, 99.5, 3.8, (200, 1, 7.6), "Cladding")
    edge("Snow coping", 0, 99.5, 7.65, (200, 1.2, .18), "Snow")
    for x in range(-90, 100, 15):
        edge("Wall buttress", x, 98.9, 3.8, (.5, .65, 7.6), "Deck")
    edge("Sealed outer gate", 0, 98.8, 2.7, (12, .6, 5.4), "Steel")
    for x in (-6.3, 6.3):
        edge("Gate guide", x, 98.4, 2.8, (.65, .8, 5.6), "Orange")


def building(title, x, y, yaw, length, width, height, door):
    """Through-building with two open ends and a straight ramp to the service roof."""
    global group
    group = title
    def place(label, p, size, mat, pitch=0, mesh="Cube", solid=True):
        return block(label, local(x, y, yaw, p), size, mat, yaw, pitch, mesh, solid)
    roof = height + .35
    place("Inset deck", (0, 0, .06), (length, width, .12), "Deck")
    place("Snow roof", (0, 0, height+.175), (length+.6, width+.5, .35), "Snow")
    for side in (-1, 1):
        # Sill and header frame a continuous clerestory broken by structural piers.
        place("Insulated sill wall", (0, side*width/2, 1.0), (length, .38, 2), "Cladding")
        place("Clerestory header", (0, side*width/2, height-.48), (length, .4, .96), "Deck")
        for post in range(7):
            px = (post/6-.5)*(length-.5)
            place("Frame", (px, side*width/2, height/2), (.32, .52, height), "Steel")
        wing = (width-door)/2
        for sign in (-1, 1):
            place("Gable panel", (side*length/2, sign*(width-wing)/2, height/2), (.4, wing, height), "Cladding")
            place("Portal jamb", (side*(length/2+.08), sign*(door/2+.1), 1.65), (.55, .25, 3.3), "Orange")
        place("Portal beam", (side*length/2, 0, (height+3.2)/2), (.5, door, height-3.2), "Steel")
        lettering(title.upper(), local(x, y, yaw, (side*(length/2+.27), 0, height-.76)),
                  yaw if side > 0 else yaw+180, .58)

    # The landing overlaps the roof edge. A 23-degree pitch admits both Guardians and Recast agents.
    top = length/2 - 4
    run = roof * 2.4
    pitch = math.degrees(math.atan2(roof, run))
    scale = math.hypot(roof, run)
    ry = width/2 + 1.7
    place("Exterior roof ramp", (top-run/2, ry, roof/2-.12), (scale+.24, 3.6, .24), "Deck", pitch)
    place("Roof access landing", (top+1.55, ry-.08, roof-.13), (3.4, 3.8, .26), "Deck")
    for end in (-1, 1):
        place("Ramp stripe", (top-run/2, ry+end*1.66, roof/2+.015), (scale, .12, .035), "Orange", pitch, solid=False)
    for end in (-1, 1):
        place("Roof windbreak", (end*(length/2-.3), 0, roof+.42), (.4, width-1, .84), "Ice")
    place("Roof windbreak", (0, -width/2+.2, roof+.42), (length-.6, .4, .84), "Ice")

    # Interior furniture sets up short sightlines around a clear central aisle.
    for side in (-1, 1):
        for px in (-length*.27, length*.19):
            py = side*(width/2-2.1)
            if title == "02 Barracks":
                for z in (.6, 1.65):
                    place("Bunk", (px, py, z), (2.45, 1.05, .25), "Ice")
                for dx in (-1.05, 1.05):
                    place("Bunk frame", (px+dx, py, 1.0), (.15, 1.05, 2.0), "Steel")
            elif title == "01 Signals":
                place("Radio console", (px, py, .58), (3.2, 1.15, 1.16), "Steel")
                place("Terminal", (px, py, 1.52), (2.6, .32, .72), "Ice")
            else:
                place("Service cabinet", (px, py, 1.15), (2.3, 1.4, 2.3), "Deck")
                place("Tool drawer", (px, py, 1.36), (2.35, 1.43, .14), "Orange", solid=False)
    for px in (-length*.27, length*.27):
        lamp = actor(ue.RectLight, "Interior strip", local(x, y, yaw, (px, 0, height-.27)), yaw, -90).light_component
        lamp.set_mobility(ue.ComponentMobility.MOVABLE)
        lamp.set_editor_property("intensity", 6500.)
        lamp.set_editor_property("attenuation_radius", 1450.)
        lamp.set_editor_property("source_width", 220.)
        lamp.set_editor_property("cast_shadows", False)


building("01 Signals", 39, -25, 0, 30, 17, 4.8, 4.8)
building("02 Barracks", 7, 43, -90, 29, 13, 4.0, 4.2)
building("03 Motor pool", -48, -17, 90, 35, 21, 5.8, 8.0)

# Offset triangular panels over a dark inner shell make the radome readable across the yard.
group = "01 Signals"
block("Antenna drum", (40, -26, 6.2), (9.2, 9.2, 2.1), "Steel", mesh="Cylinder")
block("Antenna service band", (40, -26, 6.88), (9.35, 9.35, .45), "Orange", mesh="Cylinder")
def dome(ring, sector):
    a = (sector + .5*(ring % 2))*math.tau/16
    slope = ring*math.pi/10
    return polar(4.65*math.cos(slope), a, 4.65*math.sin(slope))

panels = []
for row in range(5):
    for i in range(16):
        j = i + row % 2
        triangles = [(dome(row,i), dome(row+1,j), dome(row,i+1))]
        if row < 4:
            triangles.append((dome(row,i), dome(row+1,j-1), dome(row+1,j)))
        for tri in triangles:
            mid = [sum(v[k] for v in tri)/3 for k in range(3)]
            panels.append([tuple(.963*v[k] + .037*mid[k] for k in range(3)) for v in tri])
meshes["Panels"] = faceted_mesh("Radome", panels)
block("Radome panels", (40, -26, 7.18), (100, 100, 100), "Snow", mesh="Panels", solid=False)
block("Radome membrane", (40, -26, 7.18), (8.86, 8.86, 8.86), "Deck", mesh="Sphere")

group = "Apron"
block("Helipad", (0, -4, .045), (22, 22, .09), "Deck", mesh="Cylinder")
for x in (-2, 2):
    block("Landing H", (x, -4, .098), (.7, 7, .025), "Snow", solid=False)
block("Landing H", (0, -4, .098), (4.4, .7, .025), "Snow", solid=False)
for i in range(12):
    a = i*math.tau/12
    block("Apron edge marker", (9.6*math.cos(a), -4+9.6*math.sin(a), .1), (.22, 2.1, .025),
          "Orange", i*30, solid=False)

for x, y, yaw in ((-23, 19, 0), (57, 24, 90), (-51, 47, 0), (13, -58, 90), (65, -56, 0), (-67, -63, 0)):
    for dy in (-3.2, 3.2):
        p = local(x, y, yaw, (0, dy, 1.3))
        block("ISO stores", p, (11.8, 2.5, 2.6), "Cladding", yaw)
        block("Snow lid", (p[0], p[1], 2.68), (11.9, 2.6, .16), "Snow", yaw)
        for dx in (-5.5, 0, 5.5):
            block("Container rib", local(x, y, yaw, (dx, dy, 1.3)), (.18, 2.6, 2.62), "Deck", yaw)

group = "Fuel point"
for y in (-48, -59):
    block("Fuel tank", (-25, y, 2.4), (6.4, 6.4, 4.8), "Ice", mesh="Cylinder")
    block("Tank ID band", (-25, y, 3.15), (6.45, 6.45, .55), "Orange", mesh="Cylinder", solid=False)
    block("Snow cap", (-25, y, 4.85), (6.6, 6.6, .18), "Snow", mesh="Cylinder")

group = "Snow lanes"
for x, y, yaw in ((18, 10, 0), (-18, -9, 90), (33, 52, 90), (2, -36, 0),
                  (-65, 16, 0), (75, 0, 90), (-9, 68, 0), (-3, -79, 0)):
    block("Jersey barrier", (x, y, .7), (6.8, .95, 1.4), "Deck", yaw)
    block("Barrier cap", (x, y, 1.43), (6.8, 1.0, .11), "Snow", yaw)
    for dx in (-2.5, 2.5):
        block("Reflector band", local(x, y, yaw, (dx, 0, 1.1)), (.36, .99, .58), "Orange", yaw, solid=False)

group = "Ingress"
for x, y, kit in ((58, 9, "Mauler"), (-27, 35, "Rifleman"), (-8, -52, "Cleaver"),
                  (14, 74, "Marksman"), (-73, -12, "Scattergun"), (70, -45, "Rifleman"),
                  (-48, 69, "Mauler"), (-57, -71, "Cleaver")):
    entry = actor(ue.TPSurvivalIngress, kit + " ingress", (x, y, 1.08), math.degrees(math.atan2(-y, -x)))
    entry.set_editor_property("loadout", ue.load_asset("/Game/Enemies/RevenantHero/Loadouts/DA_" + kit))

group = "Station"
actor(ue.PlayerStart, "Flight line arrival", (0, 0, 1.1))
bounds = actor(ue.NavMeshBoundsVolume, "Station navigation", (0, 0, 5))
_, extent = bounds.get_actor_bounds(False)
if min(extent.x, extent.y, extent.z) <= 0:
    raise RuntimeError("Navigation volume has no brush")
bounds.set_actor_scale3d(ue.Vector(10030/extent.x, 10030/extent.y, 1450/extent.z))
sun = actor(ue.DirectionalLight, "Polar sun", (0, 0, 60), 55, -22).light_component
sun.set_mobility(ue.ComponentMobility.MOVABLE)
sun.set_editor_property("intensity", 26000.)
sun.set_editor_property("atmosphere_sun_light", True)
sun.set_editor_property("light_source_angle", 2.)
actor(ue.SkyAtmosphere, "Polar sky", (0, 0, 0))
sky = actor(ue.SkyLight, "Snow bounce", (0, 0, 4)).light_component
sky.set_mobility(ue.ComponentMobility.MOVABLE)
sky.set_editor_property("source_type", ue.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
sky.set_editor_property("cubemap", ue.load_asset("/Engine/EngineResources/GrayLightTextureCube"))
sky.set_editor_property("intensity", 1.2)
haze = actor(ue.ExponentialHeightFog, "Ice haze", (0, 0, 0)).component
haze.set_editor_property("fog_density", .018)
haze.set_editor_property("start_distance", 7600.)
eye = position((-56, -72, 34))
editor.set_level_viewport_camera_info(eye, ue.MathLibrary.find_look_at_rotation(eye, position((8, 0, 1))))
assert levels.save_current_level()
ue.log("Boreal Outpost saved")
