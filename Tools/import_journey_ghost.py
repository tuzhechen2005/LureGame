"""Build the two named fish variants, pursuit wake and surface break in Unreal."""
from pathlib import Path
import unreal as u

ROOT = '/Game/Fishing/JourneyFish/'
lib = u.MaterialEditingLibrary


def material(name, mode=u.BlendMode.BLEND_OPAQUE):
    if u.EditorAssetLibrary.does_asset_exist(ROOT + name):
        mat = u.load_asset(ROOT + name)
    else:
        mat = u.AssetToolsHelpers.get_asset_tools().create_asset(
            name, ROOT.rstrip('/'), u.Material, u.MaterialFactoryNew())
    assert mat, name
    lib.delete_all_material_expressions(mat)
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('blend_mode', mode)
    return mat


def node(kind, x, y, **properties):
    result = lib.create_material_expression(current, kind, x, y)
    for key, value in properties.items():
        result.set_editor_property(key, value)
    return result


def link(source, prop, output=''):
    assert lib.connect_material_property(source, output, prop), prop


def shader(code, output_type, y, **sources):
    inputs = []
    for name in sources:
        item = u.CustomInput()
        item.set_editor_property('input_name', name)
        inputs.append(item)
    result = node(u.MaterialExpressionCustom, -440, y, inputs=inputs, output_type=output_type, code=code)
    for name, source in sources.items():
        src, channel = source if isinstance(source, tuple) else (source, '')
        assert lib.connect_material_expressions(src, channel, result, name), name
    return result


def save():
    lib.recompile_material(current)
    assert u.EditorAssetLibrary.save_loaded_asset(current, False)
    u.log('JOURNEY_VARIANT ' + current.get_name())


