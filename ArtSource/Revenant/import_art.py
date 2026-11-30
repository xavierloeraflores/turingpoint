"""Import the Blender exchange into Unreal with the legacy FBX importer."""
from pathlib import Path

import unreal as ue

root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
exchange = root / "Saved/EnemyArt"
library = "/Game/Enemies/Revenant"
assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
tools = ue.AssetToolsHelpers.get_asset_tools()
mel = ue.MaterialEditingLibrary
world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
ue.SystemLibrary.execute_console_command(world, "Interchange.FeatureFlags.Import.FBX 0")


def ingest(file, folder, options=None):
    task = ue.AssetImportTask()
    task.filename, task.destination_path = str(file), folder
    task.automated, task.replace_existing, task.save = True, True, True
    if options:
        task.factory = ue.FbxFactory()
        task.options = options
        task.replace_existing_settings = True
    tools.import_asset_tasks([task])
    result = assets.load_asset(folder+"/"+file.stem)
    if not result:
        raise RuntimeError(f"Import failed for {file.name}: {task.imported_object_paths}")
    return result


def material(name):
    folder = library+"/Surfaces"
    mat = assets.load_asset(folder+"/"+name) if assets.does_asset_exist(folder+"/"+name) else None
    mat = mat or tools.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    mel.set_base_material_usage(mat, ue.MaterialUsage.MATUSAGE_SKELETAL_MESH, True)
    mp = ue.MaterialProperty
    def connect(node, channel, prop):
        assert mel.connect_material_property(node, channel, prop)
    if name == "M_Salvage":
        for i, suffix in enumerate(("Base","Normal","ORM")):
            tex = ingest(exchange/f"T_Revenant_{suffix}.png", folder)
            if suffix!="Base":
                tex.set_editor_property("srgb",False)
                compression = ue.TextureCompressionSettings
                tex.set_editor_property("compression_settings",compression.TC_NORMALMAP if suffix=="Normal" else compression.TC_MASKS)
                assets.save_loaded_asset(tex)
            node = mel.create_material_expression(mat,ue.MaterialExpressionTextureSample,-520,i*275)
            node.texture = tex
            node.sampler_type = getattr(ue.MaterialSamplerType,"SAMPLERTYPE_"+("COLOR","NORMAL","MASKS")[i])
            if suffix=="ORM":
                for channel, prop in zip("RGB",(mp.MP_AMBIENT_OCCLUSION,mp.MP_ROUGHNESS,mp.MP_METALLIC)):
                    connect(node,channel,prop)
            else:
                connect(node,"RGB",mp.MP_BASE_COLOR if i==0 else mp.MP_NORMAL)
    else:
        diode = mel.create_material_expression(mat,ue.MaterialExpressionConstant3Vector,-340,0)
        diode.constant = ue.LinearColor(4.2,.006,.0015,1)
        connect(diode,"",mp.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat,False)
    return mat


materials = {"Salvage":material("M_Salvage"),"HotOptic":material("M_HotOptic")}
skeleton = physics = None
for role in ("Mauler","Cleaver","Scattergun","Marksman","Rifleman"):
    options = ue.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = ue.FBXImportType.FBXIT_SKELETAL_MESH
    options.import_as_skeletal = options.import_mesh = True
    options.import_textures = options.import_materials = options.import_animations = False
    options.create_physics_asset = skeleton is None
    options.skeleton,options.physics_asset = skeleton,physics
    data = options.skeletal_mesh_import_data
    data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    mesh = ingest(exchange/f"SK_{role}.fbx",library+"/Meshes",options)
    # Iterating an Unreal Array of structs returns value copies. Keep those copies
    # in a Python list so the assigned interfaces are written back to the mesh.
    slots = list(mesh.get_editor_property("materials"))
    for slot in slots:
        slot.material_interface = materials[str(slot.material_slot_name)]
    mesh.set_editor_property("materials",slots)
    assert all(s.material_interface == materials[str(s.material_slot_name)] for s in mesh.get_editor_property("materials"))
    skeleton = mesh.skeleton
    if physics is None:
        physics = mesh.get_editor_property("physics_asset")
        assert physics
        assets.save_loaded_asset(skeleton,False)
        assets.save_loaded_asset(physics,False)
    else:
        mesh.set_editor_property("physics_asset",physics)
    assets.save_loaded_asset(mesh,False)

for file in sorted(exchange.glob("A_*.fbx")):
    options = ue.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = ue.FBXImportType.FBXIT_ANIMATION
    options.import_as_skeletal = options.import_animations = True
    options.import_mesh = options.import_materials = options.import_textures = False
    options.skeleton = skeleton
    anim = ingest(file,library+"/Motion",options)
    assert anim.sequence_length > .2 and anim.get_editor_property("skeleton") == skeleton
assets.save_loaded_asset(skeleton,False)
