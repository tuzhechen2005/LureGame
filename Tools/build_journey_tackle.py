"""Build the Journey tackle, gloves and neutral-wrist reeling motion.

Run Blender in background mode with --python Tools/build_journey_tackle.py.
Append -- --river for the fitted grip, driven reel and joined export.
The grip and crank have separate deformation bones. Coordinates below are cm
in the original local frames, before skeletal FBX export.
"""
import sys
import bpy
from pathlib import Path
from math import sin,cos,tau,radians
from mathutils import Vector,Matrix

root=Path(__file__).resolve().parents[1]
src=root/'ArtSource'/'StandardArms'
river='--river' in sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else False
out=root/'ArtSource'/('RiverRig' if river else 'JourneyTackle')
out.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=str(src/'HumanStandardReeling.blend'))
bpy.context.scene.frame_set(1)
rod_name='StandardGripRod'
crank_name='StandardGripCrank'
frames={name:bpy.data.objects[name].matrix_world.copy() for name in [rod_name,crank_name]}
bpy.ops.wm.open_mainfile(filepath=str(src/'ExportedFishingRig.blend'))
s=bpy.context.scene
s.frame_set(1)
rig=bpy.data.objects['FishingArmature']
assert len(rig.data.bones)==94
materials={}
for key,rgb,metal,rough in [
 ('JT_Obsidian',(.044,.060,.066),.55,.24),
 ('JT_Grip',(.026,.034,.033),.05,.71),
 ('JT_Titanium',(.44,.49,.51),.84,.24),
 ('JT_Brass',(.83,.41,.098),.73,.27),
 ('JT_Braid',(.34,.73,.59),.12,.46),
 ('JT_Cork',(.48,.27,.12),0,.82),
 ('JT_Fabric',(.085,.12,.106),0,.82),
 ('JT_Suede',(.055,.067,.063),0,.72),
 ('JT_Stitch',(.77,.32,.06),0,.64),
]:
 m=bpy.data.materials.new(key)
 m.use_nodes=True
 p=next(n for n in m.node_tree.nodes if n.type=='BSDF_PRINCIPLED')
 p.inputs['Base Color'].default_value=(*rgb,1)
 p.inputs['Metallic'].default_value=metal
 p.inputs['Roughness'].default_value=rough
 materials[key]=m
body,rubber,steel,brass,braid,cork,fabric,suede,stitch=list(materials)

