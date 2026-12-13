import bpy
from mathutils import Vector
from pathlib import Path
s=bpy.context.scene
out=Path(__file__).resolve().parent
s.render.resolution_x=2560;s.render.resolution_y=1440;s.render.resolution_percentage=100
s.camera.data.lens=21.45
original_location=s.camera.location.copy()
s.camera.location+=s.camera.matrix_world.to_3x3()@Vector((-.14,.057,.14))
s.render.engine='CYCLES';s.cycles.samples=3;s.cycles.use_denoising=True
s.render.use_border=True;s.render.use_crop_to_border=True;s.render.border_min_x=.38;s.render.border_max_x=.91;s.render.border_min_y=0;s.render.border_max_y=.55
for frame in (1,37):
 s.frame_set(frame);s.render.filepath=str(out/('Detail-%02d.png'%frame));bpy.ops.render.render(write_still=True)
s.camera.location=original_location
bpy.context.view_layer.update()
