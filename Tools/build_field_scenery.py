"""Build shoreline fir LOD meshes and three receding ridgelines, in metres.
Run with Blender --background --factory-startup --python ... . No image baking.
"""
import bpy
from pathlib import Path
from math import cos, sin, pi, exp, atan2
from mathutils import Vector, noise
import random
root=Path(__file__).resolve().parents[1]/'ArtSource'/'Field'
bpy.ops.wm.read_factory_settings(use_empty=True)
def export(name,v,f,uv,slots,ids):
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(v,[],f)
    mesh.update()
    coords=mesh.uv_layers.new(name='UVMap')
    for l in mesh.loops:coords.data[l.index].uv=uv[l.vertex_index]
    for s in slots:
        mesh.materials.append(bpy.data.materials.get(s) or bpy.data.materials.new(s))
    for p,k in zip(mesh.polygons,ids):
        p.material_index=k
        p.use_smooth=True
    obj=bpy.data.objects.new(name,mesh)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.ops.export_scene.fbx(filepath=str(root/(name+'.fbx')),use_selection=True,object_types={'MESH'},
       axis_forward='Y',axis_up='Z',mesh_smooth_type='FACE',use_mesh_modifiers=True)
    print('FIELD_GEOMETRY',name,len(v),sum(len(z)-2 for z in f))
def fir(name,height,spread,seed,layers):
    rng=random.Random(seed)
    r=rng.uniform
    v=[];f=[];uv=[];ids=[]
    def pt(p,t):
        v.append(p);uv.append(t)
    def face(points,slot):
        f.append(tuple(points));ids.append(slot)
    def trunk(t):return Vector((.23*sin(t*3.5+seed)*t,.11*cos(t*5.0)*t,t*height))
    n=7
    for j in range(8):
        t=j/7
        radius=.16*(1-t)**.88+.012
        for i in range(n+1):
            a=2*pi*i/n
            pt(trunk(t)+Vector((radius*cos(a),radius*sin(a),0)),(i/n,t*6))
            b=j*(n+1)+i
            if i*j:face([b-n-2,b-n-1,b,b-1],0)
    # Draw different forks from the scanned atlas. A fan of drooping,
    # slightly folded boughs provides parallax even at a grazing angle.
    forks=[(557,848,1352,1586),(1305,12,2040,753),(367,12,982,641)]
    def fork(p,d,w,bend,roll):
        x0,y0,x1,y1=rng.choice(forks)
        base=len(v)
        for row in range(3):
            t=row*.5
            c=p+d*t+Vector((0,0,bend*t*(t-1)))
            for j in (0,1):
                q=c+(w+Vector((0,0,roll)))*(j-.5)
                pt(q,((x0+(x1-x0)*j)/2048.,1-(y1+(y0-y1)*t)/2048.))
            if row:
                k=base+2*row;face([k-2,k,k+1,k-1],1)
    a=seed
    for l in range(layers):
        t=l/layers
        a+=r(1.1,2.7)
        tier=.115+.868*t
        count=rng.randrange(5,9) if t<.83 else 5
        for i in range(count):
            if rng.random()<.115*(1-t):continue
            theta=a+2*pi*i/count+r(-.24,.24)
            out=Vector((cos(theta),sin(theta),0))
            cross=Vector((-sin(theta),cos(theta),0))
            p=trunk(tier+r(-.016,.016))
            length=spread*(1-t)**.67*r(.76,1.23)*(.82+.18*sin(pi*t))+.06
            d=out*length+Vector((0,0,length*r(-.44,-.07)+t*.68))
            fork(p,d,cross*(length*.86+.23),length*r(.19,.63),r(-.37,.37)*length)
            side=rng.choice([-1,1])
            fork(p+d*.19,d*.72+cross*(length*side*.24),cross*length*.31,length*.36,length*side*.74)
            if l%3!=1:
                fork(p+d*.27,d*.69-cross*(length*side*.23),cross*length*.32,length*.43,-length*side*.63)
    for j in range(4):
        a=pi*j*.5
        fork(trunk(.94),Vector((.25*cos(a),.25*sin(a),height*.072)),Vector((-.57*sin(a),.57*cos(a),0)),.06,.06)
    export(name,v,f,uv,['Trunk','Needles'],ids)
fir('SM_FieldFirA',16.1,3.15,69,18)
fir('SM_FieldFirB',12.5,2.77,724,16)
fir('SM_FieldFirC',10.6,2.04,189,11)

# Only the outer apron, never the playable banks. Continuous closed radial
# mesh with overlapping rocky shoulders and eroded ridges behind the lake.
v=[];f=[];uv=[]
def val(x,y,z):return noise.noise(Vector((x,y,z)),noise_basis='PERLIN_ORIGINAL')
def swell(d,base,radius):return exp(-((d-base)/radius)**2)
n=724
for j in range(119):
    d=96+4.45*j
    for i in range(n):
        a=2*pi*i/n
        x=d*cos(a);y=d*sin(a)
        k=val(x/83,y/81,.5)
        cuts=val(x/28,y/22,2.7)*.66+val(x/12,y/13,1.4)*.47+val(x/6,y/6,5.1)*.21
        spur=1-abs(val(x/48,y/40,1.9))*1.8
        cuts+=spur*1.15-.7
        h1=swell(d,198+18*sin(a*4),52)*(28+8*sin(a*4-1.3)+5*cos(a*7.0)+k*8)
        h2=swell(d,327+34*cos(a*5),60)*(52+10*cos(a*6.0)+11*sin(a*3.0)+k*14)
        h3=swell(d,501+35*sin(a*3),76)*(95+17*sin(a*5.0+.2)+16*cos(a*9.0+1.5)+k*22)
        z=max(h1,h2,h3)+cuts*(2.25+d*.021)+min(0,(d-144)*.51)
        v.append((x,-y,z))
        uv.append((d/620.,z/140.))
        if j:
            b=(j-1)*n+i;c=(j-1)*n+(i+1)%n
            f.append((b,c,c+n,b+n))
# The valley is inside the ring. Distant crowns face the valley, with a
# varied outline and colour derived from each card's atlas column.
ground_faces=len(f)
rng=random.Random(3923)
for j in range(15,59):
    for i in range(n):
        x,y,z=v[j*n+i]
        if z<11 or z>64:continue
        if rng.random()>.48+.5*val(x/27,y/29,.9)-max(0.,z-39.)*.013:continue
        x+=rng.uniform(-1.7,1.7);y+=rng.uniform(-1.7,1.7)
        h=rng.uniform(4.,10.2);w=h*rng.uniform(.19,.34)
        base=len(v)
        a=2*pi*i/n+rng.uniform(-.24,.24)
        dx,dy=w*sin(a),w*cos(a)
        shift=rng.uniform(-.23,.23)
        seed=rng.randrange(32)
        for s,t in [(-1,0),(1,0),(1,1),(-1,1)]:
            v.append((x+dx*s+t*shift,y+dy*s,z-2.8+t*(h+2.8)))
            uv.append((seed+.5+.49*s,t))
        f.append((base,base+1,base+2,base+3))
export('SM_FieldRidgeline',v,f,uv,['Ridge','Woodline'],[0]*ground_faces+[1]*(len(f)-ground_faces))
