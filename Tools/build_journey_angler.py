"""Create the Journey shore angler, FBX pieces, cloth atlas and review renders.
Run D:/blender.exe -b --factory-startup --python Tools/build_journey_angler.py
Append -- --field-body to export only the six clothed parts with their joint pivots.
Add --preview for temporary studio renders of the assembled rig.
All anatomical landmarks and profile sections are in game centimetres.
"""
import bpy
import math
from math import sin, cos, pi, tau, atan2, sqrt
from mathutils import Vector as V, Matrix, Quaternion
from pathlib import Path
import numpy as np
import json
import sys
import tempfile

bpy.ops.wm.read_factory_settings(use_empty=True)
SRC=Path(__file__).resolve().parents[1]/'ArtSource'/'JourneyAngler'
FIELD='--field-body' in sys.argv
BODY={'SM_Angler'+name for name in ('Body','Head','Upper','Fore','Thigh','Shin')}
OUT=SRC/'Field' if FIELD else SRC
OUT.mkdir(parents=True,exist_ok=True)
scene=bpy.context.scene
scene.unit_settings.system='METRIC';scene.unit_settings.scale_length=.01
bpy.context.preferences.filepaths.save_version=0
# Albedo colours in sRGB. All parts share one material and UV atlas. A generous
# inset around each swatch keeps neighbouring fabrics away from distant mips.
palette={
 'shell':'308186','fold':'225861','rim':'64b5ac','light':'e7dbba',
 'pack':'324957','panel':'456274','tape':'263238','thread':'819086',
 'khaki':'98886a','olive':'6f7158','boot':'524537','sole':'24272b',
 'orange':'ed8739','red':'a34d26','brass':'cf9b4b','metal':'98a5af',
 'skin':'bd7c57','hair':'332723','shade':'183038','visor':'26616d',
 'cork':'b88a58','line':'7ecca9','zip':'65716b','shadow':'151c24',
 'knee':'5b604d'
}
rows=4;cols=8
res=256
rng=np.random.default_rng(33)
swatches=list(palette)
atlas=np.ones((rows*res,cols*res,4),dtype='f')
orm=np.ones_like(atlas)
y,x=np.mgrid[0:res,0:res]
for index,(key,rgb) in enumerate(palette.items()):
    colour=np.array([int(rgb[j:j+2],16)/255 for j in (0,2,4)])
    cloth=key not in ('skin','shade','visor','brass','metal','hair','line','cork')
    rough=.79 if cloth else .56
    if key in ('visor','shade','metal','brass'):rough=.29
    metal=.74 if key in ('metal','brass') else .04
    field=1+rng.normal(0,.038 if cloth else .014,x.shape)
    if cloth:
        field+=.038*np.sin(2.09*(x+y))+.021*np.cos(2.07*(x-y))
        field+=.035*((x%19<1)|(y%19<1))
        field+=.019*np.sin(.23*x+.22*np.cos(.09*y))
    if key in ('panel','knee','fold','olive'):
        topo=.12*x+.11*y+3*np.cos(x*.053+.38*np.sin(.076*y))+1.4*np.sin(.071*y)
        field+=.052*np.tanh(2.8*np.sin(topo*.29))+.12*(np.cos(topo)>.988)
    if key in ('cork','boot'):field+=.06*np.sin(x*.22+np.sin(.16*y))
    if key=='visor':field+=.45*np.sin(.022*y)
    # Fade edges of tailored panels into their seams.
    field*=1-.15*(np.exp(-y/21.)+np.exp(-(255-y)/22.))
    j,i=divmod(index,cols)
    ys=slice(j*res,(j+1)*res);xs=slice(i*res,(i+1)*res)
    atlas[ys,xs,:3]=np.clip(field[:,:,None]*colour,0,1)
    orm[ys,xs,:3]=np.stack((np.clip(rough+.1*(1-field),.05,1),np.full_like(field,metal),np.zeros_like(field)),axis=-1)
    atlas[ys,xs,3]=orm[ys,xs,3]=1
def save_tex(name,data):
    if FIELD:
        return bpy.data.images.load(str(SRC/(name+'.png')))
    image=bpy.data.images.new(name,width=res*cols,height=res*rows,alpha=False)
    image.colorspace_settings.name='Non-Color'
    image.pixels.foreach_set(data.ravel())
    path=OUT/(name+'.png')
    image.filepath_raw=str(path);image.file_format='PNG';image.save()
    bpy.data.images.remove(image)
    image=bpy.data.images.load(str(path))
    image.colorspace_settings.name='sRGB' if name.endswith('Cloth') else 'Non-Color'
    image.pack()
    return image
base=save_tex('T_AnglerCloth',atlas)
mask=save_tex('T_AnglerRM',orm)
if FIELD:mask.colorspace_settings.name='Non-Color'
mat=bpy.data.materials.new('M_JourneyAngler');mat.use_nodes=True
nodes=mat.node_tree.nodes;links=mat.node_tree.links
shader=next(m for m in nodes if m.type=='BSDF_PRINCIPLED')
def tex(image,y):
    t=nodes.new('ShaderNodeTexImage');t.image=image;t.location=(-650,y)
    return t.outputs[0]
colour=tex(base,220)
if FIELD:
    # Studio-only tint. Match M_JourneyAngler's two olive fabric tiles,
    # leaving the original atlas and its material bindings untouched.
    split_uv=nodes.new('ShaderNodeSeparateXYZ')
    links.new(nodes.new('ShaderNodeTexCoord').outputs['UV'],split_uv.inputs[0])
    def gate(op,a,b):
        n=nodes.new('ShaderNodeMath');n.operation=op
        links.new(a,n.inputs[0])
        if isinstance(b,float):n.inputs[1].default_value=b
        else:links.new(b,n.inputs[1])
        return n.outputs[0]
    first=gate('LESS_THAN',split_uv.outputs[1],.25)
    for edge,factors in [(.25,(2.76,.584,.420,1)),(.125,(1.162,.928,.774,1))]:
        mix=nodes.new('ShaderNodeMixRGB');mix.blend_type='MULTIPLY'
        links.new(gate('MULTIPLY',first,gate('LESS_THAN',split_uv.outputs[0],edge)),mix.inputs[0])
        links.new(colour,mix.inputs[1]);mix.inputs[2].default_value=factors
        colour=mix.outputs[0]