class Part:
 def __init__(self):
  self.verts=[];self.faces=[];self.slots=[];self.uv=[]
 def face(self,inds,key,uv):
  self.faces.append(inds);self.slots.append(key);self.uv.extend(uv)
 def turn(self,key,origin,direction,profile,n=40,aspect=1):
  """Surface of revolution, with a UV seam and cubically bevelled shoulders."""
  axis=Vector(direction).normalized()
  u=axis.orthogonal().normalized()
  v=axis.cross(u)
  start=len(self.verts)
  for z,r in profile:
   for i in range(n):
    angle=tau*i/n
    self.verts.append(Vector(origin)+axis*z+r*(cos(angle)*u+sin(angle)*aspect*v))
  count=len(profile)
  for j in range(count-1):
   a=start+j*n
   for i in range(n):
    b=(i+1)%n
    v0=(profile[j][0]-profile[0][0])/max(.001,profile[-1][0]-profile[0][0])
    v1=(profile[j+1][0]-profile[0][0])/max(.001,profile[-1][0]-profile[0][0])
    self.face((a+i,a+b,a+b+n,a+i+n),key,[(i/n,v0),((i+1)/n,v0),((i+1)/n,v1),(i/n,v1)])
  for end,reverse in ((start,True),(start+(count-1)*n,False)):
   inds=list(range(n))
   if reverse:inds.reverse()
   self.face(tuple(end+i for i in inds),key,[(.5+.45*cos(tau*i/n),.5+.45*sin(tau*i/n)) for i in inds])
 def link(self,key,a,b,r1,r2=None,n=24):
  v=Vector(b)-Vector(a)
  r2=r1 if r2 is None else r2
  d=v.length;bevel=min(d*.2,r1*.27,r2*.27)
  self.turn(key,a,v,[(0,r1-bevel),(.3*bevel,r1-.2*bevel),(bevel,r1),(d-bevel,r2),(d-.3*bevel,r2-.2*bevel),(d,r2-bevel)],n)
 def bake(self,name,bone,rest=None):
  obj=bpy.data.objects.get(name)
  if not obj:
   obj=bpy.data.objects.new(name,bpy.data.meshes.new(name+'_Base'))
   s.collection.objects.link(obj);obj.parent=rig
   arm=obj.modifiers.new('Armature','ARMATURE');arm.object=rig
  geom=bpy.data.meshes.new(name+'_Machined')
  if rest is None:
   world_to_armature=rig.matrix_world.inverted()@frames[name]
   pts=[world_to_armature@(pt*.01) for pt in self.verts]
  else:pts=[rest@pt for pt in self.verts]
  geom.from_pydata(pts,[],self.faces)
  geom.update()
  used=list(dict.fromkeys(self.slots))
  for key in used:geom.materials.append(materials[key])
  for face,key in zip(geom.polygons,self.slots):
   face.material_index=used.index(key);face.use_smooth=len(face.vertices)==4
  uv=geom.uv_layers.new(name='UVMap')
  for loop,coord in zip(uv.data,self.uv):loop.uv=coord
  obj.data=geom
  group=obj.vertex_groups.get(bone) or obj.vertex_groups.new(name=bone)
  group.add(list(range(len(geom.vertices))),1.0,'REPLACE')
  assert not geom.validate(verbose=True)
  print('JOURNEY_PART',name,len(geom.vertices),len(geom.polygons),used)

rod=Part()
x=(1,0,0);y=(0,1,0)
def grip(key,profile):rod.turn(key,(0,0,0),x,profile,48)
def collar(key,a,b,r):rod.link(key,(a,0,0),(b,0,0),r,n=48)
# Contoured cork split grip, threaded lock and stepped winding check.
grip(rubber,[(-26,1.1),(-25.85,1.48),(-25.4,1.7),(-24.9,1.7),(-24.7,1.6)])
grip(cork,[(-24.9,1.60),(-23,1.62),(-20,1.48),(-14,1.38),(-9,1.4),(-6.4,1.52),(-6,1.45)])
collar(brass,-24.95,-24.72,1.69)
grip(body,[(-6.25,1.5),(-5.8,1.5),(-5.3,1.36),(-4,1.405),(1.6,1.405),(3,1.393),(4.9,1.36),(6.7,1.37),(7,1.38),(8.2,1.50),(9.4,1.50)])
collar(brass,-6.1,-5.92,1.55)
collar(rubber,7.9,10.65,1.55)
for i in range(8):
 t=8.08+.30*i
 collar(steel if i==1 else body,t,t+.18,1.63)
