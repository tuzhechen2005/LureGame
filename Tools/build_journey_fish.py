"""Author three freshwater fish in centimetres. Run with Blender in background."""
from pathlib import Path
import bpy, math, struct
import numpy as np
from mathutils import Vector
from math import sin, cos, pi, sqrt, exp

OUT=Path(__file__).resolve().parents[1]/'ArtSource'/'JourneyFish'
OUT.mkdir(exist_ok=True,parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.unit_settings.system='METRIC'
scene.unit_settings.scale_length=.01
scene.render.engine='CYCLES'
scene.cycles.samples=6
scene.cycles.use_denoising=True
scene.render.resolution_x=1440
scene.render.resolution_y=1200
scene.render.resolution_percentage=100
scene.world=bpy.data.worlds.new('Softbox')
scene.world.color=(.10,.14,.155)
scene.view_settings.view_transform='AgX'
scene.view_settings.look='AgX - Medium High Contrast'

# X, half width, half height, spine offset. Nose +X, dorsal +Z.
profiles={
 'Bass':[(-23.6,.36,.65,.4),(-22.5,1.02,1.77,.4),(-20,1.19,1.94,.35),(-16,1.85,3.18,.5),(-11,2.86,4.89,.66),(-6,3.74,6.18,.57),(0,4.12,6.81,.21),(5,4.4,6.66,.22),(8,4.34,6.14,.24),(12,3.85,5.06,.04),(15.5,3.43,3.9,.1),(18,2.82,2.79,.14),(20.25,2.1,1.9,.29),(21.45,1.59,1.25,.49),(22.12,1.15,.73,.68),(22.36,.72,.46,.76)],
 'Pike':[(-35.1,.52,.74,.28),(-33.75,1.03,1.64,.28),(-30,1.42,2.26,.39),(-25,1.96,3.54,.31),(-19,2.85,4.65,.11),(-12,3.24,5.09,.0),(-3,3.61,5.73,-.12),(6,3.7,5.71,-.18),(11,3.63,5.29,-.23),(16,3.51,4.76,-.31),(19,3.35,4.25,-.37),(22,3.19,3.55,-.21),(24,2.79,2.36,-.63),(27,2.54,1.72,-.86),(30,2.62,1.44,-.71),(32.7,2.32,1.21,-.6),(33.9,1.75,.77,-.4),(34.2,1.1,.52,-.36)],
 'Trout':[(-22.4,.36,.59,0),(-21.4,.87,1.42,0),(-19,1.11,1.76,0),(-16,1.49,2.57,.01),(-12,2.11,3.61,.13),(-6,2.81,4.64,.24),(-1,3.04,5.16,.18),(5,3.25,5.2,.00),(10,3.09,4.58,-.06),(13,2.92,3.91,-.05),(15.8,2.43,3.03,-.08),(18,1.98,2.13,-.15),(19.6,1.49,1.29,-.25),(20.52,.89,.67,-.21),(20.83,.5,.34,-.13)]
}
# Atlas strip of detail colours for the sculpted parts.
tones=[(21,23,17),(125,95,50),(5,10,13),(193,144,53),(108,84,43),(245,236,197),
       (72,53,39),(171,141,97),(216,193,153),(59,64,38),(136,138,98),(184,179,129),
       (74,36,28),(167,126,104),(145,153,139),(212,211,193),(52,60,45),(230,206,127),
       (219,160,77),(93,94,71),(118,106,75),(91,105,105),(255,250,236),(141,76,55)]

# Numerically evaluate the scales, chromatophores and fin rays once, storing
# a UV atlas plus its tangent-space relief. They do not require per-pixel noise
# or time-dependent shaders in the game.
def tga(name,pixels):
    h,w=pixels.shape[:2]
    with (OUT/(name+'.tga')).open('wb') as f:
        f.write(struct.pack('<BBBHHBHHHHBB',0,0,2,0,0,0,0,0,w,h,24,0))
        f.write(np.clip(pixels[:,:,::-1],0,255).astype(np.uint8).tobytes())

def pigment(kind):
    W,H=2048,1024
    rand=np.random.default_rng(2026+list(profiles).index(kind))
    v,u=np.mgrid[0:H,0:W].astype(np.float32)
    u=(u+.5)/W;v=(v+.5)/H
    z=(v-.372)/.35
    def blend(a,b,f):return a+(np.array(b,dtype=np.float32)-a)*np.clip(f[...,None],0,1)
    def noise(x,y):
        random=rand.random((y+1,x+1),dtype=np.float32)-.5
        x=u*x;y=v*y;ix=x.astype(int);iy=y.astype(int)
        a=x-ix;b=y-iy;a=a*a*(3-2*a);b=b*b*(3-2*b)
        return ((random[iy,ix]*(1-a)+random[iy,ix+1]*a)*(1-b)
            +(random[iy+1,ix]*(1-a)+random[iy+1,ix+1]*a)*b).astype(np.float32)
    def flecks(sx,sy,radius):
        # Jittered locations and sizes instead of a regular spot grid.
        xx=u*sx;yy=v*sy
        i=xx.astype(int);j=yy.astype(int)
        seeds=rand.random((sy+2,sx+2,3),dtype=np.float32)[j,i]
        d=((xx-i-.24-.52*seeds[...,0])**2+(yy-j-.22-.56*seeds[...,1])**2)**.5
        return np.clip((radius*(.26+seeds[...,2])-d)*38,0,1)
    mottling=noise(14,8)+noise(42,26)*.65+noise(123,77)*.3
    grain=rand.random((H,W),dtype=np.float32)-.5
    lateral=z-.051*np.sin(u*5.2)-.04*mottling
    head=np.clip((u-.66)*10,0,1)
    if kind=='Bass':
        c=blend(np.array([232,229,194]),[155,158,87],(z+ .62)*1.6+.32*mottling)
        c=blend(c,[42,59,42],z*1.1+.28*mottling)
        stripe=np.clip((.14-.075*mottling-abs(lateral))*21,0,1)*np.clip(.86+noise(30,13)*1.5,.15,1)
        bars=np.clip(.5+.68*np.cos(110*u+3*mottling),0,1)*np.exp(-lateral*lateral*10)
        c=blend(c,[24,42,29],(stripe*.88+bars*.4)*(1-head*.8))
        c=blend(c,[100,113,69],head*np.clip(z+.65,0,1)*.58)
        c=blend(c,[59,62,33],head*np.exp(-((z+.20-2.7*(u-.78))/.063)**2)*.66)
        fin=[122,124,73];tip=[51,63,48];count=76
    elif kind=='Pike':
        c=blend(np.array([232,217,167]),[83,112,77],(z+.81)*1.9+mottling*.26)
        c=blend(c,[38,51,42],z+.25*mottling)
        spots=flecks(30,17,.31)*np.clip((z+.60)*4,0,1)
        c=blend(c,[221,209,117],spots*(1-head*.85)*.88)
        c=blend(c,[200,173,91],np.clip((mottling-.19)*3,0,.64)*(1-head))
        c=blend(c,[40,46,26],np.exp(-((z-.3-2.6*(u-.805))/.12)**2)*head*.74)
        fin=[188,127,60];tip=[91,81,45];count=107
    else:
        c=blend(np.array([234,235,224]),[163,192,186],(z+.68)*1.4+.19*mottling)
        c=blend(c,[39,68,65],z*1.27+.18*mottling)
        c=blend(c,[209,102,119],np.exp(-((lateral-.01)/.25)**2)*(.75+.3*mottling))
        c=blend(c,[202,110,111],np.exp(-((u-.765)/.047)**2-(z/.54)**2)*.62)
        c=blend(c,[19,31,36],flecks(53,28,.185)*np.clip((z+.36)*3.7,0,1)*.98)
        fin=[173,129,96];tip=[68,78,75];count=99
    # Interrupted, overlapping crescents aligned to the curved lateral line.
    y=(z-.08*np.sin(4*u))*count*.265
    x=u*count+.15*np.sin(z*2)
    row=np.floor(y)
    q=(x+row*.5)%1-.5
    arch=y%1+.85*q*q
    groove=np.exp(-((arch-.84)/.078)**2)
    glint=np.exp(-((arch-.70)/.072)**2)
    sc=(1-head*.94)*np.clip((1.1-abs(z))*3,0,1)
    shine=(.16*glint-.26*groove+.07*np.sin(2*pi*x)*np.sin(pi*y))*sc
    c*=1+(shine+.22*mottling+.135*grain)[...,None]
    c*=1-.15*np.exp(-((lateral-.092)/.012)**2)[...,None]
    height=(.36*glint-.6*groove)*sc+.028*grain
    f=(v-.75)/.155
    filaments=np.cos(2*pi*(u-.01)/.98*20)
    edge=np.clip(f**4,0,1)
    hue=blend(np.array(fin),tip,edge)
    hue*=1+(.155*filaments+.064*np.sin(8*pi*(u-.01)/.98*20)+.2*grain+.26*mottling)[...,None]
    if kind!='Bass':hue=blend(hue,[46,41,37],flecks(38,12,.29)*.75)
    hue=blend(hue,[221,203,148],np.clip((f-.91)*12,0,.75))
    c[v>.74]=hue[v>.74];height[v>.74]=filaments[v>.74]*.2
    for j,tone in enumerate(tones):
        c[int(H*.925):,int(W*j/len(tones)):int(W*(j+1)/len(tones))]=tone
    height[v>.924]=0
    dy,dx=np.gradient(height.astype(np.float32))
    normal=np.stack([-dx*.69,dy*.55,np.ones_like(dx)],axis=2)
    normal/=np.linalg.norm(normal,axis=2,keepdims=True)
    tga('T_'+kind+'_Skin',c);tga('T_'+kind+'_N',127.5*(normal+1))
    mat=bpy.data.materials.new(kind);mat.use_nodes=True
    graph=mat.node_tree
    bs=graph.nodes.get('Principled BSDF');bs.inputs['Roughness'].default_value=.33
    tex=graph.nodes.new('ShaderNodeTexImage');tex.image=bpy.data.images.load(str(OUT/('T_'+kind+'_Skin.tga')))
    tex.image.pack()
    graph.links.new(tex.outputs[0],bs.inputs['Base Color'])
    return mat

class Surface:
    def __init__(self):
        self.verts=[];self.uv=[];self.faces=[]
    def vertex(self,xyz,uv):
        self.verts.append(tuple(xyz))
        self.uv.append(((uv+.5)/len(tones),.96) if isinstance(uv,int) else uv)
        return len(self.verts)-1
    def grid(self,M,N,fn,wrap=False,reverse=False):
        rings=[]
        for i in range(M+1):
            row=[self.vertex(*fn(i/M,j/N)) for j in range(N+int(not wrap))]
            if rings:
                last=rings[-1]
                for j in range(N):
                    k=(j+1)%len(row)
                    p=[last[j],last[k],row[k],row[j]]
                    self.faces.append(p[::-1] if reverse else p)
            rings.append(row)
        return rings
    def wire(self,fn,radius,tone,n=30):
        def v(s,t):
            a=Vector(fn(s));d=(Vector(fn(min(1,s+.001)))-Vector(fn(max(0,s-.001)))).normalized()
            b=d.cross(Vector((0,1,0))).normalized();c=d.cross(b)
            rad=radius*(.48+.52*sin(s*pi)**.5)
            return a+(b*cos(2*pi*t)+c*sin(2*pi*t))*rad,tone
        self.grid(n,7,v,True)
    def ellipse(self,at,dims,tone):
        def v(s,t):
            lat=(s-.5)*pi*.998
            return (at[0]+dims[0]*cos(lat)*cos(t*2*pi),at[1]+dims[1]*sin(lat),at[2]+dims[2]*cos(lat)*sin(2*pi*t)),tone
        self.grid(12,32,v,True,True)
    def export(self,name,material,location):
        mesh=bpy.data.meshes.new(name)
        mesh.from_pydata(self.verts,[],self.faces)
        mesh.update()
        uv=mesh.uv_layers.new(name='Skin')
        for loop in mesh.loops:uv.data[loop.index].uv=self.uv[loop.vertex_index]
        for poly in mesh.polygons:poly.use_smooth=True
        ob=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(ob)
        mesh.materials.append(material)
        bpy.ops.object.select_all(action='DESELECT');ob.select_set(True);bpy.context.view_layer.objects.active=ob
        bpy.ops.export_scene.fbx(filepath=str(OUT/(name+'.fbx')),use_selection=True,object_types={'MESH'},
            apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',global_scale=1,axis_forward='Y',axis_up='Z',
            mesh_smooth_type='FACE',bake_anim=False,path_mode='STRIP',use_tspace=True)
        ob.location=location
        print('JOURNEY_FISH_MESH',name,'points',len(mesh.vertices),'faces',len(mesh.polygons))
        return ob

def sculpt(kind,level):
    data=profiles[kind];mat=pigment(kind)
    pike=kind=='Pike';bass=kind=='Bass'
    body=Surface();tail=Surface()
    rear=data[0][0];pivot=data[1][0];nose=data[-1][0]
    def profile(x):
        i=next((i for i in range(len(data)-1) if data[i+1][0]>=x),len(data)-2)
        a,b,c,d=data[max(0,i-1)],data[i],data[i+1],data[min(len(data)-1,i+2)]
        t=min(1,max(0,(x-b[0])/(c[0]-b[0])))
        return [b[j]*(1-3*t*t+2*t**3)+c[j]*(3*t*t-2*t**3)+(c[0]-b[0])*t*(1-t)*
               ((1-t)*(c[j]-a[j])/(c[0]-a[0])-t*(d[j]-b[j])/(d[0]-b[0])) for j in [1,2,3]]
    def side(x,z):
        w,h,k=profile(x)
        return w*sqrt(max(0,1-((z-k)/h)**2))
    def skin(u,t):
        x=rear+(nose-rear)*u
        w,h,k=profile(x);r=t*2*pi
        a=sin(r);y=w*cos(r);z=k+h*a
        return (x,y,z),(.018+.96*u,.372+.35*a)
    r=body.grid(116,52,skin,True)
    for ring in [r[0][::-1],r[-1]]:
        for j in range(1,len(ring)-1):body.faces.append([ring[0],ring[j],ring[j+1]])
    eyeX,eyeZ,rad,gill,mouth=(16.03,1.57,1.04,8.35,12.3) if bass else (21.67,1.37,1.11,12.65,19.45) if pike else (16.0,1.05,.90,10.18,13.78)
    def cheek(x,z,sign,lift):return (x,sign*(side(x,z)+lift),z)
    for sign in [-1,1]:
        # A continuous orbital socket, convex iris, dark cornea and limbal ring.
        for scale,offset,tone in [(1.23,.06,16), (1.09,.16,1),(.97,.25,0),(.86,.31,3),(.74,.35,4),(.66,.39,17),(.61,.43,2)]:
            def eye(s,t):
                a=2*pi*t;k=(.012+.988*s)*rad*scale
                x=eyeX+k*cos(a);z=eyeZ+k*sin(a)*.97
                return cheek(x,z,sign,offset+(.25 if scale==.61 else .04)*(1-s*s)),tone
            body.grid(4,40,eye,True,sign<0)
        ex=eyeX+.18*rad;ez=eyeZ+.29*rad
        body.ellipse(cheek(ex,ez,sign,.637),(.108,.072,.092),22)
        for i in range(21):
            angle=(i+.13*sin(i*12.64))*2*pi/21
            body.wire(lambda s:cheek(eyeX+rad*(.68+.15*s)*cos(angle),eyeZ+.97*rad*(.68+.15*s)*sin(angle),sign,.365),.022,18,2)
        # Raised gill cover with a double cut edge, scaled to the shoulder.
        def gill_arc(t,d=0):
            x=gill+(2.10 if bass else 2.65)*(2*t-1)**2+.4*t+d
            w,h,k=profile(x)
            return x,k+h*(.74-1.59*t)
        def operculum(s,t):
            x,z=gill_arc(t,s*2.1)
            w,h,k=profile(x)
            return cheek(x,z,sign,.18*sin(t*pi)*sin(s*pi)**.5-.012),(.018+.96*(x-rear)/(nose-rear),.372+.35*(z-k)/h)
        body.grid(10,36,operculum,False,sign>0)
        for d,lift,width,tone in [(-.20,.027,.060,6),(-.05,.077,.092,9),(.08,.104,.067,11),(.45,.158,.041,10)]:
            body.wire(lambda t:cheek(*gill_arc(t,d),sign,lift),width,tone)
        # Lateral gape, rolled lower lip and upper maxillary ridge.
        def jaw(t,d=0):
            x=mouth+t*(nose-mouth)
            w,h,k=profile(x)
            z=k+h*((-.56 if bass else -.39)*(1-t)**1.5+.04*t+d)
            return cheek(x,z,sign,.07)
        body.wire(lambda s:jaw(s),.115,0)
        body.wire(lambda s:jaw(s,-.075),.112,8)
        body.wire(lambda s:jaw(s,.069),.092,7)
        body.wire(lambda s:jaw(s,.14),.054,10)
        nostril=eyeX+(nose-eyeX)*.64
        w,h,k=profile(nostril)
        body.ellipse(cheek(nostril,k+.51*h,sign,.045),(.21,.09,.09),6)
        for i in range(8):
            x=mouth+.46+i*(nose-mouth-.9)/8
            w,h,k=profile(x)
            body.ellipse(cheek(x,k-h*.64,sign,.045),(.068,.036,.042),6)
    # Round the open snout. Join the dark gape across the tip.
    _,w,h,k=data[-1]
    body.ellipse((nose-.11,0,k+.21),(.35,w*1.15,h*.60),7)
    body.ellipse((nose+.01,0,k-.12),(.34,w*1.12,h*.45),6)
    body.ellipse((nose-.02,0,k-.32),(.49,w*1.24,h*.56),8)
    # Cambered membranes. Individual rays share the same control surface as
    # the web, including the sweep, concave scallops and serrated tip.
    def fan(obj,rays,fn,reverse=False):
        def panel(u,t):
            flutter=sin(pi*u*rays)**2
            x,y,z=fn(u,t*(1-.027*flutter*t*t))
            return (x,y,z),(.01+.98*u*rays/20,.75+.155*t)
        obj.grid(rays*4,9,panel,False,reverse)
        for i in range(rays+1):
            obj.wire(lambda t:fn(i/rays,t*.974),.035 if pike else .031,20 if kind!='Trout' else 21,8)
    def median(start,end,height,sweep,shape,count,lower=False):
        def vertex(u,t):
            x=start+(end-start)*u
            w,h,k=profile(x)
            # Piecewise profile of soft and spiny rays.
            a=u*(len(shape)-1);j=min(int(a),len(shape)-2);s=a-j
            extension=height*(shape[j]*(1-s)+shape[j+1]*s)
            z=k+(h-.38+t*(extension+.38))*(-1 if lower else 1)
            return x-sweep*t*(1+.24*sin(pi*u))+.23*sin(t*pi),.13*sin(u*pi*count*2)*t+.36*t*t*sin(u*pi),z
        fan(body,count,vertex,lower)
    if bass:
        median(8.4,-3.2,3.35,1.13,[.07,.72,.98,1,.88,.74,.54,.31,.14],10)
        median(-3.1,-13.75,3.33,2.1,[.16,.83,.99,.98,.87,.75,.52,.15],13)
        median(-5.4,-13.45,3.01,2.9,[.21,1,.92,.7,.13],10,True)
    elif pike:
        median(-16,-27,4.55,4.05,[.05,.81,1,.93,.86,.66,.15],17)
        median(-17,-26,4.02,4.25,[.11,.86,1,.77,.56,.12],14,True)
    else:
        median(3.4,-5.2,3.66,2.75,[.06,.88,1,.89,.69,.43,.11],12)
        median(-14,-16.5,1.17,1.16,[.19,.88,1,.85,.24],4)
        median(-8.1,-14.3,2.85,2.65,[.08,.94,1,.75,.52,.06],10,True)
    for sign in (-1,1):
        def pectoral(u,t):
            x=gill-.12-.56*u
            w,h,k=profile(x)
            z=k-h*(.10+.30*u)
            reach=(10.45 if pike else 8.35 if bass else 6.54)*(1-.39*u+.22*sin(pi*u))
            return x-reach*t,sign*(side(x,z)-.21+1.8*t+.7*sin(t*pi)),z-(1.04+2.79*u)*t+.35*sin(pi*t)
        fan(body,13,pectoral,sign>0)
        def pelvic(u,t):
            x=(-.54 if pike else -.87 if not bass else 4.1)-2.0*u
            w,h,k=profile(x)
            return x-5.3*t*(1+.23*sin(pi*u)),sign*(1.10+1.26*t+1.85*t*u),k-h+.92-t*(3.85-2.6*u)
        fan(body,9,pelvic,sign<0)
    # A fleshy socket overlaps the peduncle as the tail yaws either way.
    def joint(s,t):
        a=(s-.5)*pi*.998
        z=sin(2*pi*t)*cos(a)
        return (-.10+.92*sin(a),.67*cos(2*pi*t)*cos(a),.22+1.19*z),(.036+.013*s,.372+.225*z)
    tail.grid(8,32,joint,True)
    def caudal(u,t):
        a=u*2-1
        height=(6.96 if bass else 8.15 if pike else 5.85)
        length=(9.9 if bass else 12.4 if pike else 8.6)
        fork=.22 if bass else .41 if pike else .24
        reach=length*(1-fork*(1-abs(a)**1.22)-.12*abs(a)**15)
        return .16-t*reach, .25*sin(t*pi)*cos(a*pi)+.065*sin(pi*40*u)*t, .29+a*(1.37+height*t**.84-.57*t**5)
    fan(tail,20,caudal)
    loc=Vector((0,0,level))
    body.export('SM_'+kind+'Body',mat,loc)
    tail.export('SM_'+kind+'Tail',mat,loc+Vector((pivot,0,0)))

for species,level in [('Bass',23),('Pike',0),('Trout',-22)]:sculpt(species,level)
cam=bpy.data.cameras.new('Study');ob=bpy.data.objects.new('Study',cam);bpy.context.collection.objects.link(ob)
ob.location=(-4,-120,2);ob.rotation_euler=(Vector((-4,0,0))-ob.location).to_track_quat('-Z','Y').to_euler()
cam.type='ORTHO';cam.ortho_scale=88;cam.clip_end=300;scene.camera=ob
for loc,power,radius in [((12,-55,55),41000,40),((-30,-38,-24),17000,32),((-12,50,25),29000,20)]:
    lamp=bpy.data.lights.new('Softbox','AREA');lamp.energy=power;lamp.shape='DISK';lamp.size=radius
    ob=bpy.data.objects.new('Softbox',lamp);bpy.context.collection.objects.link(ob);ob.location=loc
    ob.rotation_euler=(-ob.location).to_track_quat('-Z','Y').to_euler()
scene.render.filepath=str(OUT/'Study.png')
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'JourneyFish.blend'))
bpy.ops.render.render(write_still=True)
print('JOURNEY_FISH_COMPLETE')
