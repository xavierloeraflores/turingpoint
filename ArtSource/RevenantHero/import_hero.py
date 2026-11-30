"""Import the hero library and assign the new loadouts to the ten placed combatants."""
from pathlib import Path
import unreal as ue

root=Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
exchange=root/"Saved/RevenantHero"
library="/Game/Enemies/RevenantHero"
surfaces=library+"/Surfaces"
original="/Game/Enemies/Revenant"
assets=ue.get_editor_subsystem(ue.EditorAssetSubsystem)
tools=ue.AssetToolsHelpers.get_asset_tools()
mel=ue.MaterialEditingLibrary
world=ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
ue.SystemLibrary.execute_console_command(world,"Interchange.FeatureFlags.Import.FBX 0")


def get(path):
    asset=assets.load_asset(path)
    if not asset:raise RuntimeError("Could not load "+path)
    return asset


def ingest(file,folder,options=None):
    task=ue.AssetImportTask()
    task.filename,task.destination_path=str(file),folder
    task.automated,task.replace_existing,task.save=True,True,True
    if options:
        task.factory=ue.FbxFactory()
        task.options=options
        task.replace_existing_settings=True
    tools.import_asset_tasks([task])
    return get(folder+"/"+file.stem)


textures={}
for family in ("Foundry","RevenantPlates","Linen"):
    for suffix in ("Base","Normal","ORM"):
        tex=ingest(exchange/f"T_{family}_{suffix}.png",surfaces)
        if suffix!="Base":
            tex.set_editor_property("srgb",False)
            comp=ue.TextureCompressionSettings
            tex.set_editor_property("compression_settings",comp.TC_NORMALMAP if suffix=="Normal" else comp.TC_MASKS)
            if suffix=="Normal":
                tex.set_editor_property("flip_green_channel",True)
            assets.save_loaded_asset(tex)
        textures[family,suffix]=tex


def material(name):
    path=surfaces+"/M_"+name
    mat=get(path) if assets.does_asset_exist(path) else tools.create_asset("M_"+name,surfaces,ue.Material,ue.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    mel.set_base_material_usage(mat,ue.MaterialUsage.MATUSAGE_SKELETAL_MESH,True)
    mp=ue.MaterialProperty
    def output(node,pin,prop):
        assert mel.connect_material_property(node,pin,prop),name
    if name=="Lens":
        red=mel.create_material_expression(mat,ue.MaterialExpressionConstant3Vector,-360,0)
        red.constant=ue.LinearColor(5.2,.008,.0022,1)
        output(red,"",mp.MP_EMISSIVE_COLOR)
    else:
        cloth=name in ("Drapery","Mantle")
        family={"RevenantPlates":"RevenantPlates","Drapery":"Linen"}.get(name,"Foundry")
        mat.set_editor_property("two_sided",cloth)
        for i,suffix in enumerate(("Base","Normal","ORM")):
            node=mel.create_material_expression(mat,ue.MaterialExpressionTextureSample,-540,i*245)
            node.texture=textures[family,suffix]
            node.sampler_type=getattr(ue.MaterialSamplerType,"SAMPLERTYPE_"+("COLOR","NORMAL","MASKS")[i])
            if suffix=="ORM":
                output(node,"R",mp.MP_AMBIENT_OCCLUSION)
                if not cloth:
                    output(node,"G",mp.MP_ROUGHNESS)
                    output(node,"B",mp.MP_METALLIC)
            else:output(node,"RGB",mp.MP_BASE_COLOR if i==0 else mp.MP_NORMAL)
        if cloth:
            rough=mel.create_material_expression(mat,ue.MaterialExpressionConstant,-220,460)
            rough.r=.94
            output(rough,"",mp.MP_ROUGHNESS)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat,False)
    return mat


