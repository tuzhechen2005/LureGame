"""Import the two Blender shore meshes and their materials into the existing lake project."""
from pathlib import Path
import unreal as u

SRC = Path(u.Paths.project_dir()).resolve()/'ArtSource'/'JourneyCover'
DEST = '/Game/Fishing/JourneyCover'
u.EditorAssetLibrary.make_directory(DEST)
assets = u.AssetToolsHelpers.get_asset_tools()
lib = u.MaterialEditingLibrary

def surface(label,low,high,roughness):
    name='M_Cove'+label
    material=u.load_asset(DEST+'/'+name) or assets.create_asset(name,DEST,u.Material,u.MaterialFactoryNew())
    lib.delete_all_material_expressions(material)
    material.set_editor_property('two_sided',True)
    material.set_editor_property('used_with_instanced_static_meshes',True)
    # Each stalk carries a stable colour blend in U. V darkens the leaf base.
    uv=lib.create_material_expression(material,u.MaterialExpressionTextureCoordinate,-700,0)
    color=lib.create_material_expression(material,u.MaterialExpressionCustom,-420,0)
    src=u.CustomInput()
    src.set_editor_property('input_name','BladeUV')
    color.set_editor_property('inputs',[src])
    color.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
    color.set_editor_property('code',f'return lerp(float3{low},float3{high},saturate(BladeUV.x))*(1.12-0.48*saturate(BladeUV.y));')
    assert lib.connect_material_expressions(uv,'',color,'BladeUV')
    assert lib.connect_material_property(color,'',u.MaterialProperty.MP_BASE_COLOR)
    for i,(value,prop) in enumerate([(roughness,u.MaterialProperty.MP_ROUGHNESS),(.22,u.MaterialProperty.MP_SPECULAR)]):
        node=lib.create_material_expression(material,u.MaterialExpressionConstant,-210,220+i*110)
        node.set_editor_property('r',value)
        assert lib.connect_material_property(node,'',prop)
    lib.recompile_material(material)
    assert u.EditorAssetLibrary.save_loaded_asset(material)
    return material

mats={
    'Bark':u.load_asset('/Game/LureArt/M_PBR_tree_small_02_trunk'),
    'Crevice':surface('Crevice',(.018,.010,.006),(.043,.024,.011),.93),
    'Heartwood':surface('Heartwood',(.15,.073,.032),(.38,.23,.122),.82),
    'Reed':surface('Reed',(.038,.087,.020),(.28,.27,.067),.79),
    'Plume':surface('Plume',(.19,.09,.045),(.61,.43,.22),.86),
}
assert all(mats.values())
for name in ('SM_BaySnag','SM_ReedBeds'):
    opt=u.FbxImportUI()
    opt.import_mesh=True
    opt.import_as_skeletal=False
    opt.import_materials=False
    opt.import_textures=False
    data=opt.static_mesh_import_data
    data.combine_meshes=True
    data.auto_generate_collision=False
    data.generate_lightmap_u_vs=False
    data.convert_scene=False
    data.convert_scene_unit=True
    data.normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    task=u.AssetImportTask()
    task.filename=str(SRC/(name+'.fbx'))
    task.destination_path=DEST
    task.destination_name=name
    task.automated=True
    task.replace_existing=True
    task.replace_existing_settings=True
    task.options=opt
    task.save=True
    assets.import_asset_tasks([task])
    mesh=u.load_asset(DEST+'/'+name)
    assert isinstance(mesh,u.StaticMesh)
    for idx,slot in enumerate(mesh.static_materials):
        mesh.set_material(idx,mats[str(slot.material_slot_name)])
    bounds=mesh.get_bounding_box()
    assert 460 < bounds.max.x-bounds.min.x < 1400,(name,bounds)
    assert u.EditorAssetLibrary.save_loaded_asset(mesh)
    u.log('JOURNEY_COVER '+name+' '+str(bounds))
u.log('JOURNEY_COVER_COMPLETE')
