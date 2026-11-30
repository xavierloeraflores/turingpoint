"""Blender background authoring script. Coordinates are metres, +X along the corridor."""
import bpy
import bmesh
import json
import math
import random
from mathutils import Vector
from pathlib import Path

ROOT = Path(__file__).resolve().parent
OUT = ROOT.parents[1] / "Saved" / "ArtExchange"
OUT.mkdir(parents=True, exist_ok=True)
random.seed(2050)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
palette = {}
specs = {}
modules = {}
placements = []
parts = []
surface_scale = 1.1


def material(name, family, rgb, rough=.5, metallic=0, glow=0):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*rgb, 1)
    mat.use_nodes = True
    tree = mat.node_tree
    shader = tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*rgb, 1)
    shader.inputs["Roughness"].default_value = rough
    shader.inputs["Metallic"].default_value = metallic
    if glow:
        shader.inputs["Emission Color"].default_value = (*rgb, 1)
        shader.inputs["Emission Strength"].default_value = glow
    if family:
        def sample(suffix, color):
            node = tree.nodes.new("ShaderNodeTexImage")
            node.image = bpy.data.images.load(str(ROOT / "Surfaces" / (family + suffix + ".png")), check_existing=True)
            if not color:
                node.image.colorspace_settings.name = "Non-Color"
            return node.outputs[0]
        multiply = tree.nodes.new("ShaderNodeMixRGB")
        multiply.blend_type = "MULTIPLY"
        multiply.inputs[0].default_value = 1
        multiply.inputs[1].default_value = (*rgb, 1)
        tree.links.new(sample("_Base", True), multiply.inputs[2])
        tree.links.new(multiply.outputs[0], shader.inputs["Base Color"])
        normal = tree.nodes.new("ShaderNodeNormalMap")
        normal.inputs["Strength"].default_value = .5
        tree.links.new(sample("_Normal", False), normal.inputs[1])
        tree.links.new(normal.outputs[0], shader.inputs["Normal"])
        channels = tree.nodes.new("ShaderNodeSeparateColor")
        tree.links.new(sample("_ORM", False), channels.inputs[0])
        tree.links.new(channels.outputs["Green"], shader.inputs["Roughness"])
        tree.links.new(channels.outputs["Blue"], shader.inputs["Metallic"])
    palette[name] = mat
    specs[name] = dict(family=family, color=rgb, rough=rough, metal=metallic, glow=glow)


material("Cast", "Aggregate", (.29, .31, .30))
material("Basalt", "Aggregate", (.095, .112, .12))
material("Bone", "Enamel", (.64, .65, .54))
material("Teal", "Enamel", (.046, .23, .23))
material("Signal", "Enamel", (.78, .235, .033))
material("Graphite", "Alloy", (.065, .082, .087))
material("Steel", "Alloy", (.43, .48, .5))
material("Copper", "Alloy", (.53, .205, .074))
material("Boot", "", (.029, .034, .031), .82)
material("Glass", "", (.026, .080, .084), .14, .48)
material("Glyph", "", (.80, .81, .69), .55)
material("Ice", "", (.28, .89, .98), .22, .1, 4)
material("Amber", "", (1, .32, .043), .25, .05, 3)


def finish(obj, mat, bevel=0):
    obj.data.materials.append(palette[mat])
    if bevel:
        mod = obj.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, 3
        mod.harden_normals = True
        n = obj.modifiers.new("Face normals", "WEIGHTED_NORMAL")
        n.keep_sharp = True
    parts.append(obj)
    return obj


def box(name, pos, size, mat, radius=.012, angle=0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=pos)
    obj = bpy.context.object
    obj.name, obj.dimensions = name, size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.rotation_euler.z = angle
    return finish(obj, mat, min(radius, min(size) * .4))


def rod(name, a, b, r, mat, sides=16):
    a, b = Vector(a), Vector(b)
    bpy.ops.mesh.primitive_cylinder_add(vertices=sides, radius=r, depth=(b-a).length, location=(a+b)/2)
    obj = bpy.context.object
    obj.name = name
    obj.rotation_euler = (b-a).to_track_quat("Z", "Y").to_euler()
    for poly in obj.data.polygons:
        poly.use_smooth = len(poly.vertices) == 4
    return finish(obj, mat, min(.005, r * .10))


