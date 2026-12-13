"""Generate one reusable radial water sheet for fish breaking the surface."""
from pathlib import Path
from math import tau, pi, sin, cos
from random import Random
import bpy

out = Path(__file__).resolve().parents[1]/'ArtSource'/'PondSpray'
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
units = bpy.context.scene.unit_settings
units.system, units.scale_length = 'METRIC', .01
rand = Random(13581).uniform
vertices, faces, coords = [], [], []
# Curved sheets break into narrower tongues rather than a solid conical wall.
for i in range(11):
    start = tau*(i+rand(-.12,.12))/11
    radius, height = rand(42,68), rand(15,48)
    width, drift = rand(.27,.45), rand(-.18,.18)
    peak = rand(-.42,.42)
    for j in range(7):
        t = j/6
        for k in range(11):
            u = k/10
            x = 2*u-1
            a = start + width*x*(1-.67*t) + drift*t*t
            r = 10 + (radius-10)*(.37*t+.63*t*t) + 3.1*sin(18*u+7*i+2*t)*t
            z = -1.9 + t*height*(1-.57*abs(x-peak)+.17*cos(5*pi*x+7*i)*t)
            n = len(vertices)
            vertices.append((r*cos(a), r*sin(a), z))
            coords.append(((i+u)/11,t))
            if j and k:
                faces.append((n-12,n-11,n,n-1))
name = 'SM_StrikeCrown'
mesh = bpy.data.meshes.new(name)
mesh.from_pydata(vertices, [], faces)
mesh.update()
assert not mesh.validate()
layer = mesh.uv_layers.new(name='Rim')
for loop in mesh.loops:
    layer.data[loop.index].uv = coords[loop.vertex_index]
for p in mesh.polygons:
    p.use_smooth = True
mesh.materials.append(bpy.data.materials.new('WaterSheet'))
obj = bpy.data.objects.new(name, mesh)
bpy.context.collection.objects.link(obj)
obj.select_set(True)
bpy.context.view_layer.objects.active = obj
bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')), use_selection=True, object_types={'MESH'},
    apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS', axis_forward='Y', axis_up='Z',
    mesh_smooth_type='FACE', use_tspace=True, bake_anim=False, path_mode='STRIP')
print('POND_CROWN', len(faces)*2, 'triangles')