collar(brass,10.47,10.76,1.62)
grip(cork,[(10.68,1.49),(10.9,1.51),(11.5,1.43),(13.25,1.27),(15.7,1.25),(16.4,1.32),(16.65,1.31)])
for k in [11.4,15.8]:collar(body,k,k+.075,1.47 if k<12 else 1.30)
grip(rubber,[(16.6,1.32),(16.75,1.34),(17.42,1.24),(17.7,1.07)])
collar(brass,16.75,16.9,1.365)
grip(body,[(17.5,1.18),(17.65,1.13),(18.2,.85),(18.55,.72),(19.1,.67),(19.45,.59),(19.7,.405)])
collar(brass,18.75,18.93,.736)
collar(steel,19.12,19.18,.686)
for t in (20.3,20.6,21.0):collar(brass if t==20.6 else body,t,t+.16,.39)
# Reel seat, swept neck and gearbox.
rod.link(body,(-2,0,-1.1),(4.6,0,-1.1),.49,.39)
# Narrow the stem between the middle and ring fingers. Sweep it towards
# the gearbox below the knuckles, after it clears the glove.
rod.link(steel,(1.48,0,-1.1),(1.43,0,-3.72),.31,.39)
rod.link(body,(1.44,.065,-1.1),(1.38,.065,-3.74),.29,.38)
rod.link(steel,(1.47,0,-3.46),(-.7,0,-5.85),.41,.98)
rod.link(body,(1.38,.105,-3.46),(-.72,.19,-5.85),.37,.92)
rod.turn(body,(0,0,-7.55),x,[(-5.1,.55),(-4.9,.94),(-4.2,1.45),(-2.7,2.17),(-1.1,2.53),(.3,2.55),(1.4,2.38),(2.5,1.66),(2.8,1.35)],48)
rod.turn(steel,(0,0,-7.55),x,[(-5.32,.28),(-5.22,.60),(-4.76,1.1),(-4.40,1.32)])
for side in (-1,1):
 axis=(0,side,0)
 def cap(key,profile):rod.turn(key,(-1,0,-7.5),axis,profile,40)
 cap(steel,[(1.43,1.82),(1.82,1.88),(2.20,1.81),(2.38,1.61)])
 cap(body,[(2.34,1.59),(2.59,1.52),(2.7,1.26),(2.84,.94)])
 cap(brass,[(2.56,1.52),(2.62,1.55),(2.68,1.47)])
 cap(steel,[(2.79,1.05),(2.97,1.0),(3.15,.70)])
 for j in range(5):
  t=j*tau/5
  a=-1+cos(t)*1.25;b=-7.5+sin(t)*1.25
  rod.link(steel,(a,side*2.43,b),(a,side*2.75,b),.145,n=8)
# A multi-step skirt with vent ports, wound line, drag dial and wire bail.
def spool(key,profile):rod.turn(key,(0,0,-7.7),x,profile,56)
rotor_start=len(rod.verts)
spool(body,[(1.7,1.48),(1.95,2.29),(2.5,2.8),(3.5,3.25),(4.05,3.25),(4.2,3.13)])
spool(steel,[(3.75,3.26),(3.97,3.33),(4.16,3.26),(4.29,3.03)])
spool(brass,[(4.10,3.28),(4.32,3.28),(4.51,3.14),(4.59,2.94)])
cup_start=len(rod.verts)
spool(braid,[(4.5,2.77),(4.62,2.90),(6.9,2.93),(7.25,2.96)])
for j in range(10):
 a=4.64+j*.253
 spool(braid,[(a,2.94),(a+.05,2.98),(a+.13,2.94)])
spool(brass,[(7.17,3.02),(7.28,3.28),(7.46,3.29),(7.62,3.18),(7.75,2.92)])
spool(body,[(7.62,2.91),(7.9,2.58),(8.0,1.79),(8.19,1.7),(8.38,1.33),(8.55,.56)])
spool(steel,[(7.94,2.52),(8.11,2.34),(8.13,2.17)])
cup_stop=len(rod.verts)
for j in range(16):
 t=tau*j/16
 def point(at,r):return (at,r*cos(t),-7.7+r*sin(t))
 rod.link(steel,point(2.55,2.77),point(3.38,3.14),.125,.15,n=12)
for side in (-1,1):
 rod.link(body,(2.51,side*2.15,-7.7),(5.44,side*3.61,-7.7),.56,.47)
 rod.link(brass,(5.37,side*3.51,-7.7),(5.37,side*4.06,-7.7),.55,.4)
 rod.link(steel,(5.36,side*3.74,-7.7),(6.32,side*3.85,-7.7),.23,.22)
arc=[(6.28+3.45*sin(t),3.85*cos(t),-7.7-3.65*sin(t)) for t in (tau*j/64 for j in range(33))]
for a,b in zip(arc,arc[1:]):
 d=(Vector(b)-Vector(a)).normalized()*.035
 rod.link(steel,Vector(a)-d,Vector(b)+d,.095,n=12)