def cable(name, points, r, mat):
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions = "3D"
    curve.resolution_u = 8
    curve.bevel_depth, curve.bevel_resolution = r, 3
    spline = curve.splines.new("BEZIER")
    spline.bezier_points.add(len(points)-1)
    for p, xyz in zip(spline.bezier_points, points):
        p.co = xyz
        p.handle_left_type = p.handle_right_type = "AUTO"
    obj = bpy.data.objects.new(name, curve)
    scene.collection.objects.link(obj)
    return finish(obj, mat)


def profile(name, outline, width, mat, bevel, y=0):
    # Extruded silhouette with an actual changing cross section.
    verts = [(x, y + side*width/2, z) for side in (-1, 1) for x, z in outline]
    n = len(outline)
    faces = [tuple(range(n)), tuple(reversed(range(n, 2*n)))]
    faces += [(i, n+i, n+(i+1)%n, (i+1)%n) for i in range(n)]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(obj)
    return finish(obj, mat, bevel)


def marking(name, string, pos, size, mat="Glyph", side=False):
    bpy.ops.object.text_add(location=pos)
    obj = bpy.context.object
    obj.name = name
    obj.data.body, obj.data.size = string, size
    obj.data.extrude = min(.00025, size*.005)
    # Text faces -Y (rack/service face), or -X (bay door).
    obj.rotation_euler = (math.pi/2, 0, -math.pi/2 if side else 0)
    return finish(obj, mat)


