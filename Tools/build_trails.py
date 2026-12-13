"""Build the continuous shore and carved timber trail blazes in a clean Blender session."""
import bpy
import math
import pathlib
import re
import random
from math import sin,cos,exp,sqrt,pi
from mathutils import Vector

root=pathlib.Path(__file__).resolve().parents[1]
out=root/'ArtSource'/'Trails'
out.mkdir(parents=True,exist_ok=True)
random.seed(212)

def smooth(a,b,x):
    t=max(0,min(1,(x-a)/(b-a)))
    return t*t*(3-2*t)

def height(x,y):
    d=(sqrt(((x-3500)/3500)**2+(y/5600)**2)-1)*3500
    if d<0:return max(-580,d*.30)
    hill=1000*exp(-((x-9500)/4200)**2-((y+4500)/5000)**2)
    h=min(d*.12,450)+min(1,d/800)*(hill+65*sin(x*.0012)*cos(y*.0009)+18*sin(x*.0041+y*.0023))
    if x>-1200:return h
    bank=min((math.hypot((x+6300)/1800,(y+400)/2200)-1)*1800,
             (math.hypot((x+5200)/1500,(y-5200)/1540)-1)*1500)
    if bank<0:return max(-400,bank*.34)
    ridge=smooth(8500,11000,max(-x,abs(y)+1200))*smooth(1200,3300,-x)
    return bank*.19+(h+ridge*(530+136*sin(y*.0021+x*.001))-bank*.19)*smooth(1000,2460,bank)

# Read the route from the navigation data so the bare soil and waypoints agree.
header=(root/'Source'/'LureGame'/'CoveTerrain.h').read_text(encoding='utf8')
segments=[]
for route in ['Amber','Blue']:
    source=next(s for s in header.splitlines() if route+'[]=' in s)
    nodes=[tuple(map(int,p)) for p in re.findall(r'\{(-?\d+),(-?\d+)\}',source)]
    assert len(nodes)>=6
    for (x,y),(a,b) in zip(nodes,nodes[1:]):
        segments.append((x,y,a-x,b-y,(a-x)**2+(b-y)**2))
def proximity(x,y):
    if x < -4480 or x > -140 or y < -800 or y > 5500:return 1.
    dist=340**2
    for a,b,dx,dy,dsq in segments:
        t=min(1,max(0,((x-a)*dx+(y-b)*dy)/dsq))
        dist=min(dist,(x-a-t*dx)**2+(y-b-t*dy)**2)
    return sqrt(dist)/340

def export(name,objects):
    bpy.ops.object.select_all(action='DESELECT')
    for obj in objects:obj.select_set(True)
    bpy.context.view_layer.objects.active=objects[0]
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,object_types={'MESH'},
        axis_forward='Y',axis_up='Z',mesh_smooth_type='FACE',use_mesh_modifiers=True)
    print('TRAIL_ASSET',name)

bpy.ops.wm.read_factory_settings(use_empty=True)
# Dense grid along the paths and shore. Share all vertices including seams.
xs=list(range(-12800,-9200,100))+list(range(-9200,1000,40))+list(range(1000,13601,70))
ys=list(range(-11000,-3600,100))+list(range(-3600,7600,40))+list(range(7600,11001,100))
verts=[(x/100,-y/100,height(x,y)/100) for y in ys for x in xs]
uvs=[(proximity(x,y),smooth(1100,2800,-x)) for y in ys for x in xs]
faces=[]
n=len(xs)
for j in range(len(ys)-1):
    for i in range(n-1):
        a=j*n+i
        faces.append((a,a+n,a+n+1,a+1))
mesh=bpy.data.meshes.new('Watershed')
mesh.from_pydata(verts,[],faces)
mesh.update()
obj=bpy.data.objects.new('SM_Watershed',mesh)
bpy.context.collection.objects.link(obj)
layer=mesh.uv_layers.new(name='TrailMask')
for poly in mesh.polygons:poly.use_smooth=True
for loop in mesh.loops:layer.data[loop.index].uv=uvs[loop.vertex_index]
export('SM_Watershed',[obj])

mats={n:bpy.data.materials.new(n) for n in ['Timber','Paint','Bone','Brass','Fern','Stem']}
objects=[]
def block(pos,size,material,bevel,angle=0):
    bpy.ops.mesh.primitive_cube_add(size=1,location=pos)
    o=bpy.context.object
    o.dimensions=size
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    o.rotation_euler.x=angle
    mod=o.modifiers.new('Eased edges','BEVEL')
    mod.width=bevel
    mod.segments=3
    o.data.materials.append(mats[material])
    objects.append(o)
block((0,0,.55),(.13,.13,1.44),'Timber',.012)
block((0,0,1.26),(.132,.132,.045),'Paint',.006)
block((0,0,.80),(.136,.136,.074),'Paint',.007)
block((.086,0,1.042),(.06,.285,.30),'Timber',.013)
block((.119,0,1.042),(.012,.204,.204),'Paint',.006,pi/4)
# Trail marker, fish silhouette and recessed brass screws.
block((.128,0,1.043),(.009,.116,.055),'Bone',.004)
for sign in [-1,1]:
    block((.128,-.061,1.043+sign*.018),(.01,.065,.018),'Bone',.003,-sign*.64)
    block((.125,sign*.115,1.042+.126*sign),(.01,.016,.016),'Brass',.004,pi/4)
block((.134,.027,1.05),(.005,.012,.012),'Brass',.002)
export('SM_Blaze',objects)

# Clumps of arching woodland fern fronds with separate paired leaflets.
verts=[];faces=[];colors=[]
def ribbon(points,side,widths,slot):
    k=len(verts)
    for pt,w in zip(points,widths):
        verts.extend([pt-side*w,pt+side*w])
    for i in range(len(points)-1):
        faces.append((k+2*i,k+2*i+1,k+2*i+3,k+2*i+2))
        colors.append(slot)
for i in range(12):
    a=i*2.4
    d=Vector((cos(a),sin(a),0))
    side=Vector((-sin(a),cos(a),0))
    up=Vector((0,0,1))
    L=random.uniform(.37,.82)
    def pt(t):return d*L*(.1*t+.79*t*t)+up*(L*(1.7*t-1.38*t*t)-.025)
    ribbon([pt(j/12) for j in range(13)],side,[.005*(1-j/14) for j in range(13)],1)
    for j in range(2,14):
        t=j/14
        for sign in [-1,1]:
            p=pt(t)
            span=L*(.08+.12*sin(t*pi))*(1-.8*t)
            v=side*sign*span+d*(.025+.03*t)
            ribbon([p,p+.4*v+up*.013,p+.8*v,p+v-up*.009],(pt(t+.03)-pt(t)).normalized(),[.003,.015,.009,.0005],0)
mesh=bpy.data.meshes.new('Fronds')
mesh.from_pydata(verts,[],faces)
mesh.update()
fern=bpy.data.objects.new('SM_Fronds',mesh)
bpy.context.collection.objects.link(fern)
for name in ['Fern','Stem']:mesh.materials.append(mats[name])
for i,p in enumerate(mesh.polygons):
    p.material_index=colors[i]
    p.use_smooth=True
export('SM_Fronds',[fern])
print('TRAILS_COMPLETE')