rod.link(body,(6.17,3.85,-7.7),(7.16,3.75,-8.54),.34,.27)
# The line roller and wire sit on the rotating skirt. Keep the
# oscillating spool independent of the gearbox and handle.
rod.bake(rod_name,'FP_Rod')
def drive_train():
 obj=bpy.data.objects[rod_name]
 t=rig.matrix_world.inverted()@frames[rod_name]
 origin=t@Vector((.031,0,-.077))
 axis=t.to_3x3()@Vector((.01,0,0))
 bpy.ops.object.select_all(action='DESELECT')
 bpy.context.view_layer.objects.active=rig
 rig.select_set(True)
 bpy.ops.object.mode_set(mode='EDIT')
 for name in ('FP_Rotor','FP_Spool'):
  edit=rig.data.edit_bones.new(name)
  edit.head=origin
  edit.tail=origin+axis*2.4
  edit.parent=rig.data.edit_bones['FP_Rod']
 bpy.ops.object.mode_set(mode='OBJECT')
 for name,vertices in [('FP_Rotor',list(range(rotor_start,cup_start))+list(range(cup_stop,len(rod.verts)))),
                        ('FP_Spool',list(range(cup_start,cup_stop)))]:
  obj.vertex_groups['FP_Rod'].remove(vertices)
  obj.vertex_groups.new(name=name).add(vertices,1.,'REPLACE')
 rotor=rig.pose.bones['FP_Rotor'];spool=rig.pose.bones['FP_Spool']
 rotor.rotation_mode='QUATERNION'
 for frame in range(1,50):
  s.frame_set(frame)
  a=tau*(frame-1)/48.
  rotor.rotation_quaternion=Matrix.Rotation(-5*a,3,'Y').to_quaternion()
  spool.location=Vector((0,.32*sin(a),0))
  rotor.keyframe_insert('rotation_quaternion',frame=frame)
  spool.keyframe_insert('location',frame=frame)
 s.frame_set(1)
if river:drive_train()

crank=Part()
# Crank centre was authored 2.8 cm to port of the reel centre. The spindle
# retains its original rotational radius, so the hand follows it for all keys.
def hub(key,profile):crank.turn(key,(0,0,0),y,profile,40)
hub(body,[(-.1,.83),(.49,.85),(.88,.77),(1.73,.66),(2,.59),(2.52,.68),(2.92,.56)])
hub(brass,[(.74,.79),(.89,.82),(1.07,.78)])
hub(steel,[(2.41,.71),(2.74,.73),(2.94,.57)])
# Forged, swept arm with a machined face and a pair of relief channels.
def arm(t,h=0):
 return Vector((4.485*t,2.55+2.79*t+.26*sin(t*3.14159),-3.1*t+.40*sin(t*3.14159)+h))
for i in range(6):
 a=i/6;b=(i+1)/6
 d=(arm(b)-arm(a)).normalized()*.12
 crank.link(body,arm(a)-d,arm(b)+d,.57-.17*a,.57-.17*b)
 edge=Vector((0,.35,.24))
 crank.link(steel,arm(a)-d+edge,arm(b)+d+edge,.18,.18)
crank.link(brass,arm(.25)+Vector((0,.53,.24)),arm(.72)+Vector((0,.53,.24)),.075,.075)
def handle(key,profile):crank.turn(key,(4.485,0,-3.1),y,profile,48)
handle(steel,[(4.84,.36),(5.15,.68),(5.55,.73),(5.97,.61),(6.45,.61)])
handle(brass,[(5.75,.75),(5.92,.76),(6.04,.72)])
# A bearing-mounted round EVA power knob. The original 9 mm knob floated
# under the fingertips. The new profile fits the thumb and index skin.
handle(rubber,[(6.04,.86),(6.23,1.13),(6.55,1.44),(6.95,1.58),(7.38,1.72),(7.85,1.98),(8.26,2.13),(8.88,2.18),(9.54,2.09),(10.12,1.93),(10.62,1.62),(10.88,1.27),(10.98,.84)])
handle(body,[(10.73,1.37),(10.89,1.28),(11.01,1.08),(11.1,.71)])
handle(brass,[(10.9,1.24),(10.98,1.24),(11.11,1.03),(11.12,.98)])
handle(steel,[(11.02,.55),(11.14,.56),(11.24,.41)])
crank.bake(crank_name,'FP_Crank')