def close_module(name):
    # Freeze authoring modifiers, material slots and metre-scaled planar UVs.
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    baked = []
    for src in parts:
        evaluated = src.evaluated_get(deps)
        mesh = bpy.data.meshes.new_from_object(evaluated, depsgraph=deps)
        mesh.transform(src.matrix_world)
        # Bevel intersections and extruded lettering can leave zero-area faces.
        cleaned = bmesh.new()
        cleaned.from_mesh(mesh)
        bmesh.ops.dissolve_degenerate(cleaned, dist=.000001, edges=list(cleaned.edges))
        cleaned.to_mesh(mesh)
        cleaned.free()
        mesh.update()
        uv = mesh.uv_layers.active or mesh.uv_layers.new(name="Surface")
        # Blender joins UV channels by name. All parts must share UV0 in the FBX.
        uv.name = "Surface"
        for poly in mesh.polygons:
            axis = max(range(3), key=lambda a: abs(poly.normal[a]))
            axes = ((1, 2), (0, 2), (0, 1))[axis]
            for i in poly.loop_indices:
                p = mesh.vertices[mesh.loops[i].vertex_index].co
                uv.data[i].uv = (p[axes[0]]*surface_scale, p[axes[1]]*surface_scale)
        obj = bpy.data.objects.new("Surface", mesh)
        scene.collection.objects.link(obj)
        baked.append(obj)
        bpy.data.objects.remove(src, do_unlink=True)
    parts.clear()
    bpy.ops.object.select_all(action="DESELECT")
    for obj in baked:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = baked[0]
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = obj.data.name = name
    bpy.ops.export_scene.fbx(filepath=str(OUT/(name+".fbx")), use_selection=True, object_types={"MESH"},
                            axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE", add_leaf_bones=False)
    modules[name] = obj.data
    obj.data.use_fake_user = True
    bpy.data.objects.remove(obj, do_unlink=True)


def instance(mesh, pos, angle=0):
    obj = bpy.data.objects.new(mesh, modules[mesh])
    scene.collection.objects.link(obj)
    obj.location, obj.rotation_euler.z = pos, math.radians(angle)
    placements.append(dict(mesh=mesh, pos=pos, angle=angle))


# Municipal exchange: matched equipment bays inside precast flood defences.
box("Precast spine", (0,.15,1.7), (2.38,.30,3.4), "Cast", .016)
box("Damp base course", (0,-.021,.19), (2.38,.04,.38), "Basalt")
for x in (-.99, .99):
    for z in (.67, 2.79):
        rod("Recessed form tie", (x,-.014,z), (x,.002,z), .023, "Basalt")
box("Service datum", (0,-.011,2.51), (2.38,.015,.048), "Teal")
close_module("SM_PrecastBay")

box("Raised service tile", (0,0,-.08), (2.385,1.59,.16), "Basalt")
for x in (-1.09,1.09):
    for y in (-.70,.70):
        rod("Flush lifting socket", (x,y,-.001),(x,y,.002),.021,"Graphite")
close_module("SM_AccessFloor")

box("Cabinet shell", (0,0,1.03), (.86,.72,2.06), "Bone", .042)
box("Isolation foot", (0,0,.09), (.95,.79,.18), "Boot")
box("Front seal", (0,-.37,1.06), (.79,.065,1.84), "Graphite", .024)
for i in range(10):
    z = .34+i*.147
    box("Hot swap cartridge", (0,-.416,z), (.69,.104,.119), "Teal", .011)
    for j in range(7):
        box("Recessed air inlet", (-.253+j*.063,-.472,z), (.041,.009,.052), "Boot", .004)
    box("Latch", (.268,-.478,z), (.10,.022,.038), "Steel", .004)
    box("Status diode", (.318,-.478,z+.036), (.022,.006,.011), "Ice" if i%4 else "Amber")
box("Service header", (0,-.417,1.88), (.71,.08,.19), "Bone")
marking("Panel identification", "CONTINUITY   /   ARRAY", (-.30,-.46,1.875), .045, "Graphite")
for x in (-.39,.39):
    rod("Face rail", (x,-.41,.19),(x,-.41,1.92), .018,"Steel")
    for z in (.23, 1.78):
        rod("Captive fastener",(x,-.434,z),(x,-.415,z),.017,"Graphite",6)
close_module("SM_ContinuityRack")

box("Main air trunk", (0,0,0), (2.38,.46,.31), "Steel", .042)
for x in (-1.11,1.11):
    box("Flange", (x,0,0), (.046,.50,.35), "Graphite", .018)
    rod("Hanger", (x,0,.16), (x,0,.53), .019,"Graphite")
for y, r, mat in [(.44,.072,"Teal"),(.65,.058,"Copper")]:
    rod("Jacketed return",(-1.20,y,-.04),(1.20,y,-.04),r,mat)
    rod("Coupler",(.88,y,-.04),(.97,y,-.04),r+.016,"Steel")
box("Task light hood", (0,-.34,-.16), (1.58,.17,.15), "Graphite")
box("Frosted diffuser", (0,-.34,-.244), (1.48,.131,.033), "Ice")
close_module("SM_UtilitySpine")

box("Airlock frame", (0,0,1.64), (.46,3.04,3.28), "Teal", .09)
box("Pressure gasket", (-.247,0,1.43), (.09,2.42,2.85), "Graphite", .08)
for side in (-1,1):
    box("Pressure leaf", (-.31,side*.594,1.42), (.102,1.15,2.72), "Bone", .04)
    box("Kick guard", (-.37,side*.596,.33), (.04,1.12,.49), "Steel", .008)
    box("Reinforced view port", (-.374,side*.58,1.83), (.045,.77,.42), "Graphite", .035)
    box("Wired glass", (-.404,side*.58,1.83), (.02,.68,.34), "Glass")
box("Transom sign", (-.275,0,3.01), (.080,2.54,.32), "Graphite")
marking("Vault designation","07   /   CONTINUITY",(-.321,1.07,2.947),.19,side=True)
box("Call plate",(-.26,-1.38,1.29),(.09,.17,.33),"Graphite")
box("Call indicator",(-.315,-1.38,1.33),(.024,.11,.083),"Amber")
close_module("SM_PressureDoor")

box("Equipment foundation", (0,0,.12),(1.12,.52,.24),"Basalt",.04)
box("Utility pedestal", (0,0,.84),(.89,.38,1.45),"Signal",.065)
box("Recessed breaker surround",(0,-.213,.94),(.69,.07,1.06),"Graphite",.027)
box("Service access panel",(0,-.26,.82),(.58,.035,.66),"Bone")
marking("Registry","AUX 7",(-.23,-.286,1.017),.095,"Graphite")
for x in (-.17,0,.17):
    rod("Cable gland",(x,0,1.54),(x,0,1.65),.049,"Boot")
    cable("Service loop",[(x,0,1.65),(x+.04,.12,1.82),(x+.19,.23,1.63),(x+.22,.25,.40)],.019,"Boot")
close_module("SM_TransferPedestal")

box("Plenum soffit", (0,0,.09),(2.391,6.52,.18),"Basalt",.013)
for y in (-2.2,0,2.2):
    box("Acoustic liner", (0,y,-.035),(2.20,1.98,.07),"Graphite")
box("Precast roof rib",(-1.13,0,-.07),(.13,6.50,.14),"Cast",.025)
close_module("SM_Plenum")

box("Stove enamel wayfinding", (0,0,0),(2.05,.042,.77),"Teal",.035)
box("Signal tab",(-.89,-.025,0),(.15,.01,.64),"Signal")
marking("Facility name","FLOOD CONTROL",(-.72,-.027,.08),.170)
marking("Power authority","MUNICIPAL POWER AUTHORITY",(-.71,-.027,-.069),.067)
marking("Last human inspection","LOWER EXCHANGE     /     11.04.2050",(-.71,-.027,-.19),.044)
close_module("SM_FloodDistrictSign")

for i in range(4):
    z = .4+i*.145
    rod("Distribution main",(-1.2,0,z),(1.2,0,z),.045,"Copper" if i==2 else "Graphite")
    for x in (-.84,.84):
        rod("Service collar",(x-.027,0,z),(x+.027,0,z),.056,"Steel")
for x in (-.86,.86):
    box("Pipe support",(x,.07,.63),(.074,.16,.62),"Graphite")
close_module("SM_FloodMains")

for i in range(7):
    x = -7.2 + i*2.4
    for j in range(4):
        instance("SM_AccessFloor",(x,(j-1.5)*1.6,0))
    instance("SM_PrecastBay",(x,3.12,0))
    instance("SM_PrecastBay",(x,-3.12,0),180)
    instance("SM_Plenum",(x,0,3.40))
    instance("SM_UtilitySpine",(x,1.24,2.87))
    instance("SM_FloodMains",(x,-2.99,0),180)
    if i in (1,2,3,4,5):
        for d in (-.53,.53):
            instance("SM_ContinuityRack",(x+d,2.48,0))
    if i in (2,4,5):
        instance("SM_TransferPedestal",(x,-2.72,0),180)
instance("SM_PressureDoor",(8.13,0,0))
instance("SM_PrecastBay",(8.1,2.65,0),-90)
instance("SM_PrecastBay",(8.1,-2.65,0),-90)
instance("SM_FloodDistrictSign",(-1.3,-3.04,2.05),180)


def light(name,pos,energy,color,size,at):
    data = bpy.data.lights.new(name,"AREA")
    obj = bpy.data.objects.new(name,data)
    scene.collection.objects.link(obj)
    obj.location = pos
    obj.rotation_euler = (Vector(at)-obj.location).to_track_quat("-Z","Y").to_euler()
    data.energy, data.color, data.shape, data.size = energy,color,"DISK",size


def review(name, camera, target, lens, ambient):
    data = bpy.data.cameras.new(name)
    cam = bpy.data.objects.new(name,data)
    scene.collection.objects.link(cam)
    cam.location = camera
    cam.rotation_euler = (Vector(target)-cam.location).to_track_quat("-Z","Y").to_euler()
    scene.camera, data.lens = cam,lens
    scene.world = bpy.data.worlds.new(name+" ambient")
    scene.world.color = ambient
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 16
    scene.cycles.use_denoising = True
    scene.render.resolution_x, scene.render.resolution_y, scene.render.resolution_percentage = 1440, 900, 100
    scene.view_settings.view_transform = "AgX"
    folder = ROOT/name
    folder.mkdir(exist_ok=True)
    bpy.ops.file.make_paths_relative()
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(folder/(name+".blend")), compress=True)
    scene.render.filepath = str(folder/(name+".jpg"))
    scene.render.image_settings.file_format = "JPEG"
    bpy.ops.render.render(write_still=True)


