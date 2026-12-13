"""Fit the evaluated glove skin in cm. Executed by build_journey_tackle.py.
The rig stays in its original bind frame. Use one explicit subdivision and
invert the real weighted pose for every vertex, including joint boundaries.
"""
from mathutils.bvhtree import BVHTree
from math import exp

def close_gloves():
 dg=bpy.context.evaluated_depsgraph_get()
 skin=bpy.data.objects['SK_RealFishingArms']
 posed=skin.evaluated_get(dg)
 mesh=bpy.data.meshes.new_from_object(posed,preserve_all_data_layers=True,depsgraph=dg)
 groups=[g.name for g in skin.vertex_groups]
 parts=[bpy.data.objects[q] for q in (rod_name,crank_name)]
 shaft=parts[0].evaluated_get(dg).data.vertices
 knob=parts[1].evaluated_get(dg).data.vertices
 rod_tree,crank_tree=[BVHTree.FromObject(o,dg) for o in parts]
 center=rig.pose.bones['FP_Rod'].head
 X=(rig.pose.bones['FP_Tip'].head-center).normalized()
 Z=(shaft[0].co-shaft[24].co).normalized()
 basis=Matrix((X,Z.cross(X),Z))
 def ring(start,n):
  return sum((knob[i].co for i in range(start,start+n)),Vector())/n
 spindle=(ring(280,40)-ring(0,40)).normalized()
 local=Matrix((X,spindle,X.cross(spindle)))
 bearing=ring(len(knob)-48,48)-spindle*2.45
 assert abs(spindle.dot(X))<.001
 # Offset table in crank coordinates. Curl the other fingers under the
 # power knob instead of relying on a pinched index/thumb silhouette.
 draw={
 'thumb_01_l':(.06,-.07,-.04),'thumb_02_l':(.10,-.12,-.20),'thumb_03_l':(.01,.02,-.27),
 'index_01_l':(.19,-.30,.03),'index_02_l':(.18,.01,.33),'index_03_l':(.11,.09,.24),
 'middle_01_l':(.19,-.48,.10),'middle_02_l':(-.12,-.30,.07),'middle_03_l':(-.28,-.44,.60),
 'ring_01_l':(-.05,-.43,-.14),'ring_02_l':(-.09,-.67,.15),'ring_03_l':(.15,-.76,.74),
 'pinky_01_l':(.05,-.47,-.48),'pinky_02_l':(.17,-.76,-.53),'pinky_03_l':(.64,-1.25,.38)}
 # Preserve the wider central gap for the metal reel foot.
 tighten={'index':-.32,'middle':-.015,'ring':-.05,'pinky':.17,'thumb':-.33}
 rest={b.name:b.matrix@b.bone.matrix_local.inverted() for b in rig.pose.bones}
 transforms=[];points=[];sides=[];digits=[]
 for v in mesh.vertices:
  mix=[(groups[g.group],g.weight) for g in v.groups if g.weight>0]
  m=sum((rest[name]*w for name,w in mix),Matrix(((0,0,0,0),)*4))
  transforms.append(m.inverted_safe())
  right=max(mix,key=lambda q:q[1])[0].endswith('_r')
  sides.append(right)
  d=[(n.split('_')[0],n.split('_')[1],w) for n,w in mix if n.split('_')[0] in tighten]
  strength=sum(w*(.4 if digit=='metacarpal' else 1) for _,digit,w in d)
  digits.append(strength)
  # The palm is thicker than the stretch panels at each finger joint.
  pt=v.co+v.normal*(.145*strength)
  if right and d:
   u=basis@(pt-center)
   u.x+=sum(tighten[f]*w*(.45 if j=='metacarpal' else 1.) for f,j,w in d)
   angle=sum(w*({'01':.015,'02':.13,'03':.36}.get(j,0) if f!='thumb' else -.075) for f,j,w in d)
   u=Matrix.Rotation(angle,3,'X')@u
   pt=center+basis.transposed()@u
  if not right:
   pt+=local.transposed()@sum((Vector(draw[n])*w for n,w in mix if n in draw),Vector())
  points.append(pt)
 # Contact is against the assembled, bevelled surface. Make a broad,
 # compressed fingertip pad instead of pinning a single vertex to the grip.
 def project(i,pt):
  if digits[i]<.02:return pt
  tree=rod_tree if sides[i] else crank_tree
  near,normal,idx,dist=tree.find_nearest(pt)
  signed=dist if normal.dot(pt-near)>=0 else -dist
  gap=.018 if sides[i] else .023
  if signed<gap:return near+normal*gap
  return pt
 edges=[[] for v in points]
 for e in mesh.edges:
  a,b=e.vertices;edges[a].append(b);edges[b].append(a)
 for _ in range(3):
  points=[project(i,p) for i,p in enumerate(points)]
  points=[p.lerp(sum((points[j] for j in edges[i]),Vector())/len(edges[i]),.32*digits[i]) if edges[i] else p for i,p in enumerate(points)]
 for i,v in enumerate(mesh.vertices):
  v.co=transforms[i]@project(i,points[i])
 # The fitted subdivision is already represented in these vertices.
 for mod in list(skin.modifiers):
  if mod.type=='SUBSURF':skin.modifiers.remove(mod)
 skin.data=mesh
 mesh.update()
 bpy.context.view_layer.update()
 print('HAND_FITTED',len(mesh.vertices))
close_gloves()

