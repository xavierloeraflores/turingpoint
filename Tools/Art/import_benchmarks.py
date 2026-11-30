"""Rebuild the two independent review assets. Use import_dc07.py for the level alone."""
import json
from pathlib import Path
import runpy
import sys
import unreal as ue

root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0,str(root/"Tools/Art"))
from benchmark_assets import assets, graph_nodes, import_asset, import_textures, mel, new_material, tools

exchange = root / "Saved/ArtExchange"
source = root / "Art/Source"
shared = "/Game/Benchmarks/Surfaces"
lance = "/Game/Benchmarks/ArcLance"
ue.load_module("StaticMeshEditor")
meshes = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem) or ue.get_default_object(ue.StaticMeshEditorSubsystem)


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


def import_weapon():
    library = json.loads((exchange/"library.json").read_text())
    textures = import_textures(sorted((source/"Surfaces").glob("*.png")),shared)
    materials = {name:new_material(name,spec,textures,shared) for name,spec in library["materials"].items()}
    make_arc_field()
    opts = ue.FbxImportUI()
    opts.automated_import_should_detect_type = False
    opts.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
    opts.import_mesh, opts.import_materials, opts.import_textures = True, False, False
    data = opts.static_mesh_import_data
    data.combine_meshes, data.auto_generate_collision = True, True
    data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    mesh = import_asset(exchange/"SM_ArcLance.fbx",lance,opts)
    for i,slot in enumerate(mesh.static_materials):
        mesh.set_material(i,materials[str(slot.material_slot_name)])
    lods = ue.StaticMeshReductionOptions()
    lods.reduction_settings = [ue.StaticMeshReductionSettings(p,s) for p,s in [(1.,1.),(.55,.4),(.22,.16)]]
    meshes.set_lods(mesh,lods)
    assets.save_loaded_asset(mesh,False)
    for file in sorted((source/"ArcLance").glob("*.wav")):
        import_asset(file,lance)


flags = ue.SystemLibrary.get_command_line().split()
if "-TPBenchmarkLevelOnly" not in flags and "-TPBenchmarkLayoutOnly" not in flags:
    import_weapon()
runpy.run_path(str(root/"Tools/Art/import_dc07.py"),run_name="__main__")