# Retain the original weights and all 49 animation keys. Correct the glove
# silhouette in the posed contact frame, then solve displacement back to the
# rest surface with each vertex's actual linear skin transform.
skin=bpy.data.objects['SK_RealFishingArms']
offsets={
 'thumb_01_r':(0,-.40,-.10),'thumb_02_r':(.08,-1.57,-.55),'thumb_03_r':(.14,-2.46,-1.01),
 'index_02_r':(-.14,0,.32),'index_03_r':(-.23,-.85,1.21),
 'middle_02_r':(.02,-.13,.26),'middle_03_r':(.20,-.64,1.29),
 'ring_02_r':(.03,-.15,.30),'ring_03_r':(.15,-.98,1.02),
 'thumb_03_l':(-.16,-.05,-.13),
 'middle_metacarpal_l':(.19,.02,.10),'middle_01_l':(.92,.24,.27),'middle_02_l':(1.98,1.08,.81),'middle_03_l':(2.61,1.88,1.1),
 'ring_metacarpal_l':(.34,.04,.15),'ring_01_l':(1.38,.6,.22),'ring_02_l':(2.48,2.04,.51),'ring_03_l':(3.15,3.58,.58),
 'pinky_metacarpal_l':(.47,.02,-.12),'pinky_01_l':(1.82,.7,-.30),'pinky_02_l':(2.88,1.62,-.55),'pinky_03_l':(3.0,2.84,-.65)
}
pose={b.name:b.matrix@b.bone.matrix_local.inverted() for b in rig.pose.bones}
grps=[g.name for g in skin.vertex_groups]
tools=frames[rod_name].to_3x3()
delta=[]
for v in skin.data.vertices:
 groups=[(grps[g.group],g.weight) for g in v.groups if g.weight>0]
 move=sum((Vector(offsets[name])*w for name,w in groups if name in offsets),Vector())
 if move.length>0:
  blend=sum((pose[name].to_3x3()*w for name,w in groups),Matrix(((0,0,0),)*3))
  move=blend.inverted_safe()@(tools@move)
 delta.append(move)
adj=[[] for v in skin.data.vertices]
for edge in skin.data.edges:
 a,b=edge.vertices;adj[a].append(b);adj[b].append(a)
for iteration in range(3):
 delta=[d.lerp(sum((delta[n] for n in adj[i]),Vector())/len(adj[i]),.52) if adj[i] else d for i,d in enumerate(delta)]
for v,d in zip(skin.data.vertices,delta):
 v.co+=d+v.normal*.112
# Relax creases in posed knuckles without changing any elbow or wrist keys.
blend_mats=[]
for v in skin.data.vertices:
 blend_mats.append(sum((pose[grps[g.group]]*g.weight for g in v.groups),Matrix(((0,0,0,0),)*4)))
points=[m@v.co for m,v in zip(blend_mats,skin.data.vertices)]
for iteration in range(4):
 points=[pt.lerp(sum((points[n] for n in adj[i]),Vector())/len(adj[i]),.35) if adj[i] else pt for i,pt in enumerate(points)]
for v,p,m in zip(skin.data.vertices,points,blend_mats):
 v.co=m.inverted_safe()@p
skin.data.materials.clear()
for key in [fabric,suede]:skin.data.materials.append(materials[key])
for p in skin.data.polygons:
 strength=sum(g.weight for i in p.vertices for g in skin.data.vertices[i].groups if '_03_' in grps[g.group] or '_02_' in grps[g.group])
 p.material_index=int(strength/len(p.vertices)>.35)
 p.use_smooth=True