for x in (-5,0,5):
    light("Overhead strip",(x,.8,2.68),150,(.72,.92,1),2.0,(x,-.15,0))
light("Service light",(5,-2.2,2.5),195,(1,.48,.24),2,(7,0,1))
light("Portal spill",(-7,-.5,3.0),350,(.61,.78,1),4,(-1,1.5,1))
review("ContinuityVault",(-7.85,-1.91,1.57),(5.5,1.03,1.33),25,(.14,.17,.20))
for obj in list(scene.objects):
    bpy.data.objects.remove(obj, do_unlink=True)

# Arc Lance: a sealed induction yoke around a luminous ceramic field core.
surface_scale = 5.5
outline = [(-.244,.069),(-.208,.025),(.079,.030),(.159,.066),(.221,.101),
           (.231,.17),(.177,.212),(-.125,.211),(-.218,.172)]
profile("Cast drive enclosure",outline,.102,"Graphite",.013)
for side in (-1,1):
    profile("Enamel service panel",[(-.204,.093),(-.159,.064),(.066,.066),(.142,.098),
             (.154,.150),(.116,.184),(-.121,.185),(-.192,.155)],.012,"Bone",.005,side*.053)
    profile("Induction bridge",[(.129,.115),(.186,.088),(.397,.106),(.472,.135),(.468,.169),
             (.406,.162),(.243,.149),(.166,.17)],.026,"Teal",.006,side*.046)
    for x in (-.161,-.046,.108):
        for z in (.095,.158):
            rod("Panel key",(x,side*.058,z),(x,side*.066,z),.006,"Steel",8)
    for i in range(7):
        box("Thermal vents",(-.099+i*.021,side*.062,.115),(.013,.004,.030),"Boot",.003)