links.new(colour,shader.inputs['Base Color'])
split=nodes.new('ShaderNodeSeparateColor');split.location=(-275,-150)
links.new(tex(mask,-130),split.inputs[0]);links.new(split.outputs[0],shader.inputs['Roughness'])
links.new(split.outputs[1],shader.inputs['Metallic'])

def signed(a,p):return math.copysign(abs(a)**p,a)
def grid_uv(key,u,v):
    j,i=divmod(swatches.index(key),cols)
    return ((i+.08+.84*u)/cols,(j+.08+.84*v)/rows)

# Profiles use parallel sections for clothing and a transported cross-section
# frame for curved piping, belts, glove fingers, laces and instrument trim.
class Cut:
    def __init__(self,name):
        self.name='SM_Angler'+name
        self.verts=[];self.faces=[];self.uv=[];self.smooth=[]
    def face(self,key,inds,uv,smooth=True):
        self.faces.append(tuple(reversed(inds)))
        self.uv.extend(grid_uv(key,u,v) for u,v in reversed(uv))
        self.smooth.append(smooth)
    def loft(self,key,rings,cap=True):
        N=len(rings[0]);M=len(rings);start=len(self.verts)
        self.verts.extend(pt for ring in rings for pt in ring)
        for j in range(M-1):
            v=j/(M-1);w=(j+1)/(M-1)
            for i in range(N):
                a=start+j*N+i;b=start+j*N+(i+1)%N
                u=i/N;t=(i+1)/N
                panel=key(j,i) if callable(key) else key
                self.face(panel,(a,b,b+N,a+N),[(u,v),(t,v),(t,w),(u,w)])
        if cap:
            for top,ring in ((False,rings[0]),(True,rings[-1])):
                c=len(self.verts)
                self.verts.append(sum((V(p) for p in ring),V())/N)
                r=start+((M-1)*N if top else 0)
                for i in range(N):
                    a,b=(i,(i+1)%N) if top else ((i+1)%N,i)
                    panel=key(len(rings)-2 if top else 0,i) if callable(key) else key
                    self.face(panel,(c,r+a,r+b),[(.5,.5)]+[(.5+.47*cos(q*tau/N),.5+.47*sin(q*tau/N)) for q in (a,b)],False)
    def shape(self,key,rows,n=32,p=.82,wrinkle=0,origin=(0,0,0),axis=(0,0,1),alter=None):
        # station = height, fore/aft, width, optional X/Y centre
        q=V((0,0,1)).rotation_difference(V(axis).normalized())
        rings=[]
        for j,row in enumerate(rows):
            z,a,b,c,d=(*row,0,0)[:5]
            ring=[]
            for i in range(n):
                t=tau*i/n
                k=wrinkle*sin(pi*j/(len(rows)-1))
                r=1+k*(.043*sin(t*6+.26*z)+.025*sin(10*t-.18*z)+.015*sin(3*t+z))
                pos=V((c+r*a*signed(cos(t),p),d+r*b*signed(sin(t),p),z+k*(.59*sin(2*t+.4*z)+.35*cos(5*t-.21*z))))
                if alter:pos=V(alter(pos,t,j))
                ring.append(V(origin)+q@pos)
            rings.append(ring)
        self.loft(key,rings)
    def pod(self,key,center,size,p=.48,n=20,axis=(0,0,1)):
        x,y,z=size
        self.shape(key,[(z*h,x*r,y*r) for h,r in [(-1,.74),(-.92,.91),(-.71,.99),(-.35,1),(.35,1),(.71,.99),(.92,.91),(1,.74)]],n,p,origin=center,axis=axis)
    def pipe(self,key,points,r,n=8,aspect=1,up=(0,0,1)):
        pts=list(map(V,points))
        loops=[];last=None
        for i,a in enumerate(pts):
            axis=(pts[min(i+1,len(pts)-1)]-pts[max(0,i-1)]).normalized()
            side=axis.cross(V(up)) if last is None else (last-axis*last.dot(axis))
            if side.length<.0001:side=axis.orthogonal()
            side.normalize();last=side
            vertical=axis.cross(side)
            radius=r[i] if isinstance(r,(list,tuple)) else r
            loops.append([a+(side*cos(tau*j/n)+vertical*aspect*sin(tau*j/n))*radius for j in range(n)])
        self.loft(key,loops)
    def orbit(self,key,z,a,b,r,c=0,d=0,p=.82,n=32):
        self.pipe(key,[(c+a*signed(cos(tau*i/n),p),d+b*signed(sin(tau*i/n),p),z) for i in range(n+1)],r,6)
    def tailored(self,key,profile,folds=(),n=28,step=1.1,warp=None,p=.91):
        """A single fabric surface. Each fold has position, rake, bias,
        depth, width and facing angle. Fabric bunches on the loaded side
        and stretches flat across the opposite side of a joint.
        """
        rows=[(*r,0,0)[:5] for r in profile]
        samples=[]
        for lo,hi in zip(rows,rows[1:]):
            count=max(1,math.ceil((hi[0]-lo[0])/step))
            samples.extend(tuple(a+(b-a)*i/count for a,b in zip(lo,hi)) for i in range(count))
        samples.append(rows[-1])
        rings=[]
        for z,dx,dy,ox,oy in samples:
            ring=[]
            for i in range(n):
                t=tau*i/n
                x,y=cos(t),sin(t)
                delta=.09*sin(5*t+.23*z)+.07*cos(3*t-.33*z)
                for center,rake,bias,depth,width,angle in folds:
                    f=(z-center-rake*x-bias*y-.32*sin(2*t+.24*z))/width
                    if abs(f)>3:continue
                    side=(.5+.5*cos(t-angle))**1.4
                    delta+=depth*side*(math.exp(-f*f)-.71*math.exp(-2.9*(f+.97)**2))
                pos=V((ox+(dx+delta)*signed(x,p),oy+(dy+delta)*signed(y,p),z))
                ring.append(V(warp(pos,t)) if warp else pos)
            rings.append(ring)
        def swatch(j,i):
            return key(samples[j][0],tau*(i+.5)/n) if callable(key) else key
        self.loft(swatch,rings)
        return {row[0]:ring for row,ring in zip(samples,rings)}

    def seam(self,key,ring,r):
        self.pipe(key,ring+[ring[0]],r,6)
    def export(self):
        name=self.name
        mesh=bpy.data.meshes.new(name+'_Patterns')
        # Blender is right handed. Reflect Y and reverse winding for Unreal.
        mesh.from_pydata([(x,-y,z) for x,y,z in self.verts],[],self.faces)
        mesh.update()
        mesh.materials.append(mat)
        for poly,smooth in zip(mesh.polygons,self.smooth):poly.use_smooth=smooth
        uv=mesh.uv_layers.new(name='UVMap')
        uv.data.foreach_set('uv',np.array(self.uv,dtype=np.float32).ravel())
        assert not mesh.validate(verbose=True),name
        ob=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(ob)
        parts[name[9:]]=ob
        if FIELD and name not in BODY:return
        bpy.ops.object.select_all(action='DESELECT')
        ob.select_set(True);bpy.context.view_layer.objects.active=ob
        bpy.ops.export_scene.fbx(filepath=str(OUT/(name+'.fbx')),use_selection=True,
            object_types={'MESH'},apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',
            axis_forward='Y',axis_up='Z',mesh_smooth_type='FACE',bake_anim=False,path_mode='STRIP')
        coords=np.array(self.verts)
        records.append(dict(name=name,minimum=coords.min(axis=0).tolist(),maximum=coords.max(axis=0).tolist(),
            tris=sum(len(f)-2 for f in self.faces)))
        print('ANGLER_EXPORT',records[-1])

