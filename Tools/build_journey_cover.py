"""Build the two shore meshes in an isolated Blender scene. Positions in lake cm."""
from pathlib import Path
import bpy
from math import sin, cos, tau, pi, sqrt, ceil
from random import Random
from mathutils import Vector as V

OUT = Path(__file__).resolve().parents[1] / 'ArtSource' / 'JourneyCover'
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
rng = Random(99231)
rand = rng.uniform
Z = V((0,0,1))
def polar(a):
    return V((cos(a),sin(a),0))

class Geometry:
    def __init__(self, origin):
        self.origin = V(origin)
        self.verts, self.faces, self.uv, self.slots = [], [], [], []

    def point(self, position):
        x,y,z = (position-self.origin)*.01
        self.verts.append((x,-y,z))
        return len(self.verts)-1

    def face(self, verts, slot, coords):
        self.faces.append(verts[::-1])
        self.uv.extend(coords[::-1])
        self.slots.append(slot)

    def export(self, name):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.verts, [], self.faces)
        mesh.update()
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        colors = {'Bark':(.16,.085,.047), 'Heartwood':(.33,.21,.117),
                  'Crevice':(.038,.022,.01), 'Reed':(.21,.26,.064), 'Plume':(.51,.35,.17)}
        names = list(dict.fromkeys(self.slots))
        for mat_name in names:
            mat = bpy.data.materials.new(mat_name)
            mat.diffuse_color = (*colors[mat_name],1)
            mesh.materials.append(mat)
        for p,slot in zip(mesh.polygons,self.slots):
            p.material_index = names.index(slot)
            p.use_smooth = slot in ('Bark','Reed','Plume')
        layer = mesh.uv_layers.new(name='Surface')
        layer.data.foreach_set('uv',[v for pair in self.uv for v in pair])
        bpy.ops.object.select_all(action='DESELECT')
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        assert not mesh.validate(), name
        bpy.ops.export_scene.fbx(filepath=str(OUT/(name+'.fbx')), use_selection=True,
            object_types={'MESH'},axis_forward='Y',axis_up='Z',mesh_smooth_type='FACE',
            add_leaf_bones=False,bake_anim=False,path_mode='STRIP')
        obj.location=(self.origin.x*.01,-self.origin.y*.01,0)
        print('COVER_MODEL',name,len(mesh.vertices),'verts',sum(len(f)-2 for f in self.faces),'tris',names)

wood = Geometry((1500,-230,0))

def limb(nodes,sides=13,split=False):
    """Continuous tapered bark with a parallel-transport frame and a splintered core."""
    points, radii = [], []
    for start,end in zip(nodes,nodes[1:]):
        a,b = V(start[:3]),V(end[:3])
        steps = ceil((b-a).length/(7 if sides>20 else 12))
        for j in range(steps):
            t = j/steps
            points.append(a.lerp(b,t))
            radii.append(start[3]+t*(end[3]-start[3]))
    points.append(V(nodes[-1][:3]))
    radii.append(nodes[-1][3])
    grooves=[rand(-.095,.105) for _ in range(sides)]
    phase=rand(0,tau)
    length=0
    x=(points[1]-points[0]).normalized().orthogonal().normalized()
    for i,(p,r) in enumerate(zip(points,radii)):
        axis=(points[min(len(points)-1,i+1)]-points[max(0,i-1)]).normalized()
        x=(x-axis*axis.dot(x)).normalized()
        y=axis.cross(x)
        last_length=length
        if i: length+=(p-points[i-1]).length
        ring=[]
        for j,k in enumerate(grooves):
            a=tau*j/sides+phase+.14*sin(.019*length)
            radius=r*(1+k+.06*sin(3*a+.035*length)+.07*cos(5*a-.025*length)+rand(-.037,.037))
            fray=rand(-.74,1.05)*r if split and i==len(points)-1 else 0
            ring.append(wood.point(p+radius*(cos(a)*x+.91*sin(a)*y)+axis*fray))
        if i:
            for j in range(sides):
                n=(j+1)%sides
                slot='Crevice' if grooves[j]+grooves[n]<-.134 else 'Bark'
                u,v=j/sides,(j+1)/sides
                low,high=last_length/138,length/138
                wood.face([prev[j],prev[n],ring[n],ring[j]],slot,[(u,low),(v,low),(v,high),(u,high)])
        prev=ring
    # Recess the exposed end grain between the torn edges.
    core=wood.point(p-axis*r*.72)
    for j in range(sides):
        wood.face([ring[j],ring[(j+1)%sides],core],'Heartwood',[(0,0),(1,0),(.5,1)])

limb([(1210,-486,-56,33),(1277,-403,-20,29),(1331,-354,1,32),
      (1390,-318,12,27),(1423,-290,27,25),(1470,-258,33,22),(1500,-222,32,25),
      (1535,-176,21,20),(1600,-151,11,17),(1642,-112,14,15),
      (1700,-75,10,13),(1757,-15,-4,10),(1782,8,-18,9)],45,True)
limb([(1486,-233,27,20),(1500,-218,62,14),(1528,-213,83,10),
      (1530,-191,98,9),(1547,-163,107,8),(1572,-153,111,6)],25,True)
