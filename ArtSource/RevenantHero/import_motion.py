"""Import the motion-only FBX exchange into the five shipping Revenant loadouts."""
from pathlib import Path
import unreal as ue

LIBRARY = "/Game/Enemies/RevenantHero"
# One round per recoil event, independent of the number of pellets.
KITS = {"Mauler": ("Hook", 0), "Cleaver": ("RisingCut", 0),
        "Scattergun": ("BraceScatter", 3), "Rifleman": ("BraceBurst", 9),
        "Marksman": ("BraceSnipe", 3)}


def bindings(role):
    alternate, magazine = KITS[role]
    armed = "Armed" if magazine else ""
    result = {"run": "Run"+armed, "sprint": "Sprint"+armed, "trip": "Trip"+armed,
              "alternate_attack": alternate}
    if magazine:
        result.update(crouch_idle="Crouch", reload="Reload", roll_left="RollLeft", roll_right="RollRight")
    return result


def bind(data, role, clips):
    for prop, name in bindings(role).items():
        data.set_editor_property(prop, clips[name])
    data.set_editor_property("magazine_size", KITS[role][1])


def import_clips(files, skeleton):
    tools = ue.AssetToolsHelpers.get_asset_tools()
    clips = {}
    for file in files:
        options = ue.FbxImportUI()
        options.automated_import_should_detect_type = False
        options.mesh_type_to_import = ue.FBXImportType.FBXIT_ANIMATION
        options.import_as_skeletal = options.import_animations = True
        options.import_mesh = options.import_materials = options.import_textures = False
        options.skeleton = skeleton
        task = ue.AssetImportTask()
        task.filename, task.destination_path = str(file), LIBRARY+"/Motion"
        task.automated = task.replace_existing = task.replace_existing_settings = task.save = True
        task.factory, task.options = ue.FbxFactory(), options
        tools.import_asset_tasks([task])
        path = task.destination_path+"/"+file.stem
        if not task.imported_object_paths:
            raise RuntimeError("Failed to import "+str(file))
        clip = ue.load_asset(path)
        assert clip and clip.get_editor_property("skeleton") == skeleton and clip.sequence_length > .2, path
        clips[file.stem.removeprefix("AH_")] = clip
    return clips


def update_motion():
    exchange = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))/"Saved/RevenantHero"
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    ue.SystemLibrary.execute_console_command(world, "Interchange.FeatureFlags.Import.FBX 0")
    names = {"Watch", "Guard", "Stalk", "Advance"}
    for role in KITS:
        names.update(bindings(role).values())
    skeleton = ue.load_asset(LIBRARY+"/Meshes/SK_RevenantHero_Skeleton")
    clips = import_clips([exchange/f"AH_{name}.fbx" for name in sorted(names)], skeleton)
    assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
    for role in KITS:
        data = ue.load_asset(LIBRARY+"/Loadouts/DA_"+role)
        bind(data, role, clips)
        assert assets.save_loaded_asset(data, False)


if __name__ == "__main__":
    update_motion()