parts={};records=[]
# Hip origin. Cut the torso at anatomical levels, with a loose storm-shell
# hem under the flotation vest. The pack and vented harness ride on the vest.
m=Cut('Body')
# Rounded seat and narrow saddle tucked between the two moving hips.
def seat(q,t,j):
    q.x*=1-.13*math.exp(-(q.y/2.6)**2)
    q.z+=1.35*(q.y/16)**2
    return q
m.shape('olive',[(-10.6,2.8,1.6),(-9.8,5.3,3.6,-1.2),(-8,7.6,8.8,-1.45),
    (-6.2,9.5,13,-1.8),(-3.4,10.7,16,-1.5),(-.6,10.8,17,-1.1),
    (2,10.3,16,-.8),(6,9.8,14)],36,.88,.16,alter=seat)
# A fitted storm hem drops behind the belt. Bias creases radiate from the
# pack's compression straps. The narrow binding follows the same surface.
def hem(q,t):
    q.z+=min(1,max(0,(15-q.z)/12))*(1.25*cos(t)+.45*sin(3*t-.6))
    return q
coat=m.tailored('shell',[(-3.8,12.6,18.3,-.6),(-3.1,13.8,19.6,-.5),
    (-2,13.95,19.7,-.5),(1,13.7,19.5,-.6),(5,13,18.4,-.3),
    (8,12.4,17.6),(12,12.1,17.7),(16,11.2,16.8)],
    [(-.7,1.4,.83,.76,1.4,pi),(4.7,-1.25,1.35,1.,1.3,pi),
     (7.6,1.5,-2,.88,1.35,.45),(10,-1.8,.8,.85,1.3,-1.6),
     (12.2,1.1,-1.4,1.,1.5,2.3)],36,.92,hem,.83)
m.seam('tape',coat[-3.1],.41)
# Sloping raglan yoke beneath the vest. The upper sleeve can rotate into
# this continuous layer instead of butting a spherical cap against the pack.
m.shape('fold',[(26,8.9,14,.8),(34,8.7,17,1),(39,8.6,20.9,1.6),
    (43,8.15,22.4,1.55),(47,8.3,22.8,1.5),(49,8.2,21.9,1.2),
    (51,7.8,19.3,1),(52.8,7.63,14.2,1),(54,7.4,10.7,1),
    (55,6.8,7.1,1)],40,.73,.45)
m.shape('pack',[(14,12,16),(14.6,13.6,17.6),(16,14.2,18.2),(22,14.3,18.6,.4),(29,15.3,19.4,1),(38,15.2,19.8,1.7),(43,14.6,19.6,2),(48,13.2,19.7,2),(51,11,17,2),(53,9,14,2)],40,.77,.16)
for z,dx,dy,c in [(16,14.5,18.3,0),(23,14.7,18.7,.5)]:
    m.shape('tape',[(z-1.6,dx-.5,dy-.3),(z-1.4,dx,dy),(z+1.4,dx,dy),(z+1.6,dx-.5,dy-.3)],36,.72,origin=(c,0,0))
    m.orbit('thread',z-1,dx+.08,dy+.08,.085,c=c,p=.72)
for s in (-1,1):
    m.pipe('tape',[(-12,10*s,25),(-10.9,11.4*s,43),(-8.1,12*s,48),(-5,12.7*s,51),(0,13*s,52.8),(4.7,13*s,53.1),(9.1,12.7*s,51.3),(13,11.9*s,47),(15,10.4*s,41),(17,8.6*s,33),(16,8*s,20)],2.6,16,.33,(1,0,0))
    m.pipe('rim',[(-10.8,12*s,42),(-8.1,12*s,49),(-3.7,13*s,52.4),(1,13*s,53.7),(5,13*s,53.9),(10,12.6*s,52),(14.1,11.6*s,47),(16,10.4*s,42)],.38)
    # Contoured front fly pouches.
    m.pod('panel',(15.6,8.6*s,29),(3.6,6.4,8.3))
    m.pod('pack',(18.4,8.6*s,32.7),(1.65,6.2,3.3))
    m.pod('tape',(20,8.6*s,29.2),(.5,1.75,3))
    m.pod('zip',(20.6,8.6*s,29.4),(.43,1.5,1))
    m.pod('orange',(15.7,9.9*s,42.3),(.8,2.9,1.3))
    m.pod('tape',(-3.1,17.7*s,9.6),(6,3.25,6.4))
    m.pod('knee',(-3.3,19*s,9.1),(5.8,2.9,5))
    m.pod('tape',(-3.5,19*s,12.6),(6.2,3.3,1.75))
    m.pod('brass',(-9.2,19.4*s,12.4),(.47,1.1,.66))
    for h in (17,23):m.pod('zip',(-10.4,16*s,h),(1,2.1,1.6))
