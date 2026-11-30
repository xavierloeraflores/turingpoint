"""Build both benchmark libraries in Blender. Coordinates are in metres."""
import runpy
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
(OUT/"library.json").write_text(json.dumps(dict(materials=specs),indent=2))

runpy.run_path(str(ROOT/"ContinuityVault/desert_exchange.py"),run_name="__main__")
