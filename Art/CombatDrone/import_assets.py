"""Run with Unreal's PythonScript commandlet after surfaces.py and model.py."""

from pathlib import Path

import unreal as ue

SOURCE = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_intermediate_dir())) / "CombatDrone"
DEST = "/Game/Variant_Shooter/Enemies/CombatDrone"
assets = ue.AssetToolsHelpers.get_asset_tools()
library = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
meshes = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem) or ue.get_default_object(
    ue.StaticMeshEditorSubsystem
)


def import_file(filename, options=None):
    task = ue.AssetImportTask()
    task.filename = str(SOURCE / filename)
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    task.save = False
    if options:
        task.factory = ue.FbxFactory()
        task.options = options
    assets.import_asset_tasks([task])
    result = task.get_objects()
    assert len(result) == 1, (filename, result)
    return result[0]


def save(asset):
    assert library.save_loaded_asset(asset, only_if_is_dirty=False), asset.get_name()


library.make_directory(DEST)
textures = {}
for kind in ("Base", "RME", "Normal"):
    tex = import_file(f"T_Drone_{kind}.png")
    if kind == "RME":
        tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    elif kind == "Normal":
        tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", True)
    textures[kind] = tex
    save(tex)


def get_material():
    path = f"{DEST}/M_Drone"
    if library.does_asset_exist(path):
        return library.load_asset(path)
    mat = assets.create_asset("M_Drone", DEST, ue.Material, ue.MaterialFactoryNew())

    def node(cls, x, y):
        return mel.create_material_expression(mat, cls, x, y)

    samples = {}
    for y, (kind, tex) in enumerate(textures.items()):
        expr = node(ue.MaterialExpressionTextureSample, -680, y * 260)
        expr.texture = tex
        expr.sampler_type = {
            "Base": ue.MaterialSamplerType.SAMPLERTYPE_COLOR,
            "RME": ue.MaterialSamplerType.SAMPLERTYPE_MASKS,
            "Normal": ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,
        }[kind]
        samples[kind] = expr
    mp = ue.MaterialProperty
    mel.connect_material_property(samples["Base"], "RGB", mp.MP_BASE_COLOR)
    mel.connect_material_property(samples["RME"], "R", mp.MP_ROUGHNESS)
    mel.connect_material_property(samples["RME"], "G", mp.MP_METALLIC)
    mel.connect_material_property(samples["Normal"], "RGB", mp.MP_NORMAL)
    gain = node(ue.MaterialExpressionMultiply, -400, 200)
    gain.set_editor_property("ConstB", 7)
    mel.connect_material_expressions(samples["RME"], "B", gain, "A")
    emission = node(ue.MaterialExpressionMultiply, -180, 100)
    mel.connect_material_expressions(samples["Base"], "RGB", emission, "A")
    mel.connect_material_expressions(gain, "", emission, "B")
    mel.connect_material_property(emission, "", mp.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    save(mat)
    return mat


mat = get_material()

# Use the FBX factory's named UCX import so simple queries and physics share the authored hulls.
ue.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
for name, hull_count in (("SM_DroneChassis", 6), ("SM_DroneRotor", 2)):
    ui = ue.FbxImportUI()
    ui.automated_import_should_detect_type = False
    ui.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
    ui.import_materials = ui.import_textures = False
    data = ui.static_mesh_import_data
    data.auto_generate_collision = False
    data.generate_lightmap_u_vs = False
    data.combine_meshes = True
    data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    mesh = import_file(name + ".fbx", ui)
    mesh.set_material(0, mat)
    lods = ue.StaticMeshReductionOptions()
    lods.auto_compute_lod_screen_size = False
    lods.reduction_settings = [
        ue.StaticMeshReductionSettings(percent_triangles=p, screen_size=s)
        for p, s in ((1, 1), (0.45, 0.18), (0.16, 0.065))
    ]
    meshes.set_lods(mesh, lods)
    assert meshes.get_convex_collision_count(mesh) == hull_count, mesh.get_name()
    assert meshes.get_lod_count(mesh) == 3
    print("Drone mesh", name, mesh.get_bounding_box(), meshes.get_number_verts(mesh, 0))
    save(mesh)