# Back pack with fitted shoulder yoke, shaped lumbar section and rolled seams.
m.shape('tape',[(16,3,9,-13),(17,4,12,-13),(21,5,13.3,-13),(32,5.7,14,-12.5),(41,5.2,13.6,-12),(46,4.5,12,-11.5),(49,2.3,8,-10)],36,.47)
m.shape('panel',[(17,2,9,-16),(18,4.4,11.8,-16),(21,5.5,12.8,-16),(27,5.6,13,-16),(33,5.3,13.3,-16),(38,5.1,13.1,-15.6),(43,4.3,12.6,-15.1),(46,3.9,11.5,-14),(48,2.8,9.6,-13.6),(48.6,1,8,-12)],36,.48,.1)
for s in (-1,1):
    # Dual zipped channels, compression tabs and daisy-chain webbing.
    for key,x,r in [('tape',0,.59),('thread',-.39,.11)]:
        m.pipe(key,[(-18+x,11*s,19),(-18.5+x,12.1*s,26),(-18.5+x,12.7*s,34),(-18.1+x,12.4*s,40),(-16.6+x,11.6*s,44),(-16+x,10.5*s,46),(-16+x,7*s,47.8),(-16+x,0,48.6)],r)
    for z in (21,27,33):
        m.pod('tape',(-21.25,9.8*s,z),(.6,1.32,2.65))
        m.pod('zip',(-21.94,9.8*s,z-1.8),(.22,1.41,.38))
    m.pipe('orange',[(-19.2,11.7*s,39),(-19.6,12.6*s,36),(-19.6,12*s,34.2),(-19.3,11.5*s,36),(-19.2,11.7*s,39)],.21)
    m.pod('tape',(-12.7,12.8*s,28),(3.4,1.4,5.1))
    m.pod('brass',(-14,14.2*s,28),(.91,.28,.79))
m.pod('pack',(-21.8,0,25.4),(2,8.4,6.9))
m.pod('tape',(-23.6,0,28),(.6,8.1,.82))
m.pod('orange',(-24.27,1.5,28),(.16,4.1,.29))
m.pipe('metal',[(-24.4,-5.5,28.4),(-24.6,-5.3,26.6)],.43)
m.pipe('orange',[(-24.4,-5.3,27.3),(-24.5,-5.1,24.5),(-24.5,-4.5,24.5),(-24.4,-5.3,27.3)],.23)
m.pod('tape',(-21.1,0,38.7),(.64,5.3,3.75))
m.pod('olive',(-21.77,0,38.7),(.18,4.82,3.3))
# Embroidered mountain and sun, echoing the menu mark.
m.pipe('orange',[(-21.97,-1.8,40.3),(-22.22,-1.8,40.3)],.95,24,(1),(0,0,1))
m.pipe('light',[(-22.1,-4,37.8),(-22.1,-1.7,39.3),(-22.1,-.2,38.5),(-22.1,1.8,40.2),(-22.1,4,37.8)],.215)
m.pipe('light',[(-22.1,-3,37),(-22.1,3,37)],.18)
# A collapsed hood sits on the pack rather than standing around the throat.
def hood_drop(q,t):
    q.z+=(-3.2*max(0,-cos(t))**2+.82*sin(3*t)+.41*cos(5*t))*min(1,(q.z-45)/7)
    return q
hood=m.tailored(lambda z,t:'shell' if z<54 else 'fold',
    [(45,6.1,8.1,-5.7),(48,9.5,12.4,-4.8),(50,11.71,13.5,-3.72),
     (51.84,11.3,13.4,-3.36),(53,12.39,13.85,-3.4),(54,12.13,13.71,-2.7),
     (55.85,10.38,11.34,-1.78),(56.36,9.64,10.22,-.58),(56.58,8.16,8.48,.33)],
     [(50.1,.63,-2.1,.84,1.14,3.2),(52.3,-.3,2.22,1.1,1.21,2.41),
      (53.8,-1.45,-1.82,.93,1.09,4.29)],n=36,step=.81,warp=hood_drop)
m.seam('fold',hood[54],.25)
m.export()

# Head pivot at the nape. The face and nose share a continuous surface;
# cheekbones, nasal bridge, lip line and chin hold up in the orbit view.
m=Cut('Head')
def face(q,t,j):
    y,z=abs(q.y),q.z
    if cos(t)>0:
        tip=1.87*math.exp(-((z-11.02)/.94)**2-(y/1.19)**2)
        bridge=1.08*math.exp(-((z-12.94)/2.37)**2-(y/.95)**2)
        cheek=.51*math.exp(-((z-12.04)/1.71)**2-((y-4.3)/1.73)**2)
        jaw=.65*math.exp(-((z-6.4)/1.03)**2-(y/2.4)**2)
        q.x+=tip+bridge+cheek+jaw
    q.z+=max(0,1-abs(z-5.6)/4.)*1.1*min(1.,y/6.)
    return q
m.shape('skin',[(-4,5.81,5.54),(.8,5.97,5.84),(3.93,6.28,5.85,.23),(4.64,7.51,5.94,1.12),
    (5.3,7.94,6.15,1.62),(6.31,8.14,6.35,1.59),(7.5,8.17,6.72,1.51),
    (8.19,8.39,6.93,1.63),(8.52,8.47,7.06,1.62),(8.91,8.53,7.17,1.63),
    (9.82,8.79,7.36,1.12),(10.33,8.83,7.41,1.04),(10.62,8.98,7.47,.94),
    (11.1,9.01,7.54,.88),(11.79,9.11,7.56,.79),(12.52,9.21,7.61,.54),
    (13.8,9.14,7.69,.32),(15.4,9.29,7.89,.22),(17.8,9.21,7.82),
    (21,9.01,7.75,-.44),(24,6.43,5.89,-.81),(25.7,3.46,3.07,-1)],56,.87,alter=face)
