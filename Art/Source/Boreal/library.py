"""Export the editable Boreal prop library. Pass -- --rebuild to recreate it from the recipes."""
import json
from pathlib import Path
import sys

import bpy
import numpy as np
from mathutils import Vector


SOURCE = Path(__file__).resolve().parent
LIBRARY = SOURCE / "BorealFieldKit.blend"
EXCHANGE = SOURCE.parents[2] / "Saved/ArtExchange/Boreal"
EXCHANGE.mkdir(parents=True, exist_ok=True)

# Linear base color, roughness and metallic. The FBX material slot names stay
# stable while edits to colors and finishes in the .blend travel via the manifest.
FINISHES = {
    "Snow": ((.77, .86, .91), .89, .00),
    "Ice": ((.32, .53, .57), .46, .04),
    "Steel": ((.075, .11, .13), .43, .72),
    "Cladding": ((.28, .36, .37), .65, .14),
    "Orange": ((.86, .17, .032), .47, .13),
    "Deck": ((.14, .19, .21), .71, .08),
    "Rubber": ((.021, .029, .031), .86, .00),
    "Alloy": ((.48, .57, .59), .34, .81),
}


def finish_tile():
    """Tileable fine grain and longer abrasions, shared by the field equipment."""
    size = 256
    rng = np.random.default_rng(71)
    grain = .94 + .025 * rng.standard_normal((size, size))
    for _ in range(180):
        x, y = rng.integers(size, size=2)
        distance = np.arange(rng.integers(4, 29))
        rise = np.rint(distance * rng.uniform(-.30, .30)).astype(int)
        grain[(y + rise) % size, (x + distance) % size] -= rng.uniform(.045, .14)
    rgba = np.ones((size, size, 4), dtype=np.float32)
    rgba[:, :, :3] = np.clip(grain, 0, 1)[:, :, None]
    image = bpy.data.images.new("T_BorealFinish", width=size, height=size, alpha=False)
    image.colorspace_settings.name = "Non-Color"
    image.pixels.foreach_set(rgba.ravel())
    image.filepath_raw = str(EXCHANGE / "T_BorealFinish.png")
    image.file_format = "PNG"
    image.save()
    image.pack()
    return image


def rebuild():
    sys.path.insert(0, str(SOURCE))
    import equipment
    import freight

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"
    tile = finish_tile()
    for name, (color, roughness, metallic) in FINISHES.items():
        material = bpy.data.materials.new(name)
        material.diffuse_color = (*color, 1)
        material.use_nodes = True
        tree = material.node_tree
        bsdf = tree.nodes.get("Principled BSDF")
        bsdf.inputs["Roughness"].default_value = roughness
        bsdf.inputs["Metallic"].default_value = metallic
        sample = tree.nodes.new("ShaderNodeTexImage")
        sample.image = tile
        tint = tree.nodes.new("ShaderNodeMixRGB")
        tint.name = "Finish tint"
        tint.blend_type = "MULTIPLY"
        tint.inputs[0].default_value = 1
        tint.inputs[1].default_value = (*color, 1)
        tree.links.new(sample.outputs["Color"], tint.inputs[2])
        tree.links.new(tint.outputs[0], bsdf.inputs["Base Color"])

    objects = freight.build() + equipment.build()
    layout = {
        "SM_PlowBarrier": (0, 3), "SM_FieldGenerator": (4.6, 0),
        "SM_RadioDesk": (0, 0), "SM_HoseReel": (-3.3, 0),
        "SM_InsulatedFreightCase": (-2.4, -3.2), "SM_FieldCot": (2, -3.2),
    }
    assert {obj.name for obj in objects} == layout.keys()
    for obj in objects:
        obj.asset_mark()
        obj.asset_data.tags.new("Boreal Outpost")
        obj.asset_generate_preview()
        obj.location = (*layout[obj.name], 0)
    bpy.ops.object.select_all(action="DESELECT")
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            view = area.spaces.active
            view.shading.color_type = "MATERIAL"
            view.overlay.show_overlays = False
            view.region_3d.view_rotation = Vector((-6, 12, -8)).to_track_quat("-Z", "Y")
            view.region_3d.view_distance = 17
            view.region_3d.view_location = (0, 0, .65)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(LIBRARY), compress=True)


def export():
    tile = bpy.data.images["T_BorealFinish"]
    tile.save(filepath=str(EXCHANGE / "T_BorealFinish.png"))
    meshes = {}
    for obj in sorted(bpy.context.scene.objects, key=lambda item: item.name):
        if obj.type != "MESH" or not obj.asset_data:
            continue
        assert obj.data.uv_layers and len(obj.data.polygons), obj.name
        meshes[obj.name] = list(obj.dimensions)
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        # The display arrangement in the library does not affect placement pivots.
        display_location = obj.location.copy()
        obj.location = (0, 0, 0)
        bpy.context.view_layer.update()
        bpy.ops.export_scene.fbx(filepath=str(EXCHANGE / (obj.name + ".fbx")), use_selection=True,
                                 object_types={"MESH"}, axis_forward="-Y", axis_up="Z",
                                 mesh_smooth_type="FACE", use_triangles=True, path_mode="STRIP")
        obj.location = display_location
    surfaces = {}
    for name in FINISHES:
        nodes = bpy.data.materials[name].node_tree.nodes
        bsdf = nodes["Principled BSDF"]
        surfaces[name] = dict(color=list(nodes["Finish tint"].inputs[1].default_value)[:3],
                              roughness=bsdf.inputs["Roughness"].default_value,
                              metallic=bsdf.inputs["Metallic"].default_value)
    (EXCHANGE / "library.json").write_text(json.dumps(dict(meshes=meshes, surfaces=surfaces), indent=2))


if "--rebuild" in sys.argv:
    rebuild()
elif Path(bpy.data.filepath) != LIBRARY:
    bpy.ops.wm.open_mainfile(filepath=str(LIBRARY))
export()
