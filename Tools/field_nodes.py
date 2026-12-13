"""Rebuild game-side seasonal materials and static meshes from ArtSource/Field.
Leaves, lake and soil have independent assets. The original map is never resaved.
"""
import unreal as u
from pathlib import Path
src=Path(u.Paths.project_dir()).resolve()/'ArtSource'/'Field'
D='/Game/Fishing/Field'
lib=u.MaterialEditingLibrary
ed=u.EditorAssetLibrary
at=u.AssetToolsHelpers.get_asset_tools()
ed.make_directory(D)
P=u.MaterialProperty
def save(x):
    assert ed.save_loaded_asset(x,only_if_is_dirty=False)
def asset(name):
    return D+'/'+name
def create(name):
    path=asset(name)
    if ed.does_asset_exist(path):
        m=ed.load_asset(path)
        lib.delete_all_material_expressions(m)
    else:m=at.create_asset(name,D,u.Material,u.MaterialFactoryNew())
    return m
def dup(name,original):
    path=asset(name)
    return ed.load_asset(path) if ed.does_asset_exist(path) else ed.duplicate_asset(original,path)
def imported(file,name,options=None):
    path=asset(name)
    if ed.does_asset_exist(path) and not (options and '-FieldMeshUpdate' in u.SystemLibrary.get_command_line()):
        return ed.load_asset(path)
    task=u.AssetImportTask()
    task.filename=str(src/file)
    task.destination_path=D
    task.destination_name=name
    task.automated=True
    task.replace_existing=True
    task.replace_existing_settings=True
    task.save=True
    if options:task.options=options
    at.import_asset_tasks([task])
    u.log('FIELD_SOURCE '+str(task.imported_object_paths))
    assert ed.does_asset_exist(path),path
    return ed.load_asset(path)
def node(m,kind,x=-560,y=0,**settings):
    n=lib.create_material_expression(m,getattr(u,'MaterialExpression'+kind),x,y)
    for k,v in settings.items():n.set_editor_property(k,v)
    return n
def link(source,dest,label):
    if isinstance(source,tuple):s,out=source
    else:s,out=source,''
    assert lib.connect_material_expressions(s,out,dest,label),(str(s),str(dest),label)
def prop(n,p,out=''):
    assert lib.connect_material_property(n,out,p),(str(n),p)
def code(m,label,text,num=3,**inputs):
    existing=next((n for n in lib.get_material_expressions(m) if isinstance(n,u.MaterialExpressionCustom)
             and n.get_editor_property('description')==label),None)
    n=existing or node(m,'Custom',-240,0)
    n.set_editor_property('description',label)
    n.set_editor_property('code',text)
    n.set_editor_property('output_type',getattr(u.CustomMaterialOutputType,'CMOT_FLOAT'+str(num)))
    pins=[]
    for k in inputs:
        p=u.CustomInput();p.set_editor_property('input_name',k);pins.append(p)
    n.set_editor_property('inputs',pins)
    for k,v in inputs.items():link(v,n,k)
    return n
def sample(m,t,kind='COLOR',coords=None):
    n=node(m,'TextureSample',texture=t,sampler_type=getattr(u.MaterialSamplerType,'SAMPLERTYPE_'+kind))
    if coords:link(coords,n,'UVs')
    return n
def num(m,x):return node(m,'Constant',r=x)
def param(m,k,x):return node(m,'ScalarParameter',parameter_name=k,default_value=x)
def vec(m,v):return node(m,'Constant3Vector',constant=u.LinearColor(*v,1))
def pos(m):return node(m,'WorldPosition')
def finish(m):
    lib.layout_material_expressions(m);lib.recompile_material(m);save(m)
    u.log('FIELD_MATERIAL '+m.get_name())