m.pipe('hair',[(9.57,-2.24,8.32),(9.95,-1.24,8.48),(10.13,-.52,8.55),
               (10.14,0,8.48),(10.13,.52,8.55),(9.95,1.24,8.48),(9.57,2.24,8.32)],
       (.05,.086,.103,.11,.103,.086,.05),8,.77)
m.shape('hair',[(6.1,3.12,4.97,-3.77),(7.6,3.64,5.91,-3.55),
    (10.2,5.41,7.68,-3.04),(13.8,7.21,7.87,-2.54),
    (16.3,7.74,8.21,-2.15),(18.3,6.61,7.38,-1.97)],36,.87,.6,
    alter=lambda q,t,j:(q.x,q.y,q.z+.24*sin(11*t)+.35*cos(7*t)))
for s in (-1,1):
    m.shape('skin',[(9.68,.55,.42),(10.38,1.03,.76),(12.48,1.53,.89),
                    (13.88,1.25,.91),(14.39,.64,.51)],14,.92,origin=(-.32,7.52*s,0))
    m.pipe('skin',[(.18,8.28*s,12.64),(.71,8.32*s,13.58),(.31,8.24*s,14.27),
                   (-.8,8.28*s,14.21),(-1.64,8.23*s,13.47),(-1.55,8.33*s,11.97),(-.92,8.13*s,10.45)],
           (.17,.24,.26,.27,.25,.19,.12),7)
    m.pipe('hair',[(-2.08,7.57*s,15.69),(-2.23,7.58*s,12.46),(-2.34,7.21*s,9.26)],(.72,.47,.18))
    m.pipe('tape',[(7.7,7*s,14.43),(4.59,7.89*s,14.77),(1.8,8.1*s,14.51),(-.99,8.11*s,14.39),(-3.68,7.63*s,13.65)],.31,8,1.29)
    m.pipe('orange',[(4.97,8.21*s,14.82),(2.75,8.37*s,14.68)],.115,6)
    def camber(q,t,j):
        lateral=(q.y-4.13*s)*s
        return (q.x-.056*q.y*q.y,q.y,q.z+.145*lateral)
    for k,x,half_width,half_height in [('shade',10.69,3.8,2.23),('visor',10.97,3.46,1.94)]:
        m.shape(k,[(h*half_height,r*.39,r*half_width) for h,r in
                   [(-1,.4),(-.89,.72),(-.53,.9),(.27,1),(.77,.96),(1,.71)]],24,.72,
                origin=(0,0,14.2),alter=lambda q,t,j:camber(V((q.x+x,q.y+4.13*s,q.z)),t,j))
m.pipe('tape',[(10.58,-1.64,15.17),(10.94,0,15.47),(10.58,1.64,15.17)],.32)
# The folded neck tube tucks below the chin and rises over the nape.
gaiter=m.tailored('fold',[(-5.,7.2,7.68),(-2.,8.92,8.91),(-.5,8.61,8.5),
    (1.2,8.21,8.03), (2.8,7.72,7.47),(4.02,7.66,7.32),(5.05,7.55,7.28)],
    [(-1.3,1.1,-1.2,1.12,.97,3.5),(1.24,.16,1.73,.83,1.08,3.04),
     (2.7,-1.5,-1.5,.69,1.14,.07)],n=36,step=.67,
    warp=lambda q,t:(q.x,q.y,q.z+(.18*sin(3*t)-2.08*cos(t)+.47*sin(t))*((q.z+5)/10)))
m.seam('fold',gaiter[5.05],.2)
# Six-panel canvas cap, cambered visor, ventilation eyelets and strap.
crown=len(m.verts)
m.shape('olive',[(16,9,7.6),(16.4,10.35,8.45),(18,10.52,8.8),(21.5,10.1,8.6),(24,9.3,7.9),(26,7.65,6.4),(27.7,5.3,4.6),(28.6,2.3,2),(28.8,.55,.54)],48,.9)
m.shape('knee',[(15.9,10.2,8.44),(16.2,10.52,8.67),(17,10.6,8.8),(17.5,10.44,8.82)],40,.91)
m.orbit('thread',17.27,10.54,8.84,.102,p=.91)
for i in range(6):
    a=tau*i/6+pi/6
    m.pipe('knee',[(signed(cos(a),.9)*x,signed(sin(a),.9)*y,z) for x,y,z in [(10.63,8.87,17.4),(10.36,8.81,21.2),(9.4,8.02,24),(7.9,6.57,26),(5.45,4.7,27.7),(2.34,2.1,28.7),(.31,.27,28.9)]],.122,6)
    a+=pi/6
    m.pipe('tape',[(8.6*cos(a),7.3*sin(a),24.3),(9.18*signed(cos(a),.9),7.86*signed(sin(a),.9),24.6)],.32,10)
m.pod('knee',(0,0,28.84),(.86,.86,.39))
m.shape('hair',[(16,.27,4.1),(18.4,.35,4.1),(20.2,.34,3.57),
     (21.44,.32,2.54),(21.96,.25,.77)],22,.76,origin=(-10.37,0,0),
     alter=lambda q,t,j:(q.x+.047*q.y*q.y+.097*max(0,q.z-18),q.y,q.z))
m.pipe('tape',[(-10.9+.047*y*y,y,17.2) for y in (-5,-3,-1,1,3,5)],.37,8,2.08)
m.pod('brass',(-11,-2,17.23),(.31,.71,.84),n=12)
def visor(pt,t,i):return (pt.x,pt.y,pt.z-.018*pt.y**2-.18*(pt.x-9))
m.shape('knee',[(16.7,5.69,9.01),(16.81,5.96,9.3),(17.11,5.96,9.3),(17.26,5.65,9)],44,.72,origin=(11.9,0,0),alter=visor)
m.pod('orange',(10.06,0,20.79),(.42,3.57,1.66))
m.pipe('light',[(10.62,-2.4,20.7),(10.62,-.3,21.6),(10.62,.62,20.3),(10.62,2.32,21.3)],.19)
for v in m.verts[crown:]:
    if v.z>17.55:v.z=17.55+(v.z-17.55)*.83
