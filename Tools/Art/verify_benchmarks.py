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
components = [comp for actor in generated for comp in actor.get_components_by_class(ue.StaticMeshComponent)]
models = {comp.static_mesh.get_name():comp.static_mesh for comp in components if comp.static_mesh}
clusters = [comp for comp in components if isinstance(comp,ue.HierarchicalInstancedStaticMeshComponent)]
assert all(mesh.get_path_name().startswith(vault+"/DC07/") for mesh in models.values())
assert all(all(slot.material_interface for slot in mesh.static_materials) for mesh in models.values())
instance_count = sum(comp.get_instance_count() for comp in clusters)
assert instance_count > 1000
assert len(components)<60, "Repeated dressing must share instance components"
camera, = [actor for actor in generated if isinstance(actor, ue.CameraActor)]
assert camera.get_editor_property("auto_activate_for_player") == ue.AutoReceiveInput.DISABLED
world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
assert world.get_world_settings().get_editor_property("default_game_mode") == ue.load_class(
    None, "/Game/FirstPerson/Blueprints/BP_FirstPersonGameMode.BP_FirstPersonGameMode_C")
assert sum(isinstance(actor, ue.RectLight) for actor in generated) == 5
assert any(isinstance(actor, ue.DirectionalLight) for actor in generated)
skylight, = [actor.light_component for actor in generated if isinstance(actor, ue.SkyLight)]
assert skylight.get_editor_property("cubemap").get_name() == "BasinDaylight"
sky_mesh, = [comp for comp in components if comp.static_mesh and comp.static_mesh.get_name()=="SM_BasinSky"]
assert sky_mesh.get_collision_enabled() == ue.CollisionEnabled.NO_COLLISION
assert sky_mesh.get_material(0).get_editor_property("is_sky")
start, = [actor for actor in generated if isinstance(actor, ue.PlayerStart)]
assert any(isinstance(actor, ue.PostProcessVolume) and actor.get_editor_property("unbound") for actor in generated)
for name in ("SM_ExchangeShell","SM_ServiceWash","SM_BasinRanges","SM_HallServices","SM_OilTransformer"):
    mesh = models[name]
    assert meshes.get_nanite_settings(mesh).enabled, name
    for slot in mesh.static_materials:
        assert ue.MaterialEditingLibrary.has_material_usage(slot.material_interface, ue.MaterialUsage.MATUSAGE_NANITE), name
for name in ("SM_ReserveRack","SM_Switchgear","SM_IncomingDisconnect","SM_Slab1","SM_Talus1"):
    mesh = models[name]
    assert not meshes.get_nanite_settings(mesh).enabled and meshes.get_lod_count(mesh) == 3, name
    assert meshes.get_convex_collision_count(mesh)>0, name
height = models["SM_ReserveRack"].get_bounding_box()
assert 215 < height.max.z-height.min.z < 225, "Expected full-height reserve cabinets in centimetres"
assert meshes.get_num_uv_channels(models["SM_ServiceWash"],0)>=2, "Ground is missing the yard survey UV"

def trace(start,end):
    return ue.SystemLibrary.line_trace_single(world,ue.Vector(*start),ue.Vector(*end),
               ue.TraceTypeQuery.ECC_VISIBILITY,False,[],ue.DrawDebugTrace.NONE,True)

arrival = start.get_actor_location()
assert trace((arrival.x,arrival.y,105),(arrival.x,arrival.y,-100)), "No ground at arrival"
assert trace((-900,150,175),(-900,-130,175)), "Intact facade must block the yard"
assert not trace((105,140,175),(105,-100,175)), "A collision hull seals the breach"
assert trace((105,-80,125),(105,-80,-20)), "Missing server hall floor"
assert trace((0,14000,16000),(0,14000,600)), "The mountain beyond the yard has no physical surface"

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
ue.log(f"Verified {len(models)} desert meshes, {instance_count} instances in {len(clusters)} clusters, "
       f"{len(components)} mesh components, daylight, reserve lighting, walkable breach, LODs, "
       "Arc Lance scale, collision, materials and sounds, and playable map isolation.")
