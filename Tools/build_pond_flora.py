"""Run in background Blender. All modelling coordinates below are centimetres."""
from math import pi, sin, cos, tau
from pathlib import Path
from random import Random
import struct
import sys

import bpy
import numpy as np
from mathutils import Vector as V

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'ArtSource' / 'PondFlora'
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.unit_settings.scale_length = .01
rng = Random(27182)
rand = rng.uniform
up = V((0, 0, 1))


def atlas():
    """Eight UV islands share one draw material. Gutter pixels extend each island."""
    resolution = 256
    grain_source = np.random.default_rng(73231)
    art = np.zeros((resolution*2, resolution*4, 3), dtype=np.float32)
    relief = np.zeros_like(art)
    finish = np.zeros_like(art)
    y, x = np.mgrid[0:resolution, 0:resolution].astype(np.float32)
    u, t = (np.clip((coord-8)/239, 0, 1) for coord in [x, y])
    s = u*2 - 1

    def mix(a, b, f):
        a = np.asarray(a, dtype=np.float32)
        return a + (np.asarray(b, dtype=np.float32)-a)*np.clip(f, 0, 1)[..., None]

    def line(d, width):
        return np.exp(-(d/width)**2)

    for tile in range(8):
        salt = grain_source.random(u.shape, dtype=np.float32) - .5
        mottled = (np.sin(17*u+18*t) + np.sin(22*t-14*u) + .6*np.cos(53*u+33*t))*.33
        ao = .78 + .22*t
        rough, transmission = .55, .34
        if tile < 2:
            # Primary ribs fan from the petiole. Secondary veins branch before
            # reaching a slightly discoloured waxy rim.
            ribs = u*13 + .14*np.sin(5*t+5*u)
            branch = np.abs((ribs+.5) % 1 - .5)
            main = line(branch, .045) * (1-.58*t)
            vein = line((t*11 - branch*1.1+.5) % 1-.5, .064) * (.45+branch)
            margin = line(1-t, .042)
            shade = t*.73 + mottled*.19 + main*.46 + vein*.14
            c = mix([28,65,41] if tile == 0 else [59,70,30],
                    [113,146,60] if tile == 0 else [158,148,59], shade)
            c = mix(c, [139,88,44], margin*.49 + np.maximum(0, salt-.34)*mottled)
            height = main*.8 + vein*.21 + margin*.45
            rough, transmission = .30, .18
        elif tile == 4:
            ridge = line(s, .057)
            fibres = .55*np.sin(93*u+1.5*t) + .31*np.cos(160*u-2*t)
            c = mix([19,51,46], [119,153,83], .12 + .62*t + .11*fibres + .15*ridge)
            c = mix(c, [182,163,87], line(1-np.abs(s),.065)*t*.55)
            height = .5*ridge + .11*fibres
            ao = .44 + .56*t
        elif tile == 7:
            c = mix([143,60,13], [255,206,56], t + .23*mottled)
            height = .44*salt
        else:
            # Pigment and relief follow the petals' length, with narrow
            # parallel folds, an irregular rim and a contrasting nectar guide.
            vein = np.cos(43*s + 1.4*np.sin(9*t+s*2))
            striae = np.sin(99*s+6*t)
            fold = .53*vein + .2*striae
            edge = np.abs(s)**2
            if tile == 2:
                c = mix([250,227,164], [255,246,236], t*3)
                c = mix(c, [199,73,108], .52*t**2 + .15*edge + .09*fold)
            elif tile == 3:
                c = mix([50,37,137], [155,156,242], .30+.32*edge+.24*t+.21*fold)
                guide = line(s, .41)*(1-np.clip((t-.41)*4, 0, 1))
                c = mix(c, [228,225,249], guide * (1+.34*fold))
                c = mix(c, [255,190,52], line(s, .14)*(1-np.clip((t-.33)*6, 0, 1)))
            elif tile == 5:
                c = mix([59,44,140], [197,201,255], .20 + .55*t + .13*edge + .16*fold)
            else:
                c = mix([172,156,224], [251,249,236], .17 + t + .12*fold)
            height = .34*fold + .17*edge
            transmission = .53
        dx, dy = np.gradient(height + .05*salt)
        n = np.stack((-dy, dx, np.ones_like(u)), axis=-1)
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        ox, oy = tile % 4 * resolution, tile // 4 * resolution
        region = np.s_[oy:oy+resolution, ox:ox+resolution]
        art[region] = c*(1+.058*salt[...,None]+.04*mottled[...,None])
        relief[region] = 127.5*(1+n)
        finish[region] = 255*np.stack((rough+.11*salt, transmission+0*t, ao), axis=-1)
    for index, pixels in [('Skin', art), ('N', relief), ('Surface', finish)]:
        h, w = pixels.shape[:2]
        with (OUT/('T_Pond_'+index+'.tga')).open('wb') as output:
            output.write(struct.pack('<BBBHHBHHHHBB',0,0,2,0,0,0,0,0,w,h,24,0))
            output.write(np.clip(pixels[:,:,::-1], 0, 255).astype(np.uint8).tobytes())