profile("Counterweighted tail",[(-.283,.077),(-.243,.066),(-.201,.093),(-.202,.153),
         (-.241,.177),(-.284,.159)],.085,"Boot",.012)
profile("Isolation handle",[(-.116,-.117),(-.072,-.117),(-.012,.053),(-.067,.066)],
        .052,"Graphite",.009)
for i in range(6):
    z = -.095+i*.020
    box("Overmould rib",(-.086+i*.006,0,z),(.055,.062,.012),"Boot",.004)
profile("Ceramic saddle",[(.105,.08),(.128,.046),(.21,.057),(.242,.08),(.235,.11)],
        .075,"Signal",.007)
rod("Sealed induction core",(.206,0,.134),(.429,0,.134),.025,"Ice",40)
for i in range(12):
    x = .215+i*.016
    rod("Field windings",(x,0,.134),(x+.006,0,.134),.035,"Copper",40)
for y in (-.038,.038):
    cable("Protected return lead",[(-.191,y,.176),(-.166,y,.217),(-.04,y,.232),(.076,y,.214),
          (.115,y,.191)],.008,"Boot")
box("Optical readout",(.019,0,.224),(.116,.062,.027),"Teal",.005)
box("Status glass",(.012,0,.241),(.084,.045,.008),"Glass",.004)
for i in range(4):
    box("Charge indicator",(-.011+i*.014,0,.247),(.008,.022,.003),"Ice",.001)
marking("Model plate","MCA   /   A-07",(-.157,-.064,.139),.012,"Graphite")
marking("Service code","FIELD TRANSFER",(-.149,-.064,.077),.0075,"Graphite")
close_module("SM_ArcLance")
instance("SM_ArcLance",(0,0,0))
light("Softbox",(.05,-.43,.63),14,(.87,.94,1),.72,(.05,0,.1))
light("Copper edge",(.47,.22,.33),10,(1,.53,.24),.4,(.14,0,.12))
light("Rear bounce",(-.29,.22,.08),5,(.43,.79,1),.45,(-.1,0,.1))
review("ArcLance",(.55,-1.47,.59),(.093,0,.072),59,(.085,.111,.133))
(OUT/"library.json").write_text(json.dumps(dict(materials=specs,placements=placements[:-1]),indent=2))
