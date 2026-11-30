"""Shared Unreal import and PBR graph construction for the two benchmark libraries."""
import unreal as ue

assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
tools = ue.AssetToolsHelpers.get_asset_tools()
mel = ue.MaterialEditingLibrary


def import_asset(file, folder, options=None):
    task = ue.AssetImportTask()
    task.filename, task.destination_path = str(file), folder
    task.automated, task.replace_existing, task.save = True, True, True
    if options:
        task.options = options
        task.replace_existing_settings = True
    tools.import_asset_tasks([task])
    asset = assets.load_asset(folder + "/" + file.stem)
    if not asset:
        raise RuntimeError("Failed to import " + str(file))
    return asset


def graph_nodes(mat):
    # Some graphs are already referenced by the native weapon defaults when the editor opens.
    existing = {(type(expr), expr.material_expression_editor_x, expr.material_expression_editor_y): expr
                for expr in mel.get_material_expressions(mat)}
    def node(kind, x, y):
        return existing.get((kind,x,y)) or mel.create_material_expression(mat, kind, x, y)
    return node


def new_material(name, spec, textures, shared, instanced=False):
    if assets.does_asset_exist(shared+"/M_"+name):
        mat = assets.load_asset(shared+"/M_"+name)
    else:
        mat = tools.create_asset("M_"+name, shared, ue.Material, ue.MaterialFactoryNew())
    if instanced:
        mel.set_base_material_usage(mat, ue.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES, True)
        mel.set_base_material_usage(mat, ue.MaterialUsage.MATUSAGE_NANITE, True)
    node = graph_nodes(mat)
    def output(expr, pin, prop):
        if not mel.connect_material_property(expr, pin, prop):
            raise RuntimeError("Cannot wire material " + name)
    mp = ue.MaterialProperty
    shade = node(ue.MaterialExpressionConstant3Vector,-630,-145)
    shade.constant = ue.LinearColor(*spec["color"],1)
    family = spec["family"]
    if family=="Panorama":
        mat.set_editor_property("shading_model",ue.MaterialShadingModel.MSM_UNLIT)
        mat.set_editor_property("is_sky",True)
        view = node(ue.MaterialExpressionCameraVectorWS,-900,0)
        direction = node(ue.MaterialExpressionMultiply,-710,0)
        direction.set_editor_property("const_b",-1.)
        mel.connect_material_expressions(view,"",direction,"A")
        sky = node(ue.MaterialExpressionTextureSample,-480,0)
        sky.texture = textures["BasinDaylight"]
        sky.sampler_type = ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
        mel.connect_material_expressions(direction,"",sky,"UVs")
        output(sky,"RGB",mp.MP_EMISSIVE_COLOR)
    elif family in ("Stencil","Scars"):
        mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_MASKED)
        mat.set_editor_property("opacity_mask_clip_value", .38)
        stamp = node(ue.MaterialExpressionTextureSample,-450,50)
        stamp.texture = textures[family]
        output(stamp,"RGB",mp.MP_BASE_COLOR)
        output(stamp,"A",mp.MP_OPACITY_MASK)
    elif family:
        def sample(suffix, ypos, sampler):
            expr = node(ue.MaterialExpressionTextureSample,-650,ypos)
            expr.texture = textures[family+"_"+suffix]
            expr.sampler_type = sampler
            return expr
        st = ue.MaterialSamplerType
        color = sample("Base",10,st.SAMPLERTYPE_COLOR)
        tint = node(ue.MaterialExpressionMultiply,-250,-40)
        mel.connect_material_expressions(color,"RGB",tint,"A")
        mel.connect_material_expressions(shade,"",tint,"B")
        diffuse = tint
        if name == "Sand":
            uv = node(ue.MaterialExpressionTextureCoordinate,-950,-350)
            uv.coordinate_index = 1
            survey = node(ue.MaterialExpressionTextureSample,-650,-390)
            survey.texture = textures["WashSurvey"]
            mel.connect_material_expressions(uv,"",survey,"UVs")
            diffuse = node(ue.MaterialExpressionMultiply,-65,-140)
            mel.connect_material_expressions(tint,"",diffuse,"A")
            mel.connect_material_expressions(survey,"RGB",diffuse,"B")
        output(diffuse,"",mp.MP_BASE_COLOR)
        normal = sample("Normal",290,st.SAMPLERTYPE_NORMAL)
        output(normal,"RGB",mp.MP_NORMAL)
        pack = sample("ORM",600,st.SAMPLERTYPE_MASKS)
        for pin, prop in [("R",mp.MP_AMBIENT_OCCLUSION),("G",mp.MP_ROUGHNESS),("B",mp.MP_METALLIC)]:
            output(pack,pin,prop)
    else:
        output(shade,"",mp.MP_BASE_COLOR)
        for i,(val, prop) in enumerate([(spec["metal"],mp.MP_METALLIC),(spec["rough"],mp.MP_ROUGHNESS)]):
            scalar = node(ue.MaterialExpressionConstant,-230,100+i*115)
            scalar.r = val
            output(scalar,"",prop)
        if spec["glow"]:
            glow = node(ue.MaterialExpressionConstant3Vector,-230,370)
            glow.constant = ue.LinearColor(*(c*spec["glow"] for c in spec["color"]),1)
            output(glow,"",mp.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat,False)
    return mat


def import_textures(files, shared):
    textures = {}
    for file in files:
        t = import_asset(file, shared)
        if file.stem == "WashSurvey":
            t.set_editor_property("address_x",ue.TextureAddress.TA_CLAMP)
            t.set_editor_property("address_y",ue.TextureAddress.TA_CLAMP)
        if file.stem.endswith("Normal"):
            t.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_NORMALMAP)
            t.set_editor_property("flip_green_channel", True)
            t.set_editor_property("srgb", False)
        if file.stem.endswith("ORM"):
            t.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_MASKS)
            t.set_editor_property("srgb", False)
        assets.save_loaded_asset(t)
        textures[file.stem] = t

    return textures