atlas()
material = bpy.data.materials.new('Botanical')
material.use_nodes = True
tree = material.node_tree
skin = tree.nodes.new('ShaderNodeTexImage')
skin.image = bpy.data.images.load(str(OUT/'T_Pond_Skin.tga'))
tree.links.new(skin.outputs['Color'], tree.nodes.get('Principled BSDF').inputs['Base Color'])


def radial(a):
    return V((cos(a), sin(a), 0))


class Plant:
    def __init__(self):
        self.points, self.faces, self.uv = [], [], []

    def grid(self, tile, around, along, surface):
        for i in range(along+1):
            row = []
            for j in range(around+1):
                u, t = j/around, i/along
                row.append(len(self.points))
                self.points.append(tuple(surface(u,t)))
                self.uv.append(((tile%4 + (8+239*u)/256)/4, (tile//4 + (8+239*t)/256)/2))
                if i and j:
                    self.faces.append((last[j-1], last[j], row[j], row[j-1]))
            last = row

    def export(self, name, position):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.points, [], self.faces)
        mesh.update()
        assert not mesh.validate()
        uv = mesh.uv_layers.new(name='Botanical')
        for loop in mesh.loops:
            uv.data[loop.index].uv = self.uv[loop.vertex_index]
        for polygon in mesh.polygons:
            polygon.use_smooth = True
        mesh.materials.append(material)
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        bpy.ops.object.select_all(action='DESELECT')
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.export_scene.fbx(filepath=str(OUT/(name+'.fbx')), use_selection=True,
            object_types={'MESH'}, apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS',
            global_scale=1, axis_forward='Y', axis_up='Z', mesh_smooth_type='FACE',
            use_tspace=True, bake_anim=False, path_mode='STRIP')
        obj.location = position
        print('POND_MODEL', name, len(self.faces)*2, 'triangles')

    def stalk(self, start, end, radius, tile=4, sides=5):
        direction = (end-start).normalized()
        left = direction.orthogonal().normalized()
        front = direction.cross(left)
        self.grid(tile, sides, 1, lambda u,t: start.lerp(end,t)
                  + (left*cos(tau*u)+front*sin(tau*u))*radius*(1-.49*t))

    def button(self, p, width, height):
        self.grid(7, 9, 4, lambda u,t: p + radial(u*tau)*width*sin(.04+t*(pi-.08))
                  + up*(-height*cos(.04+t*(pi-.08))))

    def leaf(self, p, angle, height, length, width, bend):
        axis, across = radial(angle), radial(angle-pi/2)
        twist = rand(-.75,.75)
        def surface(u,t):
            w = width*(.044+.79*(1-t)+.38*sin(t*pi))
            mid = p + up*(height*t-bend*t*t) + axis*length*t**1.7
            return mid + (across + axis*twist*t)*w*(2*u-1) + axis*abs(2*u-1)*w*.38
        self.grid(4, 2, 5, surface)

    def petal(self, p, angle, reach, rise, arch, width, tile, curl=.16):
        axis, across = radial(angle), radial(angle-pi/2)
        skew = rand(-.20,.20)
        def surface(u,t):
            s = 2*u-1
            w = width*(.047+sin(pi*t**1.27)**.72)
            mid = p + axis*(reach*t - .12*width*s*s*t) + up*(rise*t+arch*sin(t*pi))
            rim = width*curl*(s*s + .29*sin(6*s+4*t))*sin(pi*t)
            return mid + across*(w*s+skew*width*t*t) + up*rim
        detail = 4 if tile in (3,5) else 2
        self.grid(tile, detail, 5 if detail==4 else (2 if tile==6 else 4), surface)


pads = Plant()
for i in range(6):
    a = i*tau/6 + rand(-.12,.12)
    p = radial(a)*rand(29,41) + up*rand(.05,.54)
    radius = rand(11.5,17.9)
    notch = rand(.085,.29)
    facing = a + rand(-2.1,2.1)
    def blade(u,t):
        angle = facing - (notch+(tau-2*notch)*u)
        span = radius*(.008+.992*t)*(1+.056*sin(3*angle)+.025*cos(8*angle))
        curl = (.46+.45*sin(4*angle)+.22*cos(7*angle))*t*t
        return p + radial(angle)*span + up*curl
    pads.grid(int(i%4==1), 22, 2, blade)
pads.export('SM_LilyPads', (-95,0,0))

lily = Plant()
for ring, count in enumerate([9,7,5]):
    for j in range(count):
        a = j*tau/count + .47*ring + rand(-.07,.07)
        lily.petal(up*(1.3+ring*.36),a,(10.4-ring*2.45)*rand(.92,1.08),
                   2.8+ring*2.54+rand(-.6,.6),-1.16,2.83-ring*.43,2,.36)
lily.button(up*4.1,2.14,1.54)
for j in range(15):
    a = j*tau/15
    lily.stalk(up*4.3+radial(a)*1.3,up*rand(5.9,7.1)+radial(a)*2.5,.28,7,3)
lily.export('SM_WaterLily',(-95,0,0))

for flowering in (True,False):
    clump = Plant()
    for j in range(12):
        a = j*2.4 + rand(-.18,.18)
        height = rand(49,86)
        clump.leaf(radial(a)*rand(.5,7),a,height,rand(11,32),rand(1.19,2.51),rand(5,24))
    if flowering:
        for j in range(2):
            a = 2.5*j+.68
            base = radial(a)*3
            head = base + radial(a)*(10+6*j) + up*(87-j*24)
            clump.stalk(base,head,.84)
            bud = base.lerp(head,.84) + radial(a+1.2)*4
            clump.stalk(base.lerp(head,.70),bud,.53)
            clump.leaf(bud,a+1,10,2,1.41,1.5)
            for k in range(3):
                axis = a+k*tau/3
                clump.petal(head,axis,8.1,-3.2,3.08,3.77,3,-.39)
                clump.petal(head,axis+pi/3,3.5,9.3,1.77,2.49,5,.31)
                clump.stalk(head+up*1.8,head+radial(axis)*3.72+up*3.46,.39,7,3)
    clump.export('SM_BlueFlag' if flowering else 'SM_SedgeFan',(0 if flowering else 62,0,0))

flowers = Plant()
for j in range(4):
    a = j*2.4
    base = radial(a)*7
    head = base + radial(a)*rand(4,13) + up*rand(26,48)
    flowers.stalk(base,head,.44,4,4)
    for k in range(3):
        flowers.leaf(base.lerp(head,k*.21),a+2.1*k,15,rand(9,16),1.65,8)
    for k in range(9):
        flowers.petal(head,a+k*tau/9,rand(3.2,4.2),rand(-.24,1.73),.66,1.04,6)
    flowers.button(head+up*.44,1.21,.86)
flowers.export('SM_StoneAster',(105,0,0))

if '--preview' in sys.argv:
    camera = bpy.data.cameras.new('Botany')
    obj = bpy.data.objects.new('Botany',camera)
    bpy.context.collection.objects.link(obj)
    obj.location = (0,-380,207)
    obj.rotation_euler = (V((0,0,30))-obj.location).to_track_quat('-Z','Y').to_euler()
    camera.type = 'ORTHO'
    camera.ortho_scale = 340
    camera.clip_end = 800
    scene.camera = obj
    scene.world = bpy.data.worlds.new('Overcast')
    scene.world.color = (.45,.49,.52)
    sun = bpy.data.lights.new('Sun','SUN')
    sun.energy = 2.8
    key = bpy.data.objects.new('Sun',sun)
    bpy.context.collection.objects.link(key)
    key.rotation_euler = (.71,-.65,-.45)
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 8
    scene.render.resolution_x, scene.render.resolution_y = 1280,560
    scene.render.resolution_percentage = 100
    scene.render.filepath = str(ROOT/'Saved'/'PondBotany.png')
    bpy.ops.render.render(write_still=True)
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'PondFlora.blend'))
