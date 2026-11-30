"""Import the Blender exchange and assemble the isolated visual review map in UE 5."""
import json
from pathlib import Path
import unreal as ue

root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
exchange = root / "Saved/ArtExchange"
source = root / "Art/Source"
library = json.loads((exchange / "library.json").read_text())
base = "/Game/Benchmarks"
shared, vault, lance = (base + p for p in ("/Surfaces", "/ContinuityVault", "/ArcLance"))
assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
ue.load_module("StaticMeshEditor")
meshes = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem) or ue.get_default_object(ue.StaticMeshEditorSubsystem)
tools = ue.AssetToolsHelpers.get_asset_tools()
mel = ue.MaterialEditingLibrary


def import_asset(file, folder, options=None):
    task = ue.AssetImportTask()
    task.filename, task.destination_path = str(file), folder
    task.automated, task.replace_existing, task.save = True, True, True
    if options:
        task.options = options
    tools.import_asset_tasks([task])
    asset = assets.load_asset(folder + "/" + file.stem)
    if not asset:
        raise RuntimeError("Failed to import " + str(file))
    return asset


def graph_nodes(mat):
    # Some graphs are already referenced by the native weapon defaults when the editor opens.
    existing = {(type(expr), expr.material_expression_editor_x, expr.material_expression_editor_y): expr
                for expr in mel.get_material_expressions(mat)}
    def node(kind, x, y):
        return existing.get((kind,x,y)) or mel.create_material_expression(mat, kind, x, y)
    return node


def new_material(name, spec, textures):
    if assets.does_asset_exist(shared+"/M_"+name):
        mat = assets.load_asset(shared+"/M_"+name)
    else:
        mat = tools.create_asset("M_"+name, shared, ue.Material, ue.MaterialFactoryNew())
    node = graph_nodes(mat)
    def output(expr, pin, prop):
        if not mel.connect_material_property(expr, pin, prop):
            raise RuntimeError("Cannot wire material " + name)
    mp = ue.MaterialProperty
    shade = node(ue.MaterialExpressionConstant3Vector,-630,-145)
    shade.constant = ue.LinearColor(*spec["color"],1)
    family = spec["family"]
    if family:
        def sample(suffix, ypos, sampler):
            expr = node(ue.MaterialExpressionTextureSample,-650,ypos)
            expr.texture = textures[family+"_"+suffix]
            expr.sampler_type = sampler
            return expr
        st = ue.MaterialSamplerType
        color = sample("Base",10,st.SAMPLERTYPE_COLOR)
        tint = node(ue.MaterialExpressionMultiply,-250,-40)
        mel.connect_material_expressions(color,"RGB",tint,"A")
        mel.connect_material_expressions(shade,"",tint,"B")
        output(tint,"",mp.MP_BASE_COLOR)
        normal = sample("Normal",290,st.SAMPLERTYPE_NORMAL)
        output(normal,"RGB",mp.MP_NORMAL)
        pack = sample("ORM",600,st.SAMPLERTYPE_MASKS)
        for pin, prop in [("R",mp.MP_AMBIENT_OCCLUSION),("G",mp.MP_ROUGHNESS),("B",mp.MP_METALLIC)]:
            output(pack,pin,prop)
    else:
        output(shade,"",mp.MP_BASE_COLOR)
        for i,(val, prop) in enumerate([(spec["metal"],mp.MP_METALLIC),(spec["rough"],mp.MP_ROUGHNESS)]):
            scalar = node(ue.MaterialExpressionConstant,-230,100+i*115)
            scalar.r = val
            output(scalar,"",prop)
        if spec["glow"]:
            glow = node(ue.MaterialExpressionConstant3Vector,-230,370)
            glow.constant = ue.LinearColor(*(c*spec["glow"] for c in spec["color"]),1)
            output(glow,"",mp.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat,False)
    return mat


