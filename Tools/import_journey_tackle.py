"""Import SK_JourneyRig on the existing first person skeleton, including the new right-arm animation."""
from pathlib import Path
import unreal as u

root=Path(u.Paths.project_dir()).resolve()
dest='/Game/FirstPerson/Journey'
base='/Game/FirstPerson/AuthoredLegacy/'
assets=u.AssetToolsHelpers.get_asset_tools()
lib=u.MaterialEditingLibrary
ed=u.EditorAssetLibrary
ed.make_directory(dest)
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
u.SystemLibrary.execute_console_command(world,'Interchange.FeatureFlags.Import.FBX 0')
old=u.load_asset(base+'SK_AuthoredFishingRig')
skeleton=old.get_editor_property('skeleton')
assert skeleton
task=u.AssetImportTask()
task.filename=str(root/'ArtSource'/'JourneyTackle'/'SK_JourneyRig.fbx')
task.destination_path=dest
task.destination_name='SK_JourneyRig'
task.automated=True
task.replace_existing=True
task.save=False
options=u.FbxImportUI()
options.import_mesh=True
options.import_as_skeletal=True
options.mesh_type_to_import=u.FBXImportType.FBXIT_SKELETAL_MESH
options.skeleton=skeleton
options.automated_import_should_detect_type=False
options.import_materials=False
options.import_textures=False
options.import_animations=False
options.create_physics_asset=False
task.options=options
assets.import_asset_tasks([task])
mesh=next(item for item in (u.load_asset(path) for path in task.imported_object_paths) if isinstance(item,u.SkeletalMesh))
assert mesh.get_editor_property('skeleton')==skeleton
assert mesh.get_path_name()==dest+'/SK_JourneyRig.SK_JourneyRig'

# The old motion held its right elbow inboard. Use the matching re-keyed
# sequence so the gameplay pose and the source preview are the same.
motion=u.AssetImportTask()
motion.filename=str(root/'ArtSource'/'JourneyTackle'/'A_JourneyReel.fbx')
motion.destination_path=dest
motion.destination_name='A_JourneyReel'
motion.automated=True
motion.replace_existing=True
motion.save=False
opts=u.FbxImportUI()
opts.import_mesh=False
opts.import_animations=True
opts.skeleton=skeleton
opts.mesh_type_to_import=u.FBXImportType.FBXIT_ANIMATION
opts.automated_import_should_detect_type=False
motion.options=opts
assets.import_asset_tasks([motion])
animation=next(item for item in (u.load_asset(path) for path in motion.imported_object_paths) if isinstance(item,u.AnimSequence))
assert animation.get_path_name()==dest+'/A_JourneyReel.A_JourneyReel'
assert animation.get_editor_property('skeleton')==skeleton
assert 1.99<animation.get_play_length()<2.01
assert ed.save_loaded_asset(animation,only_if_is_dirty=False)

def material(tag,color,roughness,metal,knit=False):
 name='M_'+tag
 path=dest+'/'+name
 m=u.load_asset(path) if ed.does_asset_exist(path) else assets.create_asset(name,dest,u.Material,u.MaterialFactoryNew())
 lib.delete_all_material_expressions(m)
 m.set_editor_property('used_with_skeletal_mesh',True)
 def node(t,x,y):
  return lib.create_material_expression(m,t,x,y)
 if knit:
  coord=node(u.MaterialExpressionPreSkinnedPosition,-930,-220)
  interp=node(u.MaterialExpressionVertexInterpolator,-740,-220)
  assert lib.connect_material_expressions(coord,'',interp,'VS')
  dye=node(u.MaterialExpressionCustom,-430,-220)
  # Two crossed threads, filtered at glancing angles to prevent flicker.
  code=('float3 pt=P*19.;float3 deriv=fwidth(pt);'
        'float mixin=1.-smoothstep(1.,3.,max(deriv.x,max(deriv.y,deriv.z)));'
        'float knit=sin(pt.x+pt.z)*sin(pt.y-pt.z);'
        'return float3'+str(color)+'*(1.+.25*knit*mixin);')
  dye.set_editor_property('code',code)
  dye.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
  inp=u.CustomInput();inp.set_editor_property('input_name','P')
  dye.set_editor_property('inputs',[inp])
  assert lib.connect_material_expressions(interp,'',dye,'P')
 else:
  dye=node(u.MaterialExpressionConstant3Vector,-440,-220)
  dye.set_editor_property('constant',u.LinearColor(*color,1))
 assert lib.connect_material_property(dye,'',u.MaterialProperty.MP_BASE_COLOR)
 for y,value,p in [(45,roughness,u.MaterialProperty.MP_ROUGHNESS),(215,metal,u.MaterialProperty.MP_METALLIC)]:
  f=node(u.MaterialExpressionConstant,-350,y);f.set_editor_property('r',value)
  lib.connect_material_property(f,'',p)
 lib.recompile_material(m)
 assert ed.save_loaded_asset(m,only_if_is_dirty=False)
 return m

mats={
 'OliveJacket':material('JT_Jacket',(.026,.185,.186),.72,.0,True),
 'JT_Cork':u.load_asset('/Game/LureArt/M_PBR_Cork'),
 'JT_Obsidian':material('JT_Obsidian',(.055,.074,.082),.22,.52),
 'JT_Titanium':material('JT_Titanium',(.5,.57,.61),.23,.73),
 'JT_Brass':material('JT_Brass',(.86,.455,.124),.26,.67),
 'JT_Braid':material('JT_Braid',(.31,.72,.54),.42,.13),
 'JT_Grip':material('JT_Grip',(.028,.039,.038),.59,.06),
 'JT_Fabric':material('JT_Fabric',(.115,.164,.146),.76,.0,True),
 'JT_Suede':material('JT_Suede',(.048,.068,.064),.64,.0,True),
 'JT_Stitch':material('JT_Stitch',(.93,.342,.056),.66,.0)
}
slots=mesh.get_editor_property('materials')
for i,slot in enumerate(slots):
 name=str(slot.material_slot_name)
 u.log('JOURNEY_TACKLE_SLOT '+name)
 assert name in mats and mats[name],name
 slot.material_interface=mats[name];slots[i]=slot
mesh.set_editor_property('materials',slots)
assert all(slot.material_interface for slot in mesh.get_editor_property('materials'))
assert ed.save_loaded_asset(mesh,only_if_is_dirty=False)
component=u.new_object(u.SkeletalMeshComponent)
component.set_skeletal_mesh_asset(mesh)
for bone in ['hand_r','hand_l','FP_Rod','FP_Crank','FP_Tip','FP_Aim','FP_View','FP_Up']:
 assert component.get_bone_index(bone)>=0,bone
u.log('JOURNEY_TACKLE_IMPORTED bones='+str(component.get_num_bones())+' materials='+str(len(slots))+' animation='+animation.get_path_name())