mats={name:material(name) for name in ("Foundry","RevenantPlates","Mantle","Drapery","Lens")}
mesh_folder=library+"/Meshes"
def import_mesh(file,skeleton=None,physics=None,create_physics=False):
    opt=ue.FbxImportUI()
    opt.automated_import_should_detect_type=False
    opt.mesh_type_to_import=ue.FBXImportType.FBXIT_SKELETAL_MESH
    opt.import_as_skeletal=opt.import_mesh=True
    opt.import_materials=opt.import_textures=opt.import_animations=False
    opt.reset_to_fbx_on_material_conflict=True
    opt.skeleton,opt.create_physics_asset,opt.physics_asset=skeleton,create_physics,physics
    opt.skeletal_mesh_import_data.normal_import_method=ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    mesh=ingest(file,mesh_folder,opt)
    slots=list(mesh.get_editor_property("materials"))
    for slot in slots:
        slot.material_interface=mats[str(slot.material_slot_name)]
    mesh.set_editor_property("materials",slots)
    assert slots and all(s.material_interface==mats[str(s.material_slot_name)] for s in mesh.get_editor_property("materials"))
    if physics:mesh.set_editor_property("physics_asset",physics)
    assets.save_loaded_asset(mesh,False)
    return mesh


if assets.does_asset_exist(mesh_folder+"/SK_RevenantHero_PhysicsAsset"):
    physics=get(mesh_folder+"/SK_RevenantHero_PhysicsAsset")
    skeleton=get(mesh_folder+"/SK_RevenantHero_Skeleton")
else:
    proxy=import_mesh(exchange/"PhysicsSource/SK_RevenantHero.fbx",create_physics=True)
    physics=proxy.get_editor_property("physics_asset")
    skeleton=proxy.skeleton
    assert physics and skeleton
    assets.save_loaded_asset(skeleton,False)
    assets.save_loaded_asset(physics,False)

body=import_mesh(exchange/"SK_RevenantHero.fbx",skeleton,physics)
assert {"Drapery","RevenantPlates","Lens"}.issubset({str(s.material_slot_name) for s in body.materials})
kits={role:import_mesh(exchange/f"SK_Kit_{role}.fbx",skeleton) for role in ("Mauler","Cleaver","Scattergun","Rifleman","Marksman")}
for mesh in kits.values():
    assert mesh.skeleton==skeleton

clips={}
for file in sorted(exchange.glob("AH_*.fbx")):
    opt=ue.FbxImportUI()
    opt.automated_import_should_detect_type=False
    opt.mesh_type_to_import=ue.FBXImportType.FBXIT_ANIMATION
    opt.import_as_skeletal=opt.import_animations=True
    opt.import_mesh=opt.import_materials=opt.import_textures=False
    opt.skeleton=skeleton
    clip=ingest(file,library+"/Motion",opt)
    assert clip.get_editor_property("skeleton")==skeleton and clip.sequence_length>.2
    clips[file.stem[3:]]=clip
assets.save_loaded_asset(skeleton,False)

# Copy the existing five encounter definitions. The first-generation packages
# remain available as independent, equipped characters on their original skeleton.
roles={}
for role,kit in kits.items():
    name="DA_"+role
    path=library+"/Loadouts/"+name
    data=get(path) if assets.does_asset_exist(path) else assets.duplicate_asset(original+"/Loadouts/"+name,path)
    template=get(original+"/Loadouts/"+name)
    data.set_editor_property("body",body)
    data.set_editor_property("equipment",kit)
    for prop in ("idle","walk","attack","hit_reaction","death"):
        old=template.get_editor_property(prop)
        data.set_editor_property(prop,clips[old.get_name().removeprefix("A_")])
    assets.save_loaded_asset(data,False)
    roles[role]=data
levels=ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors=ue.get_editor_subsystem(ue.EditorActorSubsystem)
for folder,count in (("FirstPerson",3),("Variant_Horror",2),("Variant_Shooter",5)):
    assert levels.load_level("/Game/"+folder+"/Lvl_"+folder.split("_")[-1])
    descs=ue.WorldPartitionBlueprintLibrary.get_actor_descs() or []
    ue.WorldPartitionBlueprintLibrary.load_actors([d.guid for d in descs if str(d.label).startswith("Revenant ")])
    placed=[a for a in actors.get_all_level_actors() if isinstance(a,ue.RevenantEnemy)]
    assert len(placed)==count,(folder,len(placed))
    for a in placed:
        role=a.get_actor_label().removeprefix("Revenant ")
        a.modify()
        a.set_editor_property("loadout",roles[role])
        assert a.mesh.get_skinned_asset()==body
    assert levels.save_current_level()