m.export()
# Each upper sleeve is one loft with a contoured shoulder inset. Its
# outer seam follows the deltoid instead of circling a cylindrical arm.
m=Cut('Upper')
def raglan(q,t):
    q.z+=max(0,1-abs(q.z+8)/14)*(3.45*cos(t)-1.75*sin(t))
    return q
upper=m.tailored(lambda z,t:'fold' if z>=-8 else 'shell',
    [(-36.4,1.3,1.65),(-35,4.4,4.3),(-33.3,5.5,5.64),(-31,6.12,6.08,-.32),
     (-28.4,6.2,6.2,-.36),(-24,5.87,5.91),(-20,6.4,6.33,.26),
     (-15.4,6.97,6.45,.3),(-12,7.17,6.78,.16),(-8,6.84,6.78),
     (-5,7.23,7.06,-.36,-.3),(-2,7.57,7.14,-.55,-.6),
     (1,7.43,6.79,-.55,-.9),(3.8,6.22,5.88,-.32,-1.36),
     (5.6,4.62,4.1,-.23,-1.58),(6.49,2.48,2.31,0,-1.61),(6.86,.93,.81,0,-1.66)],
    [(-29.1,1.9,-2.1,1,1.25,.15),(-25.9,-1.73,1.57,1.19,1.31,.71),
     (-23.8,1.16,-1.7,.83,1.24,2.7),(-21.4,-2.8,-.4,.85,1.27,4.44),
     (-17.8,2.1,-2.13,.73,1.27,1.97),(-10.8,-2.54,1.52,.58,1.42,3.05),
     (-6.2,2.47,-.72,.5,1.54,.4)],step=1,warp=raglan)
m.seam('fold',upper[-8],.143)
# Short contrast bar tack at the outside of the sleeve seam.
m.pipe('orange',upper[-8][5:8],.17,6)
m.export()
m=Cut('Fore')
def forearm(q,t):
    q.z+=max(0,1-abs(q.z+21)/7)*(.95*cos(t)-.72*sin(t))
    return q
fore=m.tailored(lambda z,t:'fold' if z<-21 else 'shell',
    [(-28.2,3.64,3.49),(-27.8,4.26,4.12),(-24.8,4.63,4.35),
     (-22,4.96,4.72),(-21,5.05,4.74),(-19,5.22,4.94),
     (-16,5.28,5.16,.2),(-12.2,5.64,5.38,.31),(-8.2,6.18,5.8,.32),
     (-5,6.41,6.16,.07),(-2,6.21,5.97),(.4,5.92,5.81,-.23),
     (2.3,5.36,5.31,-.11),(4.5,3.81,3.72),(5.6,1.73,1.73)],
    [(-20.1,-.4,.45,.55,1.08,1.5),(-18,1.1,-1.34,.92,1.23,2.55),
     (-14.8,-.6,2.42,.68,1.36,1.1),(-9.4,1.56,-3.,.66,1.44,2.49),
     (-6.63,-1.63,-1.86,.93,1.34,.42),(-3.21,.86,1.23,.88,1.29,1.06)],
    step=.92,warp=forearm)
m.seam('orange',fore[-21],.113)
m.seam('tape',fore[-27.8],.33)
m.export()

# Legs use +Y for the outseam. Mirror the left pair in the pose to put
# pockets on opposite sides while keeping one thigh and one shin asset.
m=Cut('Thigh')
def knee_bias(q,t):
    q.z+=max(0,1-abs(q.z+34)/9)*(1.93*cos(t)+.87*sin(t))
    return q
thigh=m.tailored(lambda z,t:'knee' if z<-34 else 'olive',
    [(-47,2.33,2.1),(-45,5.5,5.22),(-42,7.5,6.66),(-40,7.83,6.91),
     (-37.6,7.68,6.99),(-34,7.32,6.9),(-30.3,7.71,7.14,.32),
     (-26,8.32,7.49,.67),(-22,8.9,7.93,.4),(-16,9.42,8.43),
     (-11.3,10.34,8.67,-.23,-.56),(-7.8,10.74,9.12,-.66,-.75),
     (-4,11.38,9.47,-1.12,-.75),(0,10.75,9.15,-1.21,-.41),
     (3.2,9.56,8.54,-1.13,-.45),(6.6,7.2,6.57,-.55)],
    [(-40.1,-1.1,-1.9,.84,1.41,3.58),(-36.7,1.77,2.02,.92,1.47,2.86),
     (-32.04,-1.7,-2.31,.93,1.58,3.27),(-28.7,2.17,.25,.78,1.5,.31),
     (-23.8,-1.4,2.47,.6,1.8,3.5),(-14.8,1.94,-2.7,.91,1.54,.31),
     (-9.03,-2.26,1.56,.76,1.59,3.66)],step=1.24,warp=knee_bias,p=.86)
m.seam('knee',thigh[-34],.168)
# A low-profile bellows pocket curves over the thigh.
def pocket(q,t,j):
    return (q.x,q.y-.034*q.x*q.x+.06*q.z,q.z-.16*q.x)
m.shape('knee',[(-6.8,4,.61),(-5.9,5.4,.86),(-1.6,5.74,.98),(3,5.8,.87),
         (5.2,5.42,.82),(5.8,4,.57)],20,.47,origin=(.6,8,-20.6),alter=pocket)
m.shape('olive',[(2,5.19,.33),(2.46,5.77,.51),(5.89,5.83,.39),(6.28,5.44,.31)],
        20,.47,origin=(.6,8.91,-20.6),alter=pocket)
