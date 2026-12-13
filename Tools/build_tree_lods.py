"""Run inside UE using -run=pythonscript -script=Tools/build_tree_lods.py.

First run Blender in background with Tools/build_tree_cards.py. Keep the
original scan in LOD 0 for nearby woodland paths and duplicate it for runtime.
"""
from pathlib import Path
import unreal as u

ORIGINAL = '/Game/LureArt/SM_Birch'
OUTPUT = '/Game/Fishing/Trails/SM_BirchLOD'
SCREENS = [1., .53, .28, .145]
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
editor = u.get_editor_subsystem(u.StaticMeshEditorSubsystem) or u.get_default_object(u.StaticMeshEditorSubsystem)
original = assets.load_asset(ORIGINAL)
assert isinstance(original, u.StaticMesh)
mesh = assets.load_asset(OUTPUT) if assets.does_asset_exist(OUTPUT) else assets.duplicate_asset(ORIGINAL, OUTPUT)
assert isinstance(mesh, u.StaticMesh) and mesh != original

source = Path(u.Paths.project_dir()).resolve() / 'ArtSource' / 'TreeLODs'
if mesh.get_num_lods() > 1:
    assert editor.remove_lods(mesh)
for i in range(1, len(SCREENS)):
    fbx = source / f'SM_Birch_LOD{i}.fbx'
    assert fbx.is_file()
    assert editor.import_lod(mesh, i, str(fbx)) == i
assert editor.set_lod_screen_sizes(mesh, SCREENS)
screens = editor.get_lod_screen_sizes(mesh)
u.log('TREE_LOD bounds=' + str(mesh.get_bounding_box()))
assert mesh.get_num_lods() == len(SCREENS)
areas = {}
for level, threshold in enumerate(SCREENS):
    n = mesh.get_num_triangles(level)
    sections = mesh.get_num_sections(level)
    u.log(f'TREE_LOD level={level} triangles={n} sections={sections} screen={screens[level]:.4f}')
    assert sections == original.get_num_sections(0)
    assert abs(threshold - screens[level]) < .001
    assert 0 < n <= original.get_num_triangles(0)
    if level == 0:
        assert n == original.get_num_triangles(0)
    for part in range(sections):
        vertices, indices, *_ = u.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, level, part)
        points = [(v.x, v.y, v.z) for v in vertices]
        assert points and indices
        area = 0.
        for i in range(0, len(indices), 3):
            a, b, c = (points[indices[i + j]] for j in range(3))
            x, y, z = (b[j] - a[j] for j in range(3))
            X, Y, Z = (c[j] - a[j] for j in range(3))
            area += ((y*Z - z*Y)**2 + (z*X - x*Z)**2 + (x*Y - y*X)**2)**.5 * .5
        bounds = [(round(min(axis)), round(max(axis))) for axis in zip(*points)]
        u.log(f'TREE_LOD part={part} triangles={len(indices)//3} area_m2={area*.0001:.2f} bounds_cm={bounds}')
        if level == 0:
            areas[part] = area
        else:
            assert .90 < area / areas[part] < 1.10
assert assets.save_loaded_asset(mesh, False)
u.log('TREE_LOD_COMPLETE')
