"""Check the review assets and the boundary between the benchmark and playable maps."""
import unreal as ue

assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
ue.load_module("StaticMeshEditor")
meshes = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem) or ue.get_default_object(ue.StaticMeshEditorSubsystem)

vault = "/Game/Benchmarks/ContinuityVault"
assert levels.load_level(vault + "/ContinuityVault"), "Could not open the review map"
placed = actors.get_all_level_actors()
generated = [actor for actor in placed if actor.actor_has_tag("BenchmarkGenerated")]
models = [actor.static_mesh_component.static_mesh for actor in placed if isinstance(actor, ue.StaticMeshActor)]
assert len(models) > 50 and all(mesh and mesh.get_path_name().startswith(vault + "/") for mesh in models)
camera, = [actor for actor in generated if isinstance(actor, ue.CameraActor)]
assert camera.get_editor_property("auto_activate_for_player") == ue.AutoReceiveInput.DISABLED
world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
assert world.get_world_settings().get_editor_property("default_game_mode") == ue.load_class(
    None, "/Game/FirstPerson/Blueprints/BP_FirstPersonGameMode.BP_FirstPersonGameMode_C")
assert sum(isinstance(actor, ue.PointLight) for actor in generated) == 5
assert sum(isinstance(actor, ue.RectLight) for actor in generated) == 2
assert any(isinstance(actor, ue.PlayerStart) for actor in generated)
assert any(isinstance(actor, ue.PostProcessVolume) and actor.get_editor_property("unbound") for actor in generated)
for name in ("SM_FloodMains", "SM_TransferPedestal"):
    mesh = assets.load_asset(vault + "/" + name)
    assert meshes.get_nanite_settings(mesh).enabled, name
    for slot in mesh.static_materials:
        assert ue.MaterialEditingLibrary.has_material_usage(slot.material_interface, ue.MaterialUsage.MATUSAGE_NANITE), name
for name in ("SM_ContinuityRack", "SM_PressureDoor"):
    mesh = assets.load_asset(vault + "/" + name)
    assert not meshes.get_nanite_settings(mesh).enabled and meshes.get_lod_count(mesh) == 3, name

library = "/Game/Benchmarks/ArcLance/"
lance = assets.load_asset(library + "SM_ArcLance")
extent = lance.get_bounding_box()
assert 70 < extent.max.x - extent.min.x < 80, "Expected Arc Lance length in centimetres"
assert meshes.get_lod_count(lance) == 3
assert meshes.get_simple_collision_count(lance) + meshes.get_convex_collision_count(lance) > 0
assert all(slot.material_interface for slot in lance.static_materials)
for name in ("SW_ArcCharge", "SW_ArcDischarge"):
    assert assets.load_asset(library + name).duration > 0, name
assert assets.load_asset(library + "M_ArcField")

assert levels.load_level("/Game/Operations/Transit"), "Could not open the playable map"
assert not any(isinstance(actor, ue.StaticMeshActor) for actor in actors.get_all_level_actors()), "Transit must stay grayboxed"
ue.log(f"Verified {len(models)} review meshes, seven lights, camera, arrival, exposure, mesh LODs, "
       "Arc Lance scale, collision, materials and sounds, and playable map isolation.")