skin.data.update()

def fit_grip():
 # Cylindrical finger bend plane. The original first and fifth proximal
 # phalanges passed through the blank, even when their tips looked close.
 skin=bpy.data.objects['SK_RealFishingArms']
 names=[g.name for g in skin.vertex_groups]
 shaft=bpy.data.objects['StandardGripRod'].data.vertices
 x=(rig.pose.bones['FP_Tip'].head-rig.pose.bones['FP_Rod'].head).normalized()
 pivot=rig.pose.bones['FP_Rod'].head.copy()
 # Opposite vertices on the butt cap define a repeatable radial direction.
 z=(shaft[0].co-shaft[24].co).normalized()
 basis=Matrix((x,z.cross(x),z))
 assert abs((basis@(rig.pose.bones['FP_Crank'].head-pivot)).y-7.283)<.01
 corrections={
 'index_metacarpal_r':(0,0,-.30),'index_01_r':(-.28,.09,-1.15),'index_02_r':(-.32,.00,-.52),'index_03_r':(-.28,-.45,.22),
 'middle_metacarpal_r':(0,.15,0),'middle_01_r':(.12,.02,-.28),'middle_02_r':(.15,-.18,-.06),'middle_03_r':(.12,-.10,.0),
 'ring_metacarpal_r':(0,.17,0),'ring_01_r':(-.16,.03,-.71),'ring_02_r':(-.11,-.24,-.21),'ring_03_r':(-.14,-.16,.18),
 'pinky_metacarpal_r':(-.16,.08,-.42),'pinky_01_r':(-.46,-.15,-1.60),'pinky_02_r':(-.22,.38,-1.06),'pinky_03_r':(-.11,.76,-.70),
 'thumb_01_r':(-.35,-.12,-.30),'thumb_02_r':(-.62,-.23,-.75),'thumb_03_r':(-1.02,-.38,-.72)
 }
 mats={b.name:b.matrix@b.bone.matrix_local.inverted() for b in rig.pose.bones}
 offsets=[];neighbors=[[] for _ in skin.data.vertices]
 for edge in skin.data.edges:
  a,b=edge.vertices;neighbors[a].append(b);neighbors[b].append(a)
 for v in skin.data.vertices:
  shift=sum((Vector(corrections[names[g.group]])*g.weight for g in v.groups if names[g.group] in corrections),Vector())
  offsets.append(shift)
 for i in range(4):
  offsets=[d.lerp(sum((offsets[j] for j in adj),Vector())/len(adj),.58) if adj else d for d,adj in zip(offsets,neighbors)]
 for v,offset in zip(skin.data.vertices,offsets):
  if offset.length<.001:continue
  blend=sum((mats[names[g.group]]*g.weight for g in v.groups),Matrix(((0,0,0,0),)*4))
  local=basis@((blend@v.co)-pivot)+offset
  r=(local.y**2+local.z**2)**.5
  # Leave an allowance for Catmull-Clark smoothing and glove compression.
  clearance=1.44+.075*max(0.,min(1.,(local.x-6.7)/1.1))
  if .001<r<clearance:
   local.y*=clearance/r;local.z*=clearance/r
  v.co=blend.inverted_safe()@(pivot+basis.transposed()@local)
 skin.data.update()
 bpy.context.view_layer.update()
fit_grip()