def make_arc_field():
    """Moving induction bands across the face of the Arc Lance discharge."""
    name = "M_ArcField"
    mat = assets.load_asset(lance+"/"+name) if assets.does_asset_exist(lance+"/"+name) else None
    if not mat:
        mat = tools.create_asset(name, lance, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    node = graph_nodes(mat)
    def wire(src, pin, dst, socket):
        if not mel.connect_material_expressions(src, pin, dst, socket):
            raise RuntimeError("Cannot wire Arc field input " + socket)
    uv = node(ue.MaterialExpressionTextureCoordinate, -1120, 0)
    mask = node(ue.MaterialExpressionComponentMask, -930, 0)
    mask.set_editor_property("r", False)
    mask.set_editor_property("g", True)
    wire(uv, "", mask, "")
    rings = node(ue.MaterialExpressionMultiply, -740, 0)
    rings.set_editor_property("const_b", 5)
    wire(mask, "", rings, "A")
    clock = node(ue.MaterialExpressionTime, -920, 150)
    phase = node(ue.MaterialExpressionMultiply, -740, 150)
    phase.set_editor_property("const_b", 3.5)
    wire(clock, "", phase, "A")
    sweep = node(ue.MaterialExpressionAdd, -555, 65)
    wire(rings, "", sweep, "A")
    wire(phase, "", sweep, "B")
    wave = node(ue.MaterialExpressionSine, -380, 65)
    wire(sweep, "", wave, "")
    band = node(ue.MaterialExpressionSaturate, -205, 65)
    wire(wave, "", band, "")
    core = node(ue.MaterialExpressionConstant3Vector, -205, -190)
    core.constant = ue.LinearColor(.05, 1.2, 2.4, 1)
    rim = node(ue.MaterialExpressionConstant3Vector, -205, -60)
    rim.constant = ue.LinearColor(6.0, 8.0, 6.5, 1)
    blend = node(ue.MaterialExpressionLinearInterpolate, 5, -50)
    wire(core, "", blend, "A")
    wire(rim, "", blend, "B")
    wire(band, "", blend, "Alpha")
    if not mel.connect_material_property(blend, "", ue.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Cannot wire Arc field output")
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat, False)


def import_library():
    textures = {}
    for file in sorted((source/"Surfaces").glob("*.png")):
        t = import_asset(file, shared)
        if file.stem.endswith("Normal"):
            t.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_NORMALMAP)
            t.set_editor_property("flip_green_channel", True)
            t.set_editor_property("srgb", False)
        if file.stem.endswith("ORM"):
            t.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_MASKS)
            t.set_editor_property("srgb", False)
        assets.save_loaded_asset(t)
        textures[file.stem] = t

    materials = {name:new_material(name, spec, textures) for name,spec in library["materials"].items()}
    make_arc_field()
    for file in sorted(exchange.glob("SM_*.fbx")):
        folder = lance if file.stem == "SM_ArcLance" else vault
        opts = ue.FbxImportUI()
        opts.automated_import_should_detect_type = False
        opts.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
        opts.import_mesh, opts.import_materials, opts.import_textures = True,False,False
        data = opts.static_mesh_import_data
        data.combine_meshes, data.auto_generate_collision = True, True
        data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
        mesh = import_asset(file,folder,opts)
        uses_nanite = file.stem in ("SM_FloodMains", "SM_TransferPedestal")
        for i, slot in enumerate(mesh.static_materials):
            key = str(slot.material_slot_name)
            mat = materials[key]
            if uses_nanite:
                mel.set_base_material_usage(mat, ue.MaterialUsage.MATUSAGE_NANITE, True)
                assets.save_loaded_asset(mat, False)
            mesh.set_material(i, mat)
        if uses_nanite:
            nanite = meshes.get_nanite_settings(mesh)
            nanite.enabled = True
            meshes.set_nanite_settings(mesh,nanite,True)
        elif file.stem in ("SM_ContinuityRack","SM_PressureDoor"):
            # Keep the fine panel lettering intact throughout the review corridor.
            nanite = meshes.get_nanite_settings(mesh)
            nanite.enabled = False
            meshes.set_nanite_settings(mesh,nanite,True)
            lods = ue.StaticMeshReductionOptions()
            lods.auto_compute_lod_screen_size = False
            lods.reduction_settings = [ue.StaticMeshReductionSettings(p,s) for p,s in [(1.,1.),(.55,.065),(.25,.025)]]
            meshes.set_lods(mesh,lods)
        elif folder == lance:
            opts = ue.StaticMeshReductionOptions()
            opts.reduction_settings = [ue.StaticMeshReductionSettings(p,s) for p,s in [(1.,1.),(.55,.4),(.22,.16)]]
            meshes.set_lods(mesh,opts)
            ue.log("Arc Lance bounds in cm: "+str(mesh.get_bounding_box()))
        assets.save_loaded_asset(mesh,False)

    for file in sorted((source/"ArcLance").glob("*.wav")):
        import_asset(file,lance)


if "-TPBenchmarkLevelOnly" not in ue.SystemLibrary.get_command_line().split():
    import_library()

placed_meshes = {entry["mesh"] for entry in library["placements"]}
models = {name: assets.load_asset(vault+"/"+name) for name in placed_meshes}
levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
map_path = vault + "/ContinuityVault"
if assets.does_asset_exist(map_path):
    if not levels.load_level(map_path):
        raise RuntimeError("Could not load the benchmark map")
    for old in actors.get_all_level_actors():
        if old.actor_has_tag("BenchmarkGenerated"):
            actors.destroy_actor(old)
