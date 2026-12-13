"""Re-import the joined River FBX in a fresh Blender process.

Run with --background --factory-startup --python-exit-code 1. Uses the
actual exported triangles and weighs contact by digit, including joint
bases on the right hand. Blender's importer supplies the parent scale.
"""
import bpy
import numpy as np
from pathlib import Path
from mathutils.bvhtree import BVHTree
src = Path(__file__).resolve().parents[1]/'ArtSource'/'RiverRig'
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(src/'A_JourneyReel.fbx'),automatic_bone_orientation=False,anim_offset=0.0)
s=bpy.context.scene
rig=next(o for o in s.objects if o.type=='ARMATURE')
skin=next(o for o in s.objects if o.type=='MESH')
names=[g.name for g in skin.vertex_groups]
assert len(rig.data.bones) == 96
assert tuple(rig.animation_data.action.frame_range) == (1.,49.)
assert len([o for o in s.objects if o.type=='MESH'])==1
samples={f'{digit}_r':[] for digit in ('thumb','index','middle','ring','pinky')}
samples.update(thumb_l=[],index_l=[],middle_l=[])
parts={'r':set(),'l':set()}
verts={name:set() for name in samples}
for v in skin.data.vertices:
 for g in v.groups:
  name=names[g.group]
  if g.weight<.30:continue
  if name in ('FP_Rod','FP_Spool','FP_Rotor'):
   parts['r'].add(v.index)
  elif name=='FP_Crank':
   parts['l'].add(v.index)
  elif len(name.split('_'))==3:
   digit,index,side=name.split('_')
   key=digit+'_'+side
   if key in samples and (index=='03' or (side=='r' and index in ('01','02'))):
    verts[key].add(v.index)
faces={side:[] for side in parts}
for poly in skin.data.polygons:
 for side,indices in parts.items():
  if poly.vertices[0] in indices:
   faces[side].append(tuple(poly.vertices))
groups={}
for side,indices in parts.items():
 slots=sorted(indices)
 lut={idx:k for k,idx in enumerate(slots)}
 groups[side]=(slots,[tuple(lut[i] for i in face) for face in faces[side]])
xyz=np.empty((len(skin.data.vertices),3),dtype=np.float32)
for f in range(1,50):
 s.frame_set(f)
 hands=skin.evaluated_get(bpy.context.evaluated_depsgraph_get())
 hands.data.vertices.foreach_get('co',xyz.ravel())
 scale=hands.matrix_world.to_scale()
 assert max(scale)-min(scale)<1e-6 and min(scale)>0.
 xyz*=scale.x*1000.
 for side,(slots,polys) in groups.items():
  tree=BVHTree.FromPolygons(xyz[slots].tolist(),polys)
  for key,indices in verts.items():
   if key[-1]!=side:continue
   distance=[]
   for pt in xyz[list(indices)].tolist():
    near,norm,_,d=tree.find_nearest(pt)
    distance.append(d if norm.dot(pt)-norm.dot(near)>=0 else -d)
   samples[key].append(min(distance))
for key,distances in samples.items():
 print('FBX_CONTACT_MM',key,len(verts[key]),round(min(distances),3),round(max(distances),3))
 expected=.18 if key[-1]=='r' else .23
 assert all(abs(d-expected)<.08 for d in distances),key
print('FBX_CONTACT_VALIDATED 49 poses')