for side in ('l','r'):
 wrist=rig.pose.bones['hand_'+side].head
 axis=(rig.pose.bones['lowerarm_'+side].head-wrist).normalized()
 bname='lowerarm_twist_01_'+side
 sleeve=bpy.data.objects['FishingSleeve_'+side]
 joint=rig.data.bones['hand_'+side].head_local
 along=(rig.data.bones['lowerarm_'+side].head_local-joint).normalized()
 for v in sleeve.data.vertices:
  distance=(v.co-joint).dot(along)
  weight=max(0.,min(1.,(5.4-distance)/1.6))
  radial=v.co-joint-distance*along
  v.co-=radial*(.17*weight)
  if river and 3.3<distance<22.:
   # Soft ridges where the jacket meets the elasticated glove.
   fade=min(1.,(distance-3.3)/1.8,(22.-distance)/6.)
   phase=distance+.50*radial.x-.22*radial.z
   v.co+=radial.normalized()*fade*(.23+.19*sin(phase*1.34)+.115*cos(phase*2.0)+.09*sin(distance*1.28+radial.y*.63))
  elif not river and side=='r' and 3.3<distance<18.:
   # Soft ridges where the jacket meets the elasticated glove.
   fade=min(1.,(distance-3.3)/1.8,(18.-distance)/6.)
   phase=distance+.50*radial.x-.22*radial.z
   v.co+=radial.normalized()*fade*(.14+.105*sin(phase*2.3)+.07*cos(phase*3.2))
 cuff=Part()
 def band(key,profile):
  # A shorter glove opening follows the wrist instead of covering the palm.
  if side=='r':profile=[(d+.61*max(0.,1.-d/4.45),r*(.96+.04*max(0,d/4.45))) for d,r in profile]
  cuff.turn(key,wrist,axis,profile,48)
 band(fabric,[(-1.7,2.20),(-1.38,2.70),(-.8,2.82),(.18,2.77),(1.9,2.74),(2.9,2.86),(3.90,3.25),(4.2,3.21),(4.45,2.82)])
 band(suede,[(-.9,2.79),(-.63,2.95),(1.35,2.88),(1.65,2.78)])
 band(stitch,[(-.53,2.96),(-.47,2.98),(-.35,2.98),(-.3,2.94)])
 for i in range(5):
  a=1.75+.30*i;r=2.82+.045*i
  band(suede,[(a,r-.07),(a+.08,r),(a+.15,r),(a+.20,r-.04)])
 cuff.bake('JT_Cuff_'+side,bname,pose[bname].inverted())

if not river:
 # Trace two reinforcement seams over the glove's curved surface in the
 # authored view. Bake them back to the corresponding hand for the whole reel.
 bpy.context.view_layer.update()
 posed=skin.evaluated_get(bpy.context.evaluated_depsgraph_get())
 view=rig.matrix_world.inverted()@s.camera.matrix_world
 eye=view@Vector((-.12,.09,.12))
 def contact(pixel):
  u,v=pixel
  ray=view.to_3x3()@Vector(((u+972-1280)/1525,(720-v-648)/1525,-1.))
  hit,pt,norm,_=posed.ray_cast(eye,ray)
  assert hit,pixel
  return pt+norm*.028
 for side in ['l','r']:
  detail=Part()
  def seam(key,coords,r):
   points=[contact(c) for c in coords]
   for a,b in zip(points,points[1:]):
    d=(b-a).normalized()*.024
    detail.link(key,a-d,b+d,r,n=10)
  if side=='r':
   seam(suede,[(689,404),(716,379),(746,361),(770,353),(794,353),(816,362),(840,382),(858,410),(862,432)],.096)
   seam(suede,[(764,401),(785,392),(810,391),(829,401),(849,423)],.072)
   seam(stitch,[(778,367),(790,367),(803,370),(815,378)],.070)
   seam(stitch,[(780,376),(790,376),(802,380)],.046)
  else:
   seam(suede,[(327,642),(347,653),(367,667),(385,683)],.066)
   seam(stitch,[(339,667),(352,675),(362,685)],.053)
  detail.bake('JT_Seams_'+side,'hand_'+side,pose['hand_'+side].inverted())

