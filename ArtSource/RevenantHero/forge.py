"""Build the editable hero, its FBX exchange and game clips.

blender -b --python-exit-code 1 -P forge.py -- <directory produced by bake.py>
Append --motion-only to update performances on the existing hero scene.
"""
from pathlib import Path
import sys
import bpy
from mathutils import Matrix

sys.dont_write_bytecode=True
SOURCE=Path(__file__).resolve().parent
sys.path.insert(0,str(SOURCE))
from geometry import Geometry, SLOTS
from cranium import skull
from chassis import torso,limbs
from mantle import mantle
from equipment import equipment
from rig import make_rig,key_clip,clips
from performance import CLIPS

OUT=Path(sys.argv[sys.argv.index("--")+1]).resolve()
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.unit_settings.system="METRIC"
scene.unit_settings.scale_length=.01
scene.render.fps=30


def materials():
    result={}
    for name in SLOTS:
        mat=bpy.data.materials.new(name)
        result[name]=mat
        mat.use_nodes=True
        nt=mat.node_tree
        shader=nt.nodes.get("Principled BSDF")
        if name=="Lens":
            shader.inputs["Base Color"].default_value=(.32,.003,.001,1)
            shader.inputs["Emission Color"].default_value=(1,.004,.0015,1)
            shader.inputs["Emission Strength"].default_value=4.5
            shader.inputs["Roughness"].default_value=.17
            continue
        cloth=name in ("Mantle","Drapery")
        atlas={"RevenantPlates":"RevenantPlates","Drapery":"Linen"}.get(name,"Foundry")
        for suffix in ("Base","Normal","ORM"):
            tex=nt.nodes.new("ShaderNodeTexImage")
            tex.image=bpy.data.images.load(str(OUT/f"T_{atlas}_{suffix}.png"),check_existing=True)
            if suffix=="Base":nt.links.new(tex.outputs["Color"],shader.inputs["Base Color"])
            else:
                tex.image.colorspace_settings.name="Non-Color"
                if suffix=="Normal":
                    node=nt.nodes.new("ShaderNodeNormalMap")
                    node.inputs["Strength"].default_value=.80
                    nt.links.new(tex.outputs["Color"],node.inputs["Color"])
                    nt.links.new(node.outputs["Normal"],shader.inputs["Normal"])
                elif not cloth:
                    channels=nt.nodes.new("ShaderNodeSeparateColor")
                    nt.links.new(tex.outputs["Color"],channels.inputs["Color"])
                    nt.links.new(channels.outputs["Green"],shader.inputs["Roughness"])
                    nt.links.new(channels.outputs["Blue"],shader.inputs["Metallic"])
        if cloth:
            shader.inputs["Roughness"].default_value=.94
            shader.inputs["Sheen Weight"].default_value=.27
    return result


def export(path,objects,animation=False):
    path.parent.mkdir(parents=True,exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objects:o.select_set(True)
    bpy.context.view_layer.objects.active=rig
    bpy.ops.export_scene.fbx(filepath=str(path),use_selection=True,add_leaf_bones=False,
        bake_anim=animation,bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,
        bake_anim_simplify_factor=0.,axis_forward="-Y",axis_up="Z",mesh_smooth_type="FACE",path_mode="STRIP")


if "--motion-only" in sys.argv:
    master = SOURCE/"RevenantHero.blend"
    bpy.ops.wm.open_mainfile(filepath=str(master))
    scene = bpy.context.scene
    rig = bpy.data.objects["Armature"]
    for name, frames in CLIPS.items():
        previous = bpy.data.actions.get("AH_"+name)
        if previous:
            bpy.data.actions.remove(previous)
        key_clip(rig, name, frames)
        rig.animation_data.action.use_fake_user = True
        export(OUT/("AH_"+name+".fbx"), [rig], True)
    rig.animation_data_clear()
    for bone in rig.pose.bones:
        bone.matrix_basis = Matrix.Identity(4)
    scene.frame_set(0)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(master), compress=True)
    sys.exit(0)

mats=materials()
rig=make_rig()
g=Geometry()
skull(g)
torso(g)
limbs(g)
# Fit the physics asset to metal body parts before adding the non-blocking fabric.
proxy=g.finish("SK_RevenantHero",rig,mats)
export(OUT/"PhysicsSource/SK_RevenantHero.fbx",[rig,proxy])
bpy.data.objects.remove(proxy,do_unlink=True)
mantle(g)
body=g.finish("SK_RevenantHero",rig,mats)
export(OUT/"SK_RevenantHero.fbx",[rig,body])
print("Hero body:",len(body.data.vertices),"vertices;",sum(len(p.vertices)-2 for p in body.data.polygons),"triangles")
kits=[]
for role in ("Cleaver","Mauler","Scattergun","Rifleman","Marksman"):
    geo=Geometry()
    equipment(geo,role)
    kit=geo.finish("SK_Kit_"+role,rig,mats)
    export(OUT/(kit.name+".fbx"),[rig,kit])
    kits.append(kit)
for name,frames in clips.items():
    key_clip(rig,name,frames)
    rig.animation_data.action.use_fake_user=True
    export(OUT/("AH_"+name+".fbx"),[rig],True)
rig.animation_data_clear()
for p in rig.pose.bones:p.matrix_basis=Matrix.Identity(4)
for kit in kits:
    kit.hide_set(True)
    kit.hide_render=True
scene.frame_set(0)
bpy.ops.object.select_all(action="DESELECT")
body.select_set(True)
bpy.context.view_layer.objects.active=body
for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type=="VIEW_3D":
            from mathutils import Vector
            view=area.spaces.active
            view.region_3d.view_distance=321
            view.region_3d.view_location=(0,0,102)
            view.region_3d.view_rotation=Vector((-66,270,-12)).to_track_quat("-Z","Y")
            view.clip_end=10000
            view.shading.color_type="TEXTURE"
            view.overlay.show_overlays=False
bpy.ops.file.pack_all()
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(SOURCE/"RevenantHero.blend"),compress=True)