m.pipe('tape',[(-3.6,9.06,-17.26),(.5,9.64,-18),(4.9,9,-18.76)],.14,6)
m.export()
m=Cut('Shin')
shin=m.tailored(lambda z,t:'olive' if z<-10 else 'knee',
    [(-38,5.9,5.64),(-30,6.17,5.83),(-27,6.45,6.04),(-24.2,6.75,6.29,-.56),
     (-21.7,6.48,6.22,-.95),(-18.4,6.9,6.54,-1.28),(-15.2,7.27,6.76,-1.03),
     (-12.7,7.38,6.94,-.64),(-10,7.42,6.84,-.33),(-6.9,7.17,6.63),
     (-4,7.15,6.52),(-1.8,7.38,6.76),(.1,7.29,6.48),(3,6.64,6.08),(5.1,4.62,4.77),(6.23,1.6,1.5)],
    [(-25.5,1.2,.68,1.16,1.38,1.86),(-21.9,.14,-1.49,.87,1.44,3.72),
     (-18.27,-1.08,2.7,.65,1.46,.78),(-12.73,1.1,1.65,.63,1.42,2.38),
     (-6.32,-.63,-1.5,.96,1.36,3.4),(-3.2,1.07,2.33,.67,1.17,2.85)],
     step=1.24,warp=lambda q,t:(q.x,q.y,q.z-max(0,1-abs(q.z+10)/8)*1.8*cos(t)))
m.seam('knee',shin[-10],.138)
m.shape('boot',[(-42,6.4,6.3),(-38,6.8,6.64),(-34,7.16,6.73),(-30,7.12,6.53),(-27,7.21,6.86),(-26.4,6.74,6.28)],28,.93,.31)
m.orbit('sole',-28,7.21,6.75,.66)
m.orbit('khaki',-27,7.21,6.82,.21)
m.export()
# Boot centred at the ankle, 10 cm above the sole.
m=Cut('Boot')
m.shape('sole',[(-9.52,13.4,5.49,5),(-9,14,5.86,5),(-7.2,14.3,6.21,5),(-6.6,14.16,6.36,5),(-5.8,13.5,6.21,5)],32,.59)
for i in range(7):
    for s in (-1,1):
        m.pod('sole',(-6.2+i*3.51,2.85*s,-9.56),(1.41,2.51,.44),n=8)
m.shape('boot',[(-7,13.4,6.21,5),(-5.4,13.9,6.24,5),(-3.3,13.4,6.18,5.05),(-1,12.55,6.16,4.61),(0,10.42,6.31,3.2),(2,8.64,6.29,1),(4,7.36,6.18,.36),(7.61,7.2,6.45),(9.2,7.2,6.36),(9.9,6.72,6.25)],32,.74)
m.orbit('khaki',-6.2,14.08,6.31,.33,c=5,p=.59)
m.pod('sole',(-7.3,0,-1.89),(1.12,4.89,4.21))
m.pod('sole',(15.6,0,-4.03),(3.34,5.42,2.43),p=.73)
m.pipe('khaki',[(-7.14,0,6.4),(-7.95,0,10),(-8.1,0,11.5),(-7,0,11.5),(-6.9,0,8)],.88,8,.4,(0,1,0))
for i in range(5):
    a=11.94-i*1.17;z=-.79+i*1.82
    for s in (-1,1):
        m.pipe('khaki',[(a,s*4,z),(a+.7,0,z+.5),(a-1.18,-s*4,z+1.82)],.235)
        m.pod('brass',(a,4*s,z),(.64,.56,.53),n=8)
m.orbit('sole',8,7.23,6.47,.83)
m.export()

# Wrist connections are registered to each actual contact, including reel knob.
for right in (True,False):
    m=Cut('Grip' if right else 'ReelHand')
    sign=1 if right else -1
    m.pipe('tape',[(-7,3.7*sign,-2),(-5,3.34*sign,-1),(-2.7,3.4*sign,0),(1,3.54*sign,.6),(3.42,3.2*sign,.51)],(3.6,3.82,4.01,3.74,2.67),16,.72,(0,1,0))
    m.pod('pack',(-.6,4.21*sign,0),(4.12,1.55,3.54),p=.69)
    m.pipe('rim',[(-2.6,5.76*sign,1),(1.83,5.57*sign,1.32)],.21)
    for i in range(4):
        a=-2.79+i*1.88
        m.pipe('tape',[(a,3.43*sign,-.52),(a,2.12*sign,-2.1),(a,.3*sign,-2.71),(a,-1.46*sign,-2.4),(a,-2.03*sign,-1.24),(a,-1.81*sign,.32)],(1.04,1.06,.98,.91,.83,.63),10)
    m.pipe('sole',[(-2.53,3.2*sign,1.4),(-1.7,1.73*sign,2.9),(0,-.21*sign,3.12),(1.57,-1.74*sign,2.42),(2.7,-2*sign,1.5)],(1.74,1.52,1.27,1.13,.83),12)
    m.export()
m=Cut('Handle')
ax=(1,0,0)
def turn(key,profile,origin=(0,0,0)):
    m.shape(key,[(h,r,r) for h,r in profile],28,1,origin=origin,axis=ax)
turn('cork',[(-26,1.43),(-25,1.67),(-17,1.38),(-7,1.28),(-5,1.46)])
turn('sole',[(-26.8,1.22),(-26.4,1.62),(-25,1.72)])
turn('shade',[(-5.5,1.48),(-3.6,1.42),(6,1.41),(7.6,1.57),(9.6,1.37)])
turn('cork',[(9.45,1.44),(11,1.52),(15,1.23),(16.91,1.3)])
turn('tape',[(16.4,1.36),(17.4,1.21),(18.6,.82),(19.6,.56)])
for z,r in [(-25,1.73),(-6,1.49),(6.7,1.54),(9.4,1.49),(16.81,1.36),(18.17,1.12)]:
    turn('brass',[(z,r),(z+.28,r)])