# Bring the right elbow out of the centre of the chest. This is a
# first-person armature, with its own shoulder origins in camera space.
# Keep arm lengths, the reel axis, and the left-hand animation unchanged.
def forearm_targets(roll,dx,down):
 p=rig.pose.bones
 start=p['upperarm_r'].head.copy()
 elbow=p['lowerarm_r'].head.copy()
 wrist=p['hand_r'].head.copy()
 handle=p['FP_Rod'].head.copy()
 rod_axis=(p['FP_Tip'].head-handle).normalized()
 rot=Matrix.Rotation(radians(roll),3,rod_axis)
 grip=Matrix.Translation(handle)@rot.to_4x4()@Matrix.Translation(-handle)
 new_wrist=grip@wrist
 camera=rig.matrix_world.inverted()@s.camera.matrix_world
 to_rig=camera.to_3x3().normalized()
 new_axis=(to_rig@Vector((dx,-down,1.))).normalized()
 new_elbow=new_wrist+new_axis*(elbow-wrist).length
 upper_dir=to_rig@Vector((-.36,.28,.89)).normalized()
 new_start=new_elbow+upper_dir*(elbow-start).length
 def solve(a,b,c,d):
  r=(b-a).rotation_difference(d-c)
  return Matrix.Translation(c)@r.to_matrix().to_4x4()@Matrix.Translation(-a)
 upper=solve(start,elbow,new_start,new_elbow)
 fore=solve(elbow,wrist,new_elbow,new_wrist)
 return {n:M@p[n].matrix for n,M in [('upperarm_r',upper),('lowerarm_r',fore),('hand_r',grip)]}
def apply_targets(targets):
 for name,mat in targets.items():
  bone=rig.pose.bones[name]
  bone.matrix=mat
  bpy.context.view_layer.update()

targets=forearm_targets(-6.,-.151,.207) if river else forearm_targets(-6.,.015,.275)
for frame in range(1,50):
 s.frame_set(frame)
 apply_targets(targets)
 for name in targets:
  bone=rig.pose.bones[name]
  bone.keyframe_insert('location',frame=frame)
  bone.keyframe_insert('rotation_quaternion',frame=frame)
s.frame_set(1)
# Resolve the silhouettes on the final skinned pose.
if river:
 exec(compile((root/'Tools/river_grip.py').read_text(encoding='utf8'),'river_grip.py','exec'))

bpy.ops.object.select_all(action='DESELECT')
rig.select_set(True)
for name in ('SK_RealFishingArms','FishingSleeve_l','FishingSleeve_r','JT_Cuff_l','JT_Cuff_r','JT_Seams_l','JT_Seams_r',rod_name,crank_name):
 bpy.data.objects[name].select_set(True)
bpy.context.view_layer.objects.active=rig
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(out/'JourneyTackle.blend'))
if river:
 # Export a single skinned mesh and one FBX bind pose. Keep the editable
 # objects separate in the .blend for per-surface measurements and revision.
 rig.select_set(False)
 for piece in bpy.context.selected_objects:
  if piece.data.uv_layers:
   piece.data.uv_layers.active.name='UVMap'
  for mod in list(piece.modifiers):
   if mod.type!='ARMATURE':
    bpy.context.view_layer.objects.active=piece
    bpy.ops.object.modifier_move_to_index(modifier=mod.name,index=0)
    bpy.ops.object.modifier_apply(modifier=mod.name)
 bpy.context.view_layer.objects.active=skin
 bpy.ops.object.join()
 rig.select_set(True)
 bpy.context.view_layer.objects.active=rig
export=dict(use_selection=True,object_types={'ARMATURE','MESH'},add_leaf_bones=False,
            axis_forward='-Y',axis_up='Z',apply_unit_scale=True,apply_scale_options='FBX_SCALE_NONE',
            mesh_smooth_type='FACE',bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,
            bake_anim_simplify_factor=0.,bake_anim_force_startend_keying=True)
bpy.ops.export_scene.fbx(filepath=str(out/'SK_JourneyRig.fbx'),bake_anim=False,**export)
bpy.ops.export_scene.fbx(filepath=str(out/'A_JourneyReel.fbx'),bake_anim=True,**export)

print('JOURNEY_TACKLE_EXPORTED',len(rig.data.bones))
