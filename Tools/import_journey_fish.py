"""Use the authored centimetre pivots and material atlases without auto materials."""
from pathlib import Path
import unreal as ue

ROOT=Path(__file__).resolve().parents[1]/'ArtSource'/'JourneyFish'
DST='/Game/Fishing/JourneyFish'
assets=ue.AssetToolsHelpers.get_asset_tools()
lib=ue.EditorAssetLibrary
ml=ue.MaterialEditingLibrary
lib.make_directory(DST)

def import_asset(name,ext,options=None):
    task=ue.AssetImportTask()
    task.filename=str(ROOT/(name+ext))
    task.destination_path=DST
    task.destination_name=name
    task.automated=True
    task.replace_existing=True
    task.replace_existing_settings=True
    task.save=True
    if options:task.options=options
    assets.import_asset_tasks([task])
    asset=ue.load_asset(DST+'/'+name)
    assert asset,name
    return asset

def create_material(species):
    name='M_'+species
    m=ue.load_asset(DST+'/'+name) if lib.does_asset_exist(DST+'/'+name) else assets.create_asset(name,DST,ue.Material,ue.MaterialFactoryNew())
    assert m,name
    ml.delete_all_material_expressions(m)
    m.set_editor_property('two_sided',True)
    for suffix,normal,prop,y in [('_Skin',False,ue.MaterialProperty.MP_BASE_COLOR,0),('_N',True,ue.MaterialProperty.MP_NORMAL,340)]:
        tex=import_asset('T_'+species+suffix,'.tga')
        tex.set_editor_property('srgb',not normal)
        tex.set_editor_property('compression_settings',ue.TextureCompressionSettings.TC_NORMALMAP if normal else ue.TextureCompressionSettings.TC_DEFAULT)
        assert lib.save_loaded_asset(tex,False)
        node=ml.create_material_expression(m,ue.MaterialExpressionTextureSample,-500,y)
        node.set_editor_property('texture',tex)
        node.set_editor_property('sampler_type',ue.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else ue.MaterialSamplerType.SAMPLERTYPE_COLOR)
        assert ml.connect_material_property(node,'RGB',prop)
    for i,(value,prop) in enumerate([(.34,ue.MaterialProperty.MP_ROUGHNESS),(.51,ue.MaterialProperty.MP_SPECULAR)]):
        node=ml.create_material_expression(m,ue.MaterialExpressionConstant,-200,160+i*86)
        node.set_editor_property('r',value)
        assert ml.connect_material_property(node,'',prop)
    ml.recompile_material(m)
    assert lib.save_loaded_asset(m,False)
    return m

for species in ['Bass','Pike','Trout']:
    material=create_material(species)
    for part in ['Body','Tail']:
        name='SM_'+species+part
        opts=ue.FbxImportUI()
        opts.import_mesh=True
        opts.import_as_skeletal=False
        opts.mesh_type_to_import=ue.FBXImportType.FBXIT_STATIC_MESH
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
        data.normal_import_method=ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
        mesh=import_asset(name,'.fbx',opts)
        assert isinstance(mesh,ue.StaticMesh) and len(mesh.static_materials)==1
        mesh.set_material(0,material)
        box=mesh.get_bounding_box()
        if part=='Body':assert -37<box.min.x<-21 and 20<box.max.x<36,(name,box)
        else:assert -14<box.min.x<-6 and 0<box.max.x<2,(name,box)
        assert lib.save_loaded_asset(mesh,False)
        ue.log('JOURNEY_FISH '+name+' '+str(box))
ue.log('JOURNEY_FISH_IMPORT_COMPLETE')
