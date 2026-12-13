"""Use -FieldBodyOnly to update six articulated parts, -RestoreJourneyBody to revert."""
from pathlib import Path
import json
import unreal as u

SRC=Path(__file__).resolve().parents[1]/'ArtSource'/'JourneyAngler'
DST='/Game/Fishing/JourneyAngler'
assets=u.AssetToolsHelpers.get_asset_tools()
lib=u.EditorAssetLibrary
ml=u.MaterialEditingLibrary
lib.make_directory(DST)

def bring(name,ext,options=None):
    path=SRC/(name+ext)
    assert path.is_file(),path
    task=u.AssetImportTask()
    task.filename=str(path)
    task.destination_path=DST
    task.destination_name=name
    task.automated=True
    task.replace_existing=True
    task.replace_existing_settings=True
    task.save=not (field or restore)
    if options:task.options=options
    assets.import_asset_tasks([task])
    if field or restore:
        assert any(str(p).split('.')[0]==DST+'/'+name for p in task.imported_object_paths),name
    item=u.load_asset(DST+'/'+name)
    assert item,(name,task.imported_object_paths)
    return item

args=u.SystemLibrary.get_command_line().lower().split()
field='-fieldbodyonly' in args
restore='-restorejourneybody' in args
assert not (field and restore)
if field:SRC=SRC/'Field'
records=json.loads((SRC/'angler.json').read_text(encoding='utf8'))
if field or restore:
    allowed={'SM_Angler'+tag for tag in ('Body','Head','Upper','Fore','Thigh','Shin')}
    if restore:records=[r for r in records if r['name'] in allowed]
    assert len(records)==len(allowed) and {r['name'] for r in records}==allowed
    for entry in records:
        name=entry['name']
        assert (SRC/(name+'.fbx')).is_file(),name
        assert lib.does_asset_exist(DST+'/'+name),name
else:
    assert len(records)==12

# Preserve the live Field colour graph, textures and all accessory meshes.
target=DST+'/M_JourneyAngler'
mat=u.load_asset(target) if lib.does_asset_exist(target) else None
base=ml.get_material_property_input_node(mat,u.MaterialProperty.MP_BASE_COLOR) if mat else None
tinted=isinstance(base,u.MaterialExpressionCustom) and base.get_editor_property('description')=='Field jacket olive'
if field or restore:
    assert isinstance(mat,u.Material),target
    u.log('FIELD_BODY_MATERIAL existing='+mat.get_path_name()+' olive='+str(tinted))
elif not tinted:
    if not mat:mat=assets.create_asset('M_JourneyAngler',DST,u.Material,u.MaterialFactoryNew())
    assert isinstance(mat,u.Material)
    ml.delete_all_material_expressions(mat)
    for index,label in enumerate(('T_AnglerCloth','T_AnglerRM')):
        texture=bring(label,'.png')
        texture.set_editor_property('srgb',index==0)
        texture.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_MASKS if index else u.TextureCompressionSettings.TC_DEFAULT)
        assert lib.save_loaded_asset(texture,False)
        node=ml.create_material_expression(mat,u.MaterialExpressionTextureSample,-420,360*index)
        node.set_editor_property('texture',texture)
        node.set_editor_property('sampler_type',u.MaterialSamplerType.SAMPLERTYPE_MASKS if index else u.MaterialSamplerType.SAMPLERTYPE_COLOR)
        if not index:
            assert ml.connect_material_property(node,'RGB',u.MaterialProperty.MP_BASE_COLOR)
        else:
            assert ml.connect_material_property(node,'R',u.MaterialProperty.MP_ROUGHNESS)
            assert ml.connect_material_property(node,'G',u.MaterialProperty.MP_METALLIC)
    ml.recompile_material(mat)
    assert lib.save_loaded_asset(mat,False)
for entry in records:
    name=entry['name']
    opts=u.FbxImportUI()
    opts.import_mesh=True
    opts.import_as_skeletal=False
    opts.mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH
    opts.automated_import_should_detect_type=False
    opts.import_materials=False
    opts.import_textures=False
    opts.import_animations=False
    data=opts.static_mesh_import_data
    data.combine_meshes=True
    data.auto_generate_collision=False
    data.generate_lightmap_u_vs=False
    data.convert_scene=False
    data.convert_scene_unit=True
    data.force_front_x_axis=False
    data.transform_vertex_to_absolute=True
    data.normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    mesh=bring(name,'.fbx',opts)
    assert isinstance(mesh,u.StaticMesh) and len(mesh.static_materials)==1,name
    mesh.set_material(0,mat)
    assert mesh.get_material(0)==mat,name
    box=mesh.get_bounding_box()
    lo,hi=entry['minimum'],entry['maximum']
    # Runtime resolves handedness from crank bounds, never from a guessed
    # importer default. Axial stations and the joint origins must be exact.
    errors=[abs(box.min.x-lo[0]),abs(box.max.x-hi[0]),abs(box.min.z-lo[2]),
            abs(box.max.z-hi[2]),abs((box.max.y-box.min.y)-(hi[1]-lo[1]))]
    assert max(errors)<.2,(name,box,entry)
    assert lib.save_loaded_asset(mesh,False)
    u.log('JOURNEY_ANGLER '+name+' '+str(box))
if field or restore:
    u.log('FIELD_BODY_COMPLETE meshes=6 restored='+str(int(restore)))
else:
    u.log('JOURNEY_ANGLER_IMPORT_COMPLETE meshes=12')
