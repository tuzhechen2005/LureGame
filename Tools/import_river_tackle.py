"""Import the extended reel rig without changing the previous release's skeleton."""
from pathlib import Path
import unreal as u

root=Path(u.Paths.project_dir()).resolve()
dest='/Game/Fishing/RiverRig'

assets=u.AssetToolsHelpers.get_asset_tools()
lib=u.MaterialEditingLibrary
ed=u.EditorAssetLibrary
ed.make_directory(dest)
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
u.SystemLibrary.execute_console_command(world,'Interchange.FeatureFlags.Import.FBX 0')
previous=dest+'/SK_JourneyRig'
skeleton=ed.load_asset(previous).get_editor_property('skeleton') if ed.does_asset_exist(previous) else None
task=u.AssetImportTask()
task.filename=str(root/'ArtSource'/'RiverRig'/'SK_JourneyRig.fbx')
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
if skeleton is None:skeleton=mesh.get_editor_property('skeleton')
assert skeleton and skeleton.get_path_name().startswith(dest+'/')
assert ed.save_loaded_asset(skeleton,False)
assert mesh.get_editor_property('skeleton')==skeleton
assert mesh.get_path_name()==dest+'/SK_JourneyRig.SK_JourneyRig'

# The old motion held its right elbow inboard. Use the matching re-keyed
# sequence so the gameplay pose and the source preview are the same.
motion=u.AssetImportTask()
motion.filename=str(root/'ArtSource'/'RiverRig'/'A_JourneyReel.fbx')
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

slots=mesh.get_editor_property('materials')
assert len(slots)==10
for i,slot in enumerate(slots):
 name=str(slot.material_slot_name)
 mat=ed.load_asset('/Game/Fishing/FieldGear/M_Field_'+name)
 assert mat and mat.get_editor_property('used_with_skeletal_mesh'),name
 slot.material_interface=mat
 slots[i]=slot
mesh.set_editor_property('materials',slots)
assert ed.save_loaded_asset(mesh,False)
component=u.new_object(u.SkeletalMeshComponent)
component.set_skeletal_mesh_asset(mesh)
assert component.get_num_bones()==97,component.get_num_bones()
for bone in ['hand_r','hand_l','FP_Rod','FP_Crank','FP_Rotor','FP_Spool','FP_Tip','FP_Aim','FP_View','FP_Up']:
 assert component.get_bone_index(bone)>=0,bone
u.log('RIVER_RIG_IMPORTED bones='+str(component.get_num_bones())+' slots='+str(len(slots))+' animation='+animation.get_path_name())