# Cut closely spaced rings in the sleeve mesh. Diagonal tension folds end
# at the elastic rather than stretching one continuous tube up to the elbow.
def cloth(side):
 sleeve=bpy.data.objects['FishingSleeve_'+side]
 bpy.ops.object.select_all(action='DESELECT')
 sleeve.select_set(True)
 bpy.context.view_layer.objects.active=sleeve
 mod=sleeve.modifiers.new('Jacket gathering','SUBSURF')
 mod.levels=2;mod.render_levels=2
 bpy.ops.object.modifier_move_to_index(modifier=mod.name,index=0)
 bpy.ops.object.modifier_apply(modifier=mod.name)
 joint=rig.data.bones['hand_'+side].head_local
 axis=(rig.data.bones['lowerarm_'+side].head_local-joint).normalized()
 b=axis.orthogonal().normalized();c=axis.cross(b)
 def bell(t):return exp(-t*t)
 for v in sleeve.data.vertices:
  d=(v.co-joint).dot(axis)
  if d<3.55 or d>23:continue
  off=v.co-joint-axis*d
  if off.length<.25:continue
  fade=min(1.,max(0.,(d-3.65)/1.85),(23.-d)*.22)
  u=off.normalized()
  f,g=b.dot(u),c.dot(u)
  fluting=.11*sin(8.*f+4.*g+.18*d)*cos(5.*g-.14*d)+.06*sin(17.*g+.5*d)
  crush=-.25*bell((d-6.45+.93*f-1.25*g)/.56)+.24*bell((d-7.16+.81*f-1.25*g)/.8)
  elbow=-.34*bell((d-10.6-2.6*f-.9*g)/.61)+.21*bell((d-11.25-2.6*f-.92*g)/.84)
  pull=.20*bell((d-14-1.32*g+2.34*f)/1.1)-.26*bell((d-15-1.28*g+2.45*f)/.87)
  v.co+=u*fade*(.16+fluting+crush+elbow+pull)
 sleeve.data.update()
for side in ('l','r'):cloth(side)
bpy.context.view_layer.update()
# Conform the suede guards to the final hand surface. The borders and
# individual stitches are modelled at millimetre scale, rigid with the palm.
def reinforcement(side):
 glove=skin.evaluated_get(bpy.context.evaluated_depsgraph_get())
 view=rig.matrix_world.inverted()@s.camera.matrix_world
 eye=view@Vector((-.12,.057,.14))
 detail=Part()
 def skin_at(x,y,raise_by):
  ray=view.to_3x3()@Vector(((x+1229-1280)/1525.,(720-y-749)/1525.,-1.))
  ok,point,normal,_=glove.ray_cast(eye,ray)
  assert ok,(x,y)
  return point+normal*raise_by
 def quilt(key,rows,height,cols=17):
  # Rows describe the raised outline in the authored camera reference.
  first=len(detail.verts)
  for i,(left,right,y) in enumerate(rows):
   for j in range(cols):
    u=j/(cols-1);v=i/(len(rows)-1)
    x=(1-u)*left+u*right
    lift=height*min(1.,min(u,1-u)*9,min(v,1-v)*6)
    detail.verts.append(skin_at(x,y,lift+.018))
    if i and j:
     k=first+i*cols+j
     detail.face([k-cols-1,k-1,k,k-cols],key,[(0,0),(0,1),(1,1),(1,0)])
 def seam(key,path,r,lift=.056,dashed=False):
  for p,q in zip(path,path[1:]):
   steps=max(1,round((Vector(q)-Vector(p)).length/6))
   for j in range(steps):
    a=Vector(p).lerp(Vector(q),j/steps)
    b=Vector(p).lerp(Vector(q),(j+(.59 if dashed else 1))/steps)
    detail.link(key,skin_at(*a,lift),skin_at(*b,lift),r,n=7)
 if side=='r':
  quilt(suede,[(514,522,136),(505,535,139),(490,549,144),(479,562,151),(469,575,159),(460,587,168),
    (453,597,177),(447,605,186),(442,595,195),(441,578,203),(445,554,211),(455,543,219),
    (468,534,227),(484,528,234),(503,523,240),(513,518,243)],.078)
  seam(rubber,[(447,185),(464,164),(493,146),(518,139),(545,145),(572,161),(596,180)],.049,.091)
  seam(fabric,[(449,201),(465,189),(486,180),(508,179),(530,184),(545,195),(553,206)],.070,.107)
  seam(stitch,[(458,182),(479,163),(504,152),(521,151),(542,157),(560,169)],.038,.109,True)
  seam(stitch,[(505,166),(521,166),(531,170)],.058,.11)
  seam(stitch,[(506,171),(516,171),(523,174)],.038,.108)
 else:
  quilt(suede,[(106,126,408),(98,141,414),(92,156,422),(86,164,432),(81,156,444),(76,149,456),
   (72,145,468),(69,142,480),(66,141,492),(64,139,504),(62,137,516),(64,132,524),(68,122,531),(82,106,537)],.074)
  seam(rubber,[(95,428),(110,437),(129,444),(152,447)],.056,.09)
  seam(fabric,[(85,447),(101,457),(119,465),(141,469)],.065,.111)
  seam(stitch,[(78,469),(91,479),(111,487),(132,491)],.038,.095,True)
  seam(stitch,[(84,493),(97,500),(106,503)],.046,.1)
 joint=rig.pose.bones['hand_'+side]
 detail.bake('JT_Seams_'+side,joint.name,(joint.matrix@joint.bone.matrix_local.inverted()).inverted())
for side in ('l','r'):reinforcement(side)
