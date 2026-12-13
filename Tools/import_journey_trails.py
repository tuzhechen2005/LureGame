"""Import the trail assets without changing the original shore or the authored map."""
import unreal as u
from pathlib import Path
D='/Game/Fishing/Trails'
SRC=Path(u.Paths.project_dir()).resolve()/'ArtSource'/'Trails'
assets=u.AssetToolsHelpers.get_asset_tools()
lib=u.MaterialEditingLibrary
editor=u.EditorAssetLibrary
editor.make_directory(D)

def surface(name,base,rough=.78,leaves=False):
    m=editor.load_asset(D+'/'+name) if editor.does_asset_exist(D+'/'+name) else assets.create_asset(name,D,u.Material,u.MaterialFactoryNew())
    m.set_editor_property('used_with_instanced_static_meshes',True)
    m.set_editor_property('two_sided',leaves)
    lib.delete_all_material_expressions(m)
    rgb=lib.create_material_expression(m,u.MaterialExpressionConstant3Vector,-220,0)
    rgb.set_editor_property('constant',u.LinearColor(*base,1))
    assert lib.connect_material_property(rgb,'',u.MaterialProperty.MP_BASE_COLOR)
    r=lib.create_material_expression(m,u.MaterialExpressionConstant,-220,180)
    r.set_editor_property('r',rough)
    assert lib.connect_material_property(r,'',u.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(m)
    assert editor.save_loaded_asset(m)
    return m

def ground():
    path=D+'/M_Watershed'
    if editor.does_asset_exist(path):return editor.load_asset(path)
    m=editor.duplicate_asset('/Game/LureArt/M_Shore',path)
    base=lib.get_material_property_input_node(m,u.MaterialProperty.MP_BASE_COLOR)
    uv=lib.create_material_expression(m,u.MaterialExpressionTextureCoordinate,-290,-180)
    tint=lib.create_material_expression(m,u.MaterialExpressionCustom,-60,0)
    pins=[]
    for name in ['Soil','TrailUV']:
        pin=u.CustomInput()
        pin.set_editor_property('input_name',name)
        pins.append(pin)
    tint.set_editor_property('inputs',pins)
    tint.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
    tint.set_editor_property('code',"""
float dry = smoothstep(0.21, 0.39, TrailUV.x + clamp(Soil.g - .08,-.07,.06));
float3 moss = Soil * float3(.65,.93,.58);
float3 path = Soil * float3(1.30,1.12,.85) + float3(.022,.012,.006);
return lerp(Soil, lerp(path,moss,dry), (1.0-TrailUV.y) * smoothstep(.002,.035,1.0-TrailUV.y));
""")
    assert lib.connect_material_expressions(base,'RGB',tint,'Soil')
    assert lib.connect_material_expressions(uv,'',tint,'TrailUV')
    assert lib.connect_material_property(tint,'',u.MaterialProperty.MP_BASE_COLOR)
    lib.recompile_material(m)
    assert editor.save_loaded_asset(m)
    return m

mats={
 'Timber':u.load_asset('/Game/LureArt/M_PBR_tree_small_02_trunk'),
 'Paint':surface('M_Amber',(.92,.18,.016),.51),
 'Bone':surface('M_Bone',(.85,.86,.66)),
 'Brass':surface('M_Brass',(.14,.069,.022),.33),
 'Fern':surface('M_Fern',(.058,.162,.017),.76,True),
 'Stem':surface('M_Stem',(.16,.20,.032),.85,True)
}
surface('M_Blue',(.018,.40,.87),.51)
mat=ground()
for name in ['SM_Watershed','SM_Blaze','SM_Fronds']:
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
    task.destination_path=D
    task.destination_name=name
    task.automated=True
    task.replace_existing=True
    task.replace_existing_settings=True
    task.options=opt
    task.save=True
    assets.import_asset_tasks([task])
    mesh=u.load_asset(D+'/'+name)
    assert isinstance(mesh,u.StaticMesh)
    for idx,slot in enumerate(mesh.static_materials):
        mesh.set_material(idx,mat if name=='SM_Watershed' else mats[str(slot.material_slot_name)])
    assert editor.save_loaded_asset(mesh)
    u.log('JOURNEY_TRAIL '+name+' '+str(mesh.get_bounding_box())+' '+str([str(s.material_slot_name) for s in mesh.static_materials]))
u.log('JOURNEY_TRAILS_COMPLETE')
