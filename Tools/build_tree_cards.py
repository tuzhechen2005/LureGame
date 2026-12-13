"""Blender background pass for build_tree_lods.py. Original FBX stays intact."""
import math
from pathlib import Path
import random

import bmesh
import bpy
from mathutils import Vector

root = Path(__file__).resolve().parents[1] / 'ArtSource'
output = root / 'TreeLODs'
output.mkdir(exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(root / 'Realistic' / 'SM_Birch.fbx'))
tree = next(o for o in bpy.context.scene.objects if o.type == 'MESH')
assert 'leaves' in tree.data.materials[1].name

# Select nested sets of complete leaf islands. Keeping whole UV islands
# avoids shredded leaves. Area compensation maintains canopy coverage while
# bark, branch silhouettes, UVs and material slots stay identical at all LODs.
original = bmesh.new()
original.from_mesh(tree.data)
stream = random.Random(717113)
islands = []
for seed in original.verts:
    if seed.tag or not seed.link_faces or seed.link_faces[0].material_index != 1:
        continue
    vertices = [seed]
    seed.tag = True
    for v in vertices:
        for edge in v.link_edges:
            other = edge.other_vert(v)
            if not other.tag:
                other.tag = True
                vertices.append(other)
    centre = sum((v.co for v in vertices), Vector()) / len(vertices)
    islands.append((stream.random(), [v.index for v in vertices], centre))
print('BIRCH_CARDS islands', len(islands), flush=True)
assert len(islands) > 10000
for level, keep in enumerate((.48, .214, .085), 1):
    bm = original.copy()
    bm.verts.ensure_lookup_table()
    remove = []
    for rank, indices, centre in islands:
        if rank >= keep:
            remove.extend(bm.verts[i] for i in indices)
            continue
        for i in indices:
            v = bm.verts[i]
            v.co = centre + (v.co - centre) / math.sqrt(keep)
    bmesh.ops.delete(bm, geom=remove, context='VERTS')
    bm.to_mesh(tree.data)
    bm.free()
    tree.data.update()
    bpy.ops.export_scene.fbx(filepath=str(output / f'SM_Birch_LOD{level}.fbx'),
                             object_types={'MESH'}, axis_forward='Y', axis_up='Z',
                             add_leaf_bones=False, mesh_smooth_type='FACE')
    print('BIRCH_CARDS', level, len(tree.data.polygons), tuple(tree.dimensions), flush=True)
original.free()