elif not levels.new_level(map_path, is_partitioned_world=False):
    raise RuntimeError("Could not create the visual benchmark map")
world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
walkthrough_mode = ue.load_class(None, "/Game/FirstPerson/Blueprints/BP_FirstPersonGameMode.BP_FirstPersonGameMode_C")
if not walkthrough_mode:
    raise RuntimeError("Missing first-person game mode for the Vault")
world.get_world_settings().set_editor_property("default_game_mode", walkthrough_mode)
for item in library["placements"]:
    x,y,z = item["pos"]
    actor = actors.spawn_actor_from_class(ue.StaticMeshActor, ue.Vector(x*100,-y*100,z*100),
                                          ue.Rotator(yaw=-item["angle"]))
    actor.static_mesh_component.set_static_mesh(models[item["mesh"]])
    actor.tags = ["BenchmarkGenerated"]
    actor.set_actor_label(item["mesh"][3:])
for idx,(x,y,z,lumens,rgb) in enumerate([
        (-530,65,257,950,(.74,.88,1)),(-100,65,257,800,(.74,.88,1)),(320,65,257,800,(.74,.88,1)),
        (647,-170,227,1150,(1,.55,.28)),(-785,-120,290,1600,(.69,.83,1))]):
    light = actors.spawn_actor_from_class(ue.PointLight,ue.Vector(x,-y,z))
    light.tags = ["BenchmarkGenerated"]
    light.set_actor_label("Service light %02d" % idx)
    comp = light.light_component
    comp.set_mobility(ue.ComponentMobility.MOVABLE)
    comp.set_editor_property("intensity_units",ue.LightUnits.LUMENS)
    comp.set_editor_property("intensity",lumens)
    comp.set_editor_property("attenuation_radius",530)
    comp.set_editor_property("source_radius",14)
    comp.set_light_color(ue.LinearColor(*rgb,1))
for name, position, target, power, width, height, reach, rgb in [
        ("Portal daylight", (-830,80,180), (200,-40,120), 3600, 330, 200, 1500, (.71,.84,1)),
        ("Service aisle bounce", (-160,205,205), (80,-260,100), 1050, 200, 120, 750, (.93,.85,.73))]:
    pos = ue.Vector(*position)
    facing = ue.MathLibrary.find_look_at_rotation(pos,ue.Vector(*target))
    light = actors.spawn_actor_from_class(ue.RectLight,pos,facing)
    light.tags = ["BenchmarkGenerated"]
    light.set_actor_label(name)
    comp = light.light_component
    comp.set_mobility(ue.ComponentMobility.MOVABLE)
    comp.set_editor_property("intensity_units",ue.LightUnits.LUMENS)
    comp.set_editor_property("intensity",power)
    comp.set_editor_property("source_width",width)
    comp.set_editor_property("source_height",height)
    comp.set_editor_property("attenuation_radius",reach)
    comp.set_light_color(ue.LinearColor(*rgb,1))
origin = ue.Vector(-785,191,157)
rotation = ue.MathLibrary.find_look_at_rotation(origin,ue.Vector(550,-103,133))
# Set the exposure for the service lighting so review captures are consistent from the first frame.
volume = actors.spawn_actor_from_class(ue.PostProcessVolume,origin)
volume.tags = ["BenchmarkGenerated"]
volume.set_actor_label("Vault review exposure")
volume.set_editor_property("unbound", True)
settings = volume.get_editor_property("settings")
for prop, value in (("auto_exposure_min_brightness", 3.0), ("auto_exposure_max_brightness", 3.0),
                    ("auto_exposure_bias", 0.0)):
    settings.set_editor_property("override_"+prop, True)
    settings.set_editor_property(prop, value)
volume.set_editor_property("settings", settings)
start = actors.spawn_actor_from_class(ue.PlayerStart,ue.Vector(-700,100,115),rotation)
start.tags = ["BenchmarkGenerated"]
start.set_actor_label("Review arrival")
camera = actors.spawn_actor_from_class(ue.CameraActor,origin,rotation)
camera.tags = ["BenchmarkGenerated"]
camera.set_actor_label("Vault review camera")
camera.camera_component.set_field_of_view(72)
camera.set_editor_property("auto_activate_for_player",ue.AutoReceiveInput.DISABLED)
ue.get_editor_subsystem(ue.UnrealEditorSubsystem).set_level_viewport_camera_info(origin,rotation)
if not levels.save_current_level():
    raise RuntimeError("Could not save the benchmark map")