# The atlas made by build_journey_fish.py uses its last strip for the eyes,
# mouth and gills. FBX import reverses UV.y. Keep the colour of those details.
for species, name in [('Pike', 'M_GhostPike'), ('Bass', 'M_KingTail')]:
    ghost = species == 'Pike'
    current = material(name, u.BlendMode.BLEND_OPAQUE if ghost else u.BlendMode.BLEND_MASKED)
    uv = node(u.MaterialExpressionTextureCoordinate, -850, -200)
    skin = node(u.MaterialExpressionTextureSample, -850, 0,
                texture=u.load_asset(ROOT + 'T_' + species + '_Skin'),
                sampler_type=u.MaterialSamplerType.SAMPLERTYPE_COLOR)
    normal = node(u.MaterialExpressionTextureSample, -850, 340,
                  texture=u.load_asset(ROOT + 'T_' + species + '_N'),
                  sampler_type=u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    if ghost:
        pearl = shader("""
            float luma = dot(Pigment, float3(0.25, 0.64, 0.11));
            float3 ice = lerp(float3(0.16, 0.28, 0.35), float3(1.0, 0.98, 0.90), sqrt(luma));
            return lerp(Pigment, ice, smoothstep(0.072, 0.093, Atlas.y));
        """, u.CustomMaterialOutputType.CMOT_FLOAT3, 0, Atlas=uv, Pigment=(skin, 'RGB'))
        link(pearl, u.MaterialProperty.MP_BASE_COLOR)
    else:
        # Only this fish's movable caudal fin uses the cutout. A notch crosses
        # the upper lobe and terminates between two of its twenty fin rays.
        notch = shader("""
            float ray = (Atlas.x - 0.01) / 0.98;
            float reach = (0.25 - Atlas.y) / 0.155;
            float edge = 0.94 - 0.56*saturate(1.0 - abs(ray - 0.72)*3.5)
                       - 0.16*saturate(1.0 - abs(ray - 0.58)*13.0);
            edge += 0.038*sin(ray * 125.664);
            return step(reach, edge);
        """, u.CustomMaterialOutputType.CMOT_FLOAT1, -180, Atlas=uv)
        link(notch, u.MaterialProperty.MP_OPACITY_MASK)
        link(skin, u.MaterialProperty.MP_BASE_COLOR, 'RGB')
    link(normal, u.MaterialProperty.MP_NORMAL, 'RGB')
    link(node(u.MaterialExpressionConstant, -260, 250, r=0.31), u.MaterialProperty.MP_ROUGHNESS)
    link(node(u.MaterialExpressionConstant, -260, 350, r=0.52), u.MaterialProperty.MP_SPECULAR)
    save()

# A single translucent surface patch follows a real fish. Its axis is the
# swimming heading. Distance below the surface attenuates both back and wake.
current = material('M_PursuitShadow', u.BlendMode.BLEND_TRANSLUCENT)
current.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
uv = node(u.MaterialExpressionTextureCoordinate, -850, -160)
beat = node(u.MaterialExpressionScalarParameter, -850, 40, parameter_name='Beat', default_value=0.0)
power = node(u.MaterialExpressionScalarParameter, -850, 240, parameter_name='Strength', default_value=0.0)
water = shader("""
    float x = (Patch.x - 0.55)*1.75;
    float y = (Patch.y - 0.5)*1.1;
    float side = abs(y - 0.058*Beat*saturate(-x*2.2));
    float taper = smoothstep(-0.47, 0.17, x) * (1.0 - smoothstep(0.18, 0.40, x));
    float blur = lerp(0.11, 0.042, Strength);
    float back = 1.0 - smoothstep(0.0, blur, side - 0.132*taper);
    back *= smoothstep(-0.58, -0.43, x) * (1.0 - smoothstep(0.32, 0.43, x));
    float tail = (1.0 - smoothstep(0.0, blur, side - 0.57*(-x-0.39))) *
                 smoothstep(-0.61, -0.52, x) * (1.0 - smoothstep(-0.48, -0.36, x));
    float flank = abs(abs(y) - (0.055 + (0.32-x)*0.34 + 0.009*sin(26.0*x + Beat)));
    float crest = (1.0 - smoothstep(0.0, 0.047, flank)) * smoothstep(-0.85, -0.17, x)
                  * (1.0 - smoothstep(0.17, 0.34, x)) * Strength;
    float trace = abs(abs(y) - (0.11 + (0.16-x)*0.40 + 0.014*sin(18*x-Beat)));
    crest += 0.48*(1.0 - smoothstep(0.0, 0.035, trace))*smoothstep(-0.78,-0.19,x)
              *(1.0-smoothstep(-0.18,0.15,x))*Strength;
    float shade = max(back, tail);
    return float4(lerp(float3(0.001,0.004,0.004),float3(1.25,1.65,1.48),saturate(crest)),
                  Strength * max(0.94*shade, 0.86*crest));
""", u.CustomMaterialOutputType.CMOT_FLOAT4, 0, Patch=uv, Beat=beat, Strength=power)
for colour, prop in [(True, u.MaterialProperty.MP_EMISSIVE_COLOR), (False, u.MaterialProperty.MP_OPACITY)]:
    mask = node(u.MaterialExpressionComponentMask, -200, 0 if colour else 190,
                r=colour, g=colour, b=colour, a=not colour)
    assert lib.connect_material_expressions(water, '', mask, '')
    link(mask, prop)
save()

# A thin translucent rim and irregular vents prevent the water sheet from
# reading as a solid object at a grazing angle. Motion comes from ShoreWater.
current = material('M_StrikeCrown', u.BlendMode.BLEND_TRANSLUCENT)
current.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
uv = node(u.MaterialExpressionTextureCoordinate, -850, -160)
sheet = shader("""
    float x = RimUV.x * 69.115;
    float t = saturate(1.0 - RimUV.y);
    float film = sin(4*x+5*t) + 0.64*cos(13*x-4*t) + 0.32*sin(21*x+27*t);
    float holes = smoothstep(-1.1, 0.1, film + 1.0 - 1.45*t);
    float foam = saturate(smoothstep(0.64,1.0,t) + 0.31*film + 0.31);
    float3 colour = lerp(float3(0.16,0.38,0.35),float3(2.1,2.55,2.38),foam);
    float alpha = saturate(holes * (0.22 + 0.48*foam) + 0.53*smoothstep(0.925,1.0,t));
    return float4(colour, alpha);
""", u.CustomMaterialOutputType.CMOT_FLOAT4, 0, RimUV=uv)
for colour, prop in [(True, u.MaterialProperty.MP_EMISSIVE_COLOR), (False, u.MaterialProperty.MP_OPACITY)]:
    mask = node(u.MaterialExpressionComponentMask, -200, 0 if colour else 190,
                r=colour, g=colour, b=colour, a=not colour)
    assert lib.connect_material_expressions(sheet, '', mask, '')
    link(mask, prop)
save()
options = u.FbxImportUI()
options.import_mesh = True
options.import_as_skeletal = False
options.import_materials = False
options.import_textures = False
data = options.static_mesh_import_data
data.combine_meshes = True
data.auto_generate_collision = False
data.generate_lightmap_u_vs = False
data.convert_scene = False
data.convert_scene_unit = True
data.normal_import_method = u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
task = u.AssetImportTask()
task.filename = str(Path(u.Paths.project_dir()).resolve()/'ArtSource'/'PondSpray'/'SM_StrikeCrown.fbx')
task.destination_path = ROOT.rstrip('/')
task.destination_name = 'SM_StrikeCrown'
task.automated = True
task.replace_existing = True
task.replace_existing_settings = True
task.save = True
task.options = options
u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
crown = u.load_asset(ROOT+'SM_StrikeCrown')
assert isinstance(crown, u.StaticMesh)
crown.set_material(0, current)
assert u.EditorAssetLibrary.save_loaded_asset(crown, False)
u.log('JOURNEY_CROWN '+str(crown.get_bounding_box()))
u.log('JOURNEY_VARIANTS_COMPLETE')
