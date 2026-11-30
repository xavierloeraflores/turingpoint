"""Rebuild the runtime weather materials and sounds using Unreal's PythonScript commandlet."""
from pathlib import Path
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from benchmark_assets import graph_nodes
from weather_audio import build_audio

folder = "/Game/Operations/Weather"
assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
mel = ue.MaterialEditingLibrary
prop = ue.MaterialProperty


def material(name):
    path = folder + "/" + name
    if assets.does_asset_exist(path):
        mat = assets.load_asset(path)
    else:
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    return mat


def shader(mat, code, output_type, inputs):
    node_at = graph_nodes(mat)
    expr = node_at(ue.MaterialExpressionCustom, -300, 0)
    expr.set_editor_property("code", code)
    expr.set_editor_property("output_type", output_type)
    pins = []
    for name, _, _ in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    expr.set_editor_property("inputs", pins)
    for i, (name, kind, default) in enumerate(inputs):
        node = node_at(kind, -650, i * 120)
        if default is not None:
            node.set_editor_property("parameter_name", name)
            node.set_editor_property("default_value", default)
        assert mel.connect_material_expressions(node, "", expr, name)
    return expr


def finish(mat):
    mel.recompile_material(mat)
    assert assets.save_loaded_asset(mat, False)


vec = ue.MaterialExpressionVectorParameter
scalar = ue.MaterialExpressionScalarParameter
color = ue.LinearColor
types = ue.CustomMaterialOutputType
sky = material("M_WeatherSky")
sky.set_editor_property("is_sky", True)
sky_code = Path(__file__).with_name("weather_sky.hlsl").read_text()
sky_node = shader(sky, sky_code, types.CMOT_FLOAT3, [
    ("ViewRay", ue.MaterialExpressionCameraVectorWS, None),
    ("Clock", ue.MaterialExpressionTime, None),
    ("Zenith", vec, color(.12, .36, .75, 1)),
    ("Horizon", vec, color(.7, .82, .95, 1)),
    ("Cloud", vec, color(.85, .87, .9, 1)),
    ("SunDir", vec, color(.5, .5, .707, 1)),
    ("Coverage", scalar, .3), ("Speed", scalar, .012), ("Stretch", scalar, 1.0),
    ("Radiance", scalar, 1.0), ("Flash", scalar, 0.0), ("Bearing", scalar, 0.0),
])
assert mel.connect_material_property(sky_node, "", prop.MP_EMISSIVE_COLOR)
finish(sky)

particle = material("M_WeatherParticle")
particle.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
mel.set_base_material_usage(particle, ue.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES, True)
alpha = shader(particle, """
float2 p = UV * 2 - 1;
p.y += Bend * sin(p.x * 4) * 0.55;
float tip = saturate(1 - dot(p, p));
return tip * tip * Opacity;
""", types.CMOT_FLOAT1, [
    ("UV", ue.MaterialExpressionTextureCoordinate, None),
    ("Bend", scalar, 0.0), ("Opacity", scalar, .7),
])
tint = graph_nodes(particle)(vec, -300, -200)
tint.set_editor_property("parameter_name", "Tint")
tint.set_editor_property("default_value", color(1, 1, 1, 1))
assert mel.connect_material_property(tint, "", prop.MP_EMISSIVE_COLOR)
assert mel.connect_material_property(alpha, "", prop.MP_OPACITY)
finish(particle)
build_audio(folder)
