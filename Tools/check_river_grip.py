"""Inspect animation and equipment contact without altering authored assets.
Run blender -b ArtSource/RiverRig/JourneyTackle.blend --python Tools/check_river_grip.py
"""
import bpy
from mathutils.bvhtree import BVHTree
from pathlib import Path
import json
s=bpy.context.scene
rig=bpy.data.objects['FishingArmature']
skin=bpy.data.objects['SK_RealFishingArms']
crank=bpy.data.objects['StandardGripCrank']
rod=bpy.data.objects['StandardGripRod']
assert len(rig.data.bones)==96
names=[g.name for g in skin.vertex_groups]
# Sample every joint. A fingertip alone can pass even when the proximal
# phalanx clips through the reel seat or the shaft.
digits=('thumb','index','middle','ring','pinky')
samples={f'{digit}_0{joint}_r':[] for digit in digits for joint in (1,2,3)}
samples.update(thumb_03_l=[],index_03_l=[],middle_03_l=[])
for f in range(1,50):
 s.frame_set(f)
 dg=bpy.context.evaluated_depsgraph_get()
 hands=skin.evaluated_get(dg)
 points={n:[] for n in samples}
 for v in hands.data.vertices:
  for g in v.groups:
   if g.weight>.3 and names[g.group] in samples:points[names[g.group]].append(v.co)
 for side,part in [('l',crank),('r',rod)]:
  bvh=BVHTree.FromObject(part,dg)
  for n,pts in points.items():
   if not n.endswith(side):continue
   distances=[]
   for pt in pts:
    near,norm,idx,d=bvh.find_nearest(pt)
    distances.append(d if norm.dot(pt-near)>=0 else -d)
   samples[n].append(min(distances))
stats={name:[round(min(vals),3),round(max(vals),3)] for name,vals in samples.items()}
print('JOURNEY_CONTACT_CM',stats)
for digit in digits:
    nearest=[min(samples[f'{digit}_0{j}_r'][f] for j in (1,2,3)) for f in range(49)]
    print('RIGHT_GRIP_MM',digit,round(min(nearest)*10,3),round(max(nearest)*10,3))
    assert min(nearest)>-.05 and max(nearest)<.08,(digit,'check grip against the glove')
for digit in ('thumb','index','middle'):
    values=samples[digit+'_03_l']
    print('LEFT_KNOB_MM',digit,round(min(values)*10,3),round(max(values)*10,3))
    assert min(values)>-.05 and max(values)<.08,digit
print('HAND_VALIDATED 49 poses')
