"""Import the authored desert kit and rebuild the existing first-person review map."""
from collections import defaultdict
import json
from pathlib import Path
import sys

import unreal as ue

root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0,str(root/"Tools/Art"))
from benchmark_assets import assets, import_asset, import_textures, new_material

exchange = root/"Saved/ArtExchange/DC07"
library = json.loads((exchange/"scene.json").read_text())
vault = "/Game/Benchmarks/ContinuityVault"
kit = vault+"/DC07"
surface_folder = kit+"/Surfaces"
map_path = vault+"/ContinuityVault"
levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
ue.load_module("StaticMeshEditor")
meshes = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem) or ue.get_default_object(ue.StaticMeshEditorSubsystem)


def import_models():
    textures = import_textures(sorted(exchange.glob("*.png")),surface_folder)
    textures["BasinDaylight"] = import_asset(exchange/"BasinDaylight.hdr",surface_folder)
    materials = {}
    for name,spec in library["materials"].items():
        # UE surface luminance is in cd/m². Keep diodes visible in the daylight exposure.
        if spec["glow"]:
            spec = dict(spec,glow=spec["glow"]*900)
        materials[name] = new_material(name,spec,textures,surface_folder,instanced=True)
    options = ue.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
    options.import_mesh,options.import_materials,options.import_textures = True,False,False
    options.reset_to_fbx_on_material_conflict = True
    data = options.static_mesh_import_data
    data.combine_meshes,data.auto_generate_collision = True,False
    data.reorder_material_to_fbx_order = True
    data.generate_lightmap_u_vs = False
    data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    for name,spec in library["models"].items():
        mesh = import_asset(exchange/(name+".fbx"),kit,options)
        for i,slot in enumerate(mesh.static_materials):
            mesh.set_material(i,materials[str(slot.material_slot_name)])
        if spec["collision"]=="complex":
            mesh.get_editor_property("body_setup").set_editor_property(
                "collision_trace_flag",ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        elif spec["collision"]=="simple" and meshes.get_convex_collision_count(mesh)==0:
            raise RuntimeError("FBX collision hull missing for "+name)
        elif spec["collision"]=="simple":
            mesh.get_editor_property("body_setup").set_editor_property(
                "collision_trace_flag",ue.CollisionTraceFlag.CTF_USE_DEFAULT)
        nanite = meshes.get_nanite_settings(mesh)
        nanite.enabled = spec["nanite"]
        meshes.set_nanite_settings(mesh,nanite,True)
        if spec["cull"] and not spec["nanite"]:
            lods = ue.StaticMeshReductionOptions()
            lods.reduction_settings = [ue.StaticMeshReductionSettings(p,s) for p,s in
                                       ((1.,1.),(.52,.12),(.22,.037))]
            lods.auto_compute_lod_screen_size = False
            meshes.set_lods(mesh,lods)
        assets.save_loaded_asset(mesh,False)


def position(xyz):
    x,y,z = xyz
    return ue.Vector(x*100,-y*100,z*100)


def rotation(item):
    roll,pitch = item.get("tilt",(0,0))
    return ue.Rotator(roll=roll,pitch=-pitch,yaw=-item["yaw"])


def spawn(cls,label,pos=ue.Vector(),rot=ue.Rotator()):
    actor = actors.spawn_actor_from_class(cls,pos,rot)
    if not actor:
        raise RuntimeError("Spawn failed for "+label)
    actor.tags = ["BenchmarkGenerated"]
    actor.set_actor_label(label)
    return actor


def set_up_level():
    if not levels.load_level(map_path):
        raise RuntimeError("Could not load "+map_path)
    for old in actors.get_all_level_actors():
        if old.actor_has_tag("BenchmarkGenerated"):
            actors.destroy_actor(old)
    walkthrough = ue.load_class(None,"/Game/FirstPerson/Blueprints/BP_FirstPersonGameMode.BP_FirstPersonGameMode_C")
    editor.get_editor_world().get_world_settings().set_editor_property("default_game_mode",walkthrough)
    instances = ue.load_class(None,"/Script/turingpoint.TPBenchmarkInstances")
    grouped = defaultdict(list)
    for entry in library["placements"]:
        name = entry["mesh"]
        blocks = library["models"][name]["collision"]!="none"
        if name.startswith(("SM_Slab","SM_Talus")) and entry["scale"][0]<.46:
            blocks = False
        grouped[(name,blocks)].append(entry)
    for (name,blocks),entries in grouped.items():
        mesh = assets.load_asset(kit+"/"+name)
        if not mesh:
            raise RuntimeError("Missing placed mesh "+name)
        if len(entries)==1:
            item = entries[0]
            actor = spawn(ue.StaticMeshActor,name[3:],position(item["pos"]),rotation(item))
            actor.set_actor_scale3d(ue.Vector(*item["scale"]))
            comp = actor.static_mesh_component
        else:
            actor = spawn(instances,name[3:])
            comp = actor.get_component_by_class(ue.HierarchicalInstancedStaticMeshComponent)
        comp.set_static_mesh(mesh)
        if name=="SM_BasinSky":
            comp.set_cast_shadow(False)
            comp.set_editor_property("affect_distance_field_lighting",False)
            comp.set_editor_property("visible_in_ray_tracing",False)
            comp.set_editor_property("use_as_occluder",False)
        comp.set_collision_profile_name("BlockAll" if blocks else "NoCollision")
        if len(entries)>1:
            transforms = [ue.Transform(position(e["pos"]),rotation(e),ue.Vector(*e["scale"]))
                          for e in entries]
            comp.add_instances(transforms,False,False)
            distance = library["models"][name]["cull"]*100
            if distance:
                comp.set_cull_distances(int(distance*.85),distance)
    sun = spawn(ue.DirectionalLight,"Late afternoon sun",ue.Vector(0,0,6000),ue.Rotator(pitch=-32,yaw=-126))
    comp = sun.light_component
    comp.set_mobility(ue.ComponentMobility.MOVABLE)
    comp.set_editor_property("intensity",38000)
    comp.set_editor_property("atmosphere_sun_light",True)
    comp.set_editor_property("light_source_angle",.65)
    comp.set_editor_property("use_temperature",True)
    comp.set_editor_property("temperature",5650)
    spawn(ue.SkyAtmosphere,"Desert atmosphere")
    sky = spawn(ue.SkyLight,"Basin skylight",ue.Vector(0,0,50))
    sky.light_component.set_mobility(ue.ComponentMobility.MOVABLE)
    sky.light_component.set_editor_property("real_time_capture",False)
    sky.light_component.set_editor_property("source_type",ue.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
    sky.light_component.set_editor_property("cubemap",assets.load_asset(surface_folder+"/BasinDaylight"))
    sky.light_component.set_editor_property("intensity",1.0)
    haze = spawn(ue.ExponentialHeightFog,"Mineral dust").component
    haze.set_editor_property("fog_density",.015)
    haze.set_editor_property("fog_height_falloff",.18)
    haze.set_editor_property("start_distance",2800.)
    for i,(x,y,z) in enumerate(((-3.2,2.8,4.40),(.4,4.15,4.40),(4.65,2.44,4.40),(6.8,7.4,4.40))):
        light = spawn(ue.RectLight,"Reserve circuit %02d"%(i+1),position((x,y,z)),ue.Rotator(pitch=-82,yaw=80))
        comp = light.light_component
        comp.set_mobility(ue.ComponentMobility.MOVABLE)
        comp.set_editor_property("intensity_units",ue.LightUnits.LUMENS)
        comp.set_editor_property("intensity",5400)
        comp.set_editor_property("source_width",143)
        comp.set_editor_property("source_height",21)
        comp.set_editor_property("attenuation_radius",590)
        comp.set_editor_property("cast_shadows",False)
        comp.set_light_color(ue.LinearColor(.65,.81,1,1))
    # Broad, cool bounce through the opening exposes the surviving rack faces.
    entry = position((.2,-.65,3.56))
    facing = ue.MathLibrary.find_look_at_rotation(entry,position((1.1,4.1,1.45)))
    bounce = spawn(ue.RectLight,"Open sky through damaged wall",entry,facing).light_component
    bounce.set_mobility(ue.ComponentMobility.MOVABLE)
    bounce.set_editor_property("intensity_units",ue.LightUnits.LUMENS)
    bounce.set_editor_property("intensity",115000)
    bounce.set_editor_property("source_width",790)
    bounce.set_editor_property("source_height",300)
    bounce.set_editor_property("attenuation_radius",1120)
    bounce.set_editor_property("cast_shadows",False)
    bounce.set_light_color(ue.LinearColor(.54,.74,1.,1))
    eye = position(library["eye"])
    heading = ue.MathLibrary.find_look_at_rotation(eye,position(library["target"]))
    volume = spawn(ue.PostProcessVolume,"Service yard daylight exposure")
    volume.set_editor_property("unbound",True)
    settings = volume.get_editor_property("settings")
    for prop,value in (("auto_exposure_min_brightness",9.3),("auto_exposure_max_brightness",12.3),
                       ("auto_exposure_bias",.0),("bloom_intensity",.24)):
        settings.set_editor_property("override_"+prop,True)
        settings.set_editor_property(prop,value)
    volume.set_editor_property("settings",settings)
    spawn(ue.PlayerStart,"Yard arrival",ue.Vector(eye.x,eye.y,111),heading)
    cam = spawn(ue.CameraActor,"Vault review camera",eye,heading)
    cam.camera_component.set_field_of_view(78)
    cam.set_editor_property("auto_activate_for_player",ue.AutoReceiveInput.DISABLED)
    editor.set_level_viewport_camera_info(eye,heading)
    if not levels.save_current_level():
        raise RuntimeError("Could not save "+map_path)
    ue.log(f"DC-07 saved: {len(library['models'])} models, {len(library['placements'])} placements.")


if "-TPBenchmarkLayoutOnly" not in ue.SystemLibrary.get_command_line().split():
    import_models()
set_up_level()
