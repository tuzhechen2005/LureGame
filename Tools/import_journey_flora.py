"""Import the small pond plant meshes and shared atlas in Unreal Editor."""
from pathlib import Path
import unreal as u

SRC = Path(u.Paths.project_dir()).resolve()/'ArtSource'/'PondFlora'
DEST = '/Game/Fishing/PondFlora'
assets = u.AssetToolsHelpers.get_asset_tools()
catalog = u.EditorAssetLibrary
lib = u.MaterialEditingLibrary
catalog.make_directory(DEST)


def load(name, extension, options=None):
    task = u.AssetImportTask()
    task.filename = str(SRC/(name+extension))
    task.destination_path = DEST
    task.destination_name = name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = True
    if options:
        task.options = options
    assets.import_asset_tasks([task])
    result = u.load_asset(DEST+'/'+name)
    assert result, name
    return result


label = 'M_PondBotany'
mat = (u.load_asset(DEST+'/'+label) if catalog.does_asset_exist(DEST+'/'+label) else
       assets.create_asset(label, DEST, u.Material, u.MaterialFactoryNew()))
lib.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided', True)
mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
mat.set_editor_property('used_with_instanced_static_meshes', True)


def texture(label, compression, sampler, y):
    image = load('T_Pond_'+label, '.tga')
    image.set_editor_property('srgb', label == 'Skin')
    image.set_editor_property('compression_settings', compression)
    assert catalog.save_loaded_asset(image, False)
    node = lib.create_material_expression(mat, u.MaterialExpressionTextureSample, -980, y)
    node.set_editor_property('texture', image)
    node.set_editor_property('sampler_type', sampler)
    return node


skin = texture('Skin', u.TextureCompressionSettings.TC_DEFAULT,
               u.MaterialSamplerType.SAMPLERTYPE_COLOR, -180)
normal = texture('N', u.TextureCompressionSettings.TC_NORMALMAP,
                 u.MaterialSamplerType.SAMPLERTYPE_NORMAL, 160)
surface = texture('Surface', u.TextureCompressionSettings.TC_MASKS,
                  u.MaterialSamplerType.SAMPLERTYPE_MASKS, 510)

# A little variation between clumps in addition to the per-leaf pigmentation.
random = lib.create_material_expression(mat, u.MaterialExpressionPerInstanceRandom, -960, -400)
value = lib.create_material_expression(mat, u.MaterialExpressionLinearInterpolate, -620, -390)
value.set_editor_property('const_a', .82)
value.set_editor_property('const_b', 1.22)
assert lib.connect_material_expressions(random, '', value, 'Alpha')


def multiply(colour, channel, factor, factor_channel, x, y):
    product = lib.create_material_expression(mat, u.MaterialExpressionMultiply, x, y)
    assert lib.connect_material_expressions(colour, channel, product, 'A')
    assert lib.connect_material_expressions(factor, factor_channel, product, 'B')
    return product


leaf = multiply(skin, 'RGB', value, '', -320, -210)
transmitted = multiply(leaf, '', surface, 'G', -180, 250)
for source, channel, prop in [
    (leaf, '', u.MaterialProperty.MP_BASE_COLOR),
    (normal, 'RGB', u.MaterialProperty.MP_NORMAL),
    (transmitted, '', u.MaterialProperty.MP_SUBSURFACE_COLOR),
    (surface, 'R', u.MaterialProperty.MP_ROUGHNESS),
    (surface, 'B', u.MaterialProperty.MP_AMBIENT_OCCLUSION),
]:
    assert lib.connect_material_property(source, channel, prop), prop
lib.recompile_material(mat)
assert catalog.save_loaded_asset(mat, False)

for name, axis, low, high in [
    ('SM_LilyPads', 'x', 65, 125),
    ('SM_WaterLily', 'x', 14, 28),
    ('SM_BlueFlag', 'z', 78, 115),
    ('SM_SedgeFan', 'z', 36, 97),
    ('SM_StoneAster', 'z', 23, 56),
]:
    opts = u.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = False
    opts.mesh_type_to_import = u.FBXImportType.FBXIT_STATIC_MESH
    opts.automated_import_should_detect_type = False
    opts.import_materials = False
    opts.import_textures = False
    mesh_data = opts.static_mesh_import_data
    mesh_data.combine_meshes = True
    mesh_data.auto_generate_collision = False
    mesh_data.generate_lightmap_u_vs = False
    mesh_data.convert_scene = False
    mesh_data.convert_scene_unit = True
    mesh_data.normal_import_method = u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    mesh = load(name, '.fbx', opts)
    assert isinstance(mesh, u.StaticMesh) and len(mesh.static_materials)==1
    mesh.set_material(0, mat)
    bounds = mesh.get_bounding_box()
    assert low < getattr(bounds.max, axis)-getattr(bounds.min, axis) < high, (name, bounds)
    assert catalog.save_loaded_asset(mesh, False)
    u.log('POND_FLORA_IMPORT '+name+' '+str(bounds))
u.log('POND_FLORA_IMPORT_COMPLETE')
