"""Import FBXs exported by Art/Source/Boreal/library.py into the reusable field kit."""
import json
from pathlib import Path
import sys

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parent))
from benchmark_assets import assets, graph_nodes, import_asset, mel, tools


EXCHANGE = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_saved_dir())) / "ArtExchange/Boreal"
KIT = "/Game/Operations/Boreal/FieldKit"
library = json.loads((EXCHANGE / "library.json").read_text())


def save(asset):
    if not assets.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError("Failed to save " + asset.get_path_name())


def surface_instances():
    folder = KIT + "/Surfaces"
    tile = import_asset(EXCHANGE / "T_BorealFinish.png", folder)
    tile.srgb = False
    tile.compression_settings = ue.TextureCompressionSettings.TC_MASKS
    save(tile)
    name = "M_BorealFinish"
    master = assets.load_asset(folder + "/" + name) if assets.does_asset_exist(folder + "/" + name) else (
        tools.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew()))
    node = graph_nodes(master)
    color = node(ue.MaterialExpressionVectorParameter, -540, -210)
    color.set_editor_property("parameter_name", "Tint")
    sample = node(ue.MaterialExpressionTextureSample, -540, 0)
    sample.texture = tile
    sample.sampler_type = ue.MaterialSamplerType.SAMPLERTYPE_MASKS
    tint = node(ue.MaterialExpressionMultiply, -240, -135)
    mel.connect_material_expressions(color, "", tint, "A")
    mel.connect_material_expressions(sample, "R", tint, "B")
    mel.connect_material_property(tint, "", ue.MaterialProperty.MP_BASE_COLOR)
    for y, parameter, prop in ((160, "Roughness", ue.MaterialProperty.MP_ROUGHNESS),
                               (265, "Metallic", ue.MaterialProperty.MP_METALLIC)):
        scalar = node(ue.MaterialExpressionScalarParameter, -240, y)
        scalar.set_editor_property("parameter_name", parameter)
        mel.connect_material_property(scalar, "", prop)
    mel.recompile_material(master)
    save(master)
    result = {}
    for name, finish in library["surfaces"].items():
        asset_name = "MI_Field" + name
        path = folder + "/" + asset_name
        instance = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
            asset_name, folder, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(instance, master)
        mel.set_material_instance_vector_parameter_value(instance, "Tint", ue.LinearColor(*finish["color"], 1))
        for key in ("roughness", "metallic"):
            mel.set_material_instance_scalar_parameter_value(instance, key.capitalize(), finish[key])
        save(instance)
        result[name] = instance
    return result


materials = surface_instances()
ue.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
ue.load_module("StaticMeshEditor")
meshes = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem) or ue.get_default_object(ue.StaticMeshEditorSubsystem)
options = ue.FbxImportUI()
options.automated_import_should_detect_type = False
options.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
options.import_materials = options.import_textures = False
options.reset_to_fbx_on_material_conflict = True
data = options.static_mesh_import_data
data.combine_meshes = True
data.auto_generate_collision = data.generate_lightmap_u_vs = False
data.reorder_material_to_fbx_order = True
data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
for name, dimensions in library["meshes"].items():
    mesh = import_asset(EXCHANGE / (name + ".fbx"), KIT, options)
    extent = mesh.get_bounding_box()
    size = extent.max - extent.min
    if abs(extent.min.z) > 1 or any(abs(cm - m * 100) > 1 for cm, m in zip((size.x, size.y, size.z), dimensions)):
        raise RuntimeError(f"Unexpected scale or pivot on {name}: {extent}")
    for i, slot in enumerate(mesh.static_materials):
        mesh.set_material(i, materials[str(slot.material_slot_name)])
    meshes.remove_collisions(mesh)
    # A single convex proxy keeps traversal smooth over straps, fins and fabric.
    if meshes.add_simple_collisions(mesh, ue.ScriptCollisionShapeType.NDOP26) < 0:
        raise RuntimeError("Failed to build field prop collision for " + name)
    lods = ue.StaticMeshReductionOptions()
    lods.auto_compute_lod_screen_size = False
    lods.reduction_settings = [ue.StaticMeshReductionSettings(percent_triangles=p, screen_size=s)
                               for p, s in ((1., 1.), (.5, .13), (.22, .045))]
    meshes.set_lods(mesh, lods)
    assert meshes.get_lod_count(mesh) == 3 and meshes.get_convex_collision_count(mesh) == 1, name
    save(mesh)
    ue.log(f"Imported {name} at {size} cm")
