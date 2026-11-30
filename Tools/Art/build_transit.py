"""Run in Unreal Editor Python to rebuild the empty canvas for the graybox director."""
import unreal as ue

levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
package = "/Game/Operations/Transit"
if assets.does_asset_exist(package):
    if not levels.load_level(package):
        raise RuntimeError("Could not open Transit")
elif not levels.new_level(package, is_partitioned_world=False):
    raise RuntimeError("Could not create Transit")

def place(actor_type, label, location, rotation=None):
    position, facing = ue.Vector(*location), rotation or ue.Rotator()
    for existing in actors.get_all_level_actors():
        if isinstance(existing, actor_type) and existing.get_actor_label() == label:
            existing.set_actor_location_and_rotation(position, facing, False, True)
            return existing
    actor = actors.spawn_actor_from_class(actor_type, position, facing)
    actor.set_actor_label(label)
    return actor

place(ue.PlayerStart, "Arrival", (0, 0, 108))
sun = place(ue.DirectionalLight, "Overcast daylight", (0, 0, 900), ue.Rotator(-8, -48, -36))
sun.light_component.set_editor_property("intensity", 4.5)
sky = place(ue.SkyLight, "Sky fill", (0, 0, 600))
sky.light_component.set_editor_property("mobility", ue.ComponentMobility.MOVABLE)
place(ue.SkyAtmosphere, "Atmosphere", (0, 0, 0))
sun.light_component.set_editor_property("atmosphere_sun_light", True)
if not levels.save_current_level():
    raise RuntimeError("Could not save Transit")