limb([(1517,-218,72,7),(1509,-241,90,5),(1518,-248,113,4),(1507,-277,136,2),(1495,-286,153,.7)])
limb([(1518,-248,109,3),(1521,-244,132,2),(1518,-225,145,.6)])
limb([(1544,-169,103,6),(1562,-158,128,4),(1589,-162,140,3),(1595,-148,168,1.2)],15,True)
limb([(1560,-160,126,3),(1571,-135,134,2),(1570,-124,147,.8)])
limb([(1380,-328,6,17),(1361,-371,27,13),(1339,-427,32,10),(1333,-458,51,8),
      (1317,-503,57,6),(1312,-526,71,3),(1327,-584,83,1)],23,True)
limb([(1337,-447,46,7),(1363,-468,69,5),(1356,-497,80,4),(1367,-510,105,2)],13,True)
limb([(1357,-498,81,3),(1372,-520,84,2),(1392,-537,103,.6)])
limb([(1339,-425,32,6),(1319,-471,22,4),(1301,-509,-4,2)])
limb([(1599,-150,8,10),(1628,-120,37,7),(1643,-86,43,4),(1651,-68,58,3)],17,True)
limb([(1628,-120,36,4),(1647,-130,65,2),(1658,-116,76,.7)])
limb([(1280,-408,-18,21),(1255,-449,17,13),(1252,-443,51,9)],20,True)
limb([(1420,-290,26,9),(1382,-275,54,5),(1379,-267,68,4)],17,True)
for k in range(12):
    a=rand(0,tau)
    origin=V((1273,-405,-18))
    end=origin+polar(a)*rand(53,98)
    limb([(*origin,rand(6,12)),(*origin.lerp(end,.6)[:2],rand(2,32),rand(4,7)),
          (*end[:2],rand(-37,8),rand(1,4))],9)
wood.export('SM_BaySnag')

reeds = Geometry((700,-1800,0))
def blade(root,axis,side,reach,rise,drop,width,tone,slot='Reed',steps=5):
    # A folded, twisted leaf, each side narrowing independently toward its tip.
    twist=rand(-.45,.45)
    for i in range(steps+1):
        t=i/steps
        mid=root+axis*(reach*t**1.36)+Z*(rise*t-drop*t*t)
        w=width*(.04+.68*(1-t)+.47*sin(pi*t))
        across=(side+Z*(twist*t))*w
        row=[reeds.point(mid-across),reeds.point(mid+Z*(.29*w)),reeds.point(mid+across)]
        if i:
            for j in (0,1):
                x=tone+.05*j
                a,b=(i-1)/steps,t
                reeds.face([old[j],old[j+1],row[j+1],row[j]],slot,
                    [(x,a),(x+.04,a),(x+.04,b),(x,b)])
        old=row

def stalk(root,height,has_plume):
    lean=V((rand(-10,12),rand(-4,23),0))
    tone=rand(.02,.75)
    phase=rand(0,tau)
    def at(t):
        return root+Z*(height*t)+lean*t*t
    for i in range(6):
        t=i*.2
        row=[reeds.point(at(t)+polar(phase+j*tau/5)*(.95-.52*t)) for j in range(5)]
        if i:
            for j in range(5):
                n=(j+1)%5
                reeds.face([old[j],old[n],row[n],row[j]],'Reed',
                    [(tone,t-.2),(tone+.04,t-.2),(tone+.04,t),(tone,t)])
        old=row
    for j in range(6):
        angle=phase+j*2.87+rand(-.42,.42)
        t=.13+j*.116+rand(-.03,.03)
        length=height*rand(.25,.43)
        blade(at(t),polar(angle),polar(angle+pi/2),length*rand(.58,1),
              length*rand(.68,1.2),length*rand(.52,1.4)*(1-t*.85),
              rand(1.25,2.34),min(.88,tone+rand(0,.19)))
    if not has_plume:return
    # A nodding seed panicle with sprays of tapered spikelets.
    for j in range(18):
        t=j/18
        a=phase+2.4*j
        start=at(1)+V((0,10*t*t,21*t-6*t*t))
        blade(start,polar(a),polar(a+pi/2),rand(3,9)*(1-.68*t),
              rand(8,17),rand(1,6),rand(.58,1.13),rand(.1,.86),'Plume',2)

for cx,cy in [(265,-2130),(425,-2290),(830,-2460),(1030,-2550),
              (520,-1300),(745,-1200),(1150,-1260)]:
    for group in range(8):
        offset=polar(rand(0,tau))*sqrt(rng.random())
        center=V((cx+offset.x*136,cy+offset.y*67,-23))
        h=rand(106,172)*(1-.25*offset.length)
        for k in range(rng.randint(4,7)):
            stalk(center+polar(rand(0,tau))*rand(3,27),h*rand(.74,1.14),rng.random()<.29)
        for k in range(13):
            a=rand(0,tau)
            blade(center+Z*12,polar(a),polar(a+pi/2),rand(19,54),rand(49,92),
                  rand(20,57),rand(1.3,2.6),rand(.04,.87))
reeds.export('SM_ReedBeds')
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'JourneyCover.blend'))