m.pipe('metal',[(.65,0,-1.3),(0,0,-3.6),(-1,0,-6.43)],(.68,.85,.99),16)
turn('tape',[(-5,1),(-4,1.6),(-1,2.77),(1,2.53),(2.6,1.84),(3.32,1.91)],(0,0,-7.5))
turn('metal',[(1.51,2.25),(3.35,3.4),(4.6,3.32),(5,2.73)],(0,0,-7.5))
turn('line',[(4.55,2.94),(7.33,2.94)],(0,0,-7.5))
turn('brass',[(7.23,3.22),(7.64,3.21),(7.9,2.83)],(0,0,-7.5))
turn('tape',[(7.67,2.31),(8.25,2.17),(8.81,.87)],(0,0,-7.5))
m.pipe('metal',[(5.2+4.6*sin(i*pi/22),3.91*cos(i*pi/22),-7.5-4*sin(i*pi/22)) for i in range(23)],.156)
m.pipe('metal',[(-1,-3,-7.5),(-1,3,-7.5)],1.56,20)
m.export()
m=Cut('Crank')
m.pipe('metal',[(0,0,0),(0,-4,0),(1,-5.2,0),(5.42,-6.9,0),(5.42,-9.68,0)],(.76,.74,.59,.49,.81),16)
m.pipe('sole',[(5.42,-7.61,0),(5.42,-9.5,0),(5.42,-11.52,0)],(1.52,2.02,1.53),20)
m.export()
m=Cut('Shaft')
m.shape('shade',[(-.14,.57,.57),(25.21,.54,.54)],12,1,axis=ax)
m.shape('brass',[(22.8,.67,.67),(23.7,.67,.67)],12,1,axis=ax)
m.pipe('metal',[(22,0,-.32),(24.5,0,-1.7),(25,0,-1.7)],.22)
m.pipe('metal',[(25,.89*cos(i*tau/16),-2.24+.89*sin(i*tau/16)) for i in range(17)],.18,6)
m.export()
if FIELD:assert {r['name'] for r in records}==BODY
(OUT/'angler.json').write_text(json.dumps(records,indent=2),encoding='utf8')
print('ANGLER_TOTAL',len(records),sum(o['tris'] for o in records))
if FIELD and '--preview' not in sys.argv:sys.exit(0)
# Assemble a matching neutral pose in the source file. Exported FBX files
# stay in bind space at their individual joint pivots.
def pose(name,p,q=None,scale=(1,1,1),copy=False):
    obj=parts[name]
    if copy:
        obj=obj.copy();bpy.context.collection.objects.link(obj)
    obj.location=(p[0],-p[1],p[2])
    if q:
        obj.rotation_mode='QUATERNION'
        obj.rotation_quaternion=Quaternion((q.w,-q.x,q.y,-q.z))
    obj.scale=scale
def bone(name,p,b,length,copy=False):
    d=V(b)-V(p)
    pose(name,p,V((0,0,-1)).rotation_difference(d.normalized()),(1,1 if copy else -1,d.length/length),copy)
def joint(a,b,pole,l1,l2):
    axis=b-a;d=axis.length;axis.normalize()
    u=(pole-axis*axis.dot(pole)).normalized()
    x=(l1*l1-l2*l2+d*d)/(2*d)
    return a+axis*x+u*sqrt(max(0,l1*l1-x*x))
hip=V((0,0,94))
pose('Body',hip);pose('Head',hip+V((3,0,56)))
g=V((45,12,120))
q=Quaternion((0,1,0),-.29)
pose('Handle',g,q);pose('Grip',g,q)
spindle=g+q@V((-1,0,-7.5))
pose('Crank',spindle,q)
knob=spindle+q@V((5.42,-9.5,0))
pose('ReelHand',knob,q)
for s in (-1,1):
    a=hip+V((0,9.6*s,0));b=V((-4*s,16*s,10))
    k=joint(a,b,V((1,.14*s,0)),42,43)
    bone('Thigh',a,k,42,s==1);bone('Shin',k,b,43,s==1)
    pose('Boot',b,Quaternion((0,0,1),.16*s),copy=s==1)
    a=hip+V((2,20.4*s,46))
    b=(g if s==1 else knob)+q@V((-6,3.7*s,-2))
    e=joint(a,b,V((-.18,s*.71,-1)),31,26)
    bone('Upper',a,e,31,s==1);bone('Fore',e,b,26,s==1)
for i in range(8):
    r=1-.057*i
    pose('Shaft',g+q@V((19+i*25,0,0)),q,(1,r,r),i>0)
scene.world=bpy.data.worlds.new('Cloudsoft')
scene.world.use_nodes=True
b=next(n for n in scene.world.node_tree.nodes if n.type=='BACKGROUND')
b.inputs[0].default_value=(.18,.22,.26,1)
b.inputs[1].default_value=.61
bpy.ops.mesh.primitive_plane_add(size=3000,location=(0,0,-.12))
ground=bpy.context.object
deck=bpy.data.materials.new('Studio');deck.diffuse_color=(.15,.185,.185,1)
ground.data.materials.append(deck)
for name,pos,r,power,col in [('Sky',(-160,-135,249),130,720000,(1,.9,.75)),('Rim',(126,-28,257),91,940000,(.78,.89,1)),('Softbox',(-40,157,152),80,220000,(1,1,1))]:
    lamp=bpy.data.lights.new(name,'AREA');lamp.energy=power;lamp.shape='DISK';lamp.size=r;lamp.color=col
    obj=bpy.data.objects.new(name,lamp);bpy.context.collection.objects.link(obj)
    obj.location=pos;obj.rotation_euler=(V((0,0,103))-V(pos)).to_track_quat('-Z','Y').to_euler()
cam=bpy.data.cameras.new('Review');scene.camera=bpy.data.objects.new('Review',cam)
bpy.context.collection.objects.link(scene.camera)
cam.clip_end=2500
scene.render.engine='CYCLES';scene.cycles.samples=5;scene.cycles.use_denoising=True
scene.render.resolution_x=800;scene.render.resolution_y=900;scene.render.resolution_percentage=100
scene.view_settings.view_transform='AgX'
if FIELD:
    OUT=Path(tempfile.gettempdir())/'WildwaterFieldAngler'
    OUT.mkdir(parents=True,exist_ok=True)
for review,location,target,lens in [('Back',(-264,-84,172),(0,0,93),42),('Front',(207,-164,180),(14,0,102),40)]:
    scene.camera.location=location
    scene.camera.rotation_euler=(V(target)-V(location)).to_track_quat('-Z','Y').to_euler()
    cam.lens=lens
    scene.render.filepath=str(OUT/(review+'.png'))
    if not FIELD and review=='Back':bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'JourneyAngler.blend'))
    bpy.ops.render.render(write_still=True)
