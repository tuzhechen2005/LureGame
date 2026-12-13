"""Inspect the posed sleeve, wrist trim and glove without writing any assets.

blender -b ArtSource/JourneyTackle/JourneyTackle.blend --python-exit-code 1 \
  --python Tools/check_journey_wrist.py -- --side r --frames 1,13,25,37

Angles are changes of direction (straight = 0), not anatomical limits. The
first-person projection models the neutral camera only. It excludes animation
of the camera, rod kick and bob. Measurements use mesh surfaces on all sides,
including off-screen portions of the sleeve, not the exposed silhouette alone.
"""
import argparse
import json
import math
from pathlib import Path
import re
import sys

import bpy
import numpy as np

def game_placement():
    src=Path(__file__).resolve().parents[1]/'Source/LureGame/LureWorld.cpp'
    match=re.search(r'Placement\.AddToTranslation\(FVector\(([^)]*)\)',src.read_text(encoding='utf-8'))
    if not match:
        raise ValueError('Specify the authored camera placement with --placement forward,right,up in cm.')
    return [float(x.strip().rstrip('f')) for x in match[1].split(',')]

def norm(v):
    return np.linalg.norm(v)

def unit(v):
    if norm(v)<1e-7:
        raise ValueError('Degenerate axis in wrist measurement')
    return v/norm(v)

def degrees(v,w):
    return math.degrees(math.acos(np.clip(unit(v)@unit(w),-1.,1.)))

def geometry(obj):
    mesh=obj.data
    pts=np.empty(len(mesh.vertices)*3,dtype=np.float32)
    mesh.vertices.foreach_get('co',pts)
    transform=np.asarray(obj.matrix_world,dtype=float)
    return (pts.reshape(-1,3)@transform[:3,:3].T+transform[:3,3])*100.

def edges(obj):
    pairs=np.empty(len(obj.data.edges)*2,dtype=np.int32)
    obj.data.edges.foreach_get('vertices',pairs)
    return pairs.reshape(-1,2)

def section(points,segments,field):
    # Intersect the level set field == 0 with the deformed mesh edges.
    a,b=segments.T
    change=(field[a]>0)!=(field[b]>0)
    a,b=a[change],b[change]
    t=field[a]/(field[a]-field[b])
    return points[a]+(points[b]-points[a])*t[:,None]

def sleeve_center(points,segments,wrist,axis,distance):
    plane=wrist+distance*axis
    contour=section(points,segments,(points-plane)@axis)
    if len(contour)<6:
        raise ValueError('Insufficient sleeve contour at %.1f cm'%distance)
    # Circle fit avoids weighting the sleeve towards denser topology.
    u=unit(np.cross(axis,np.eye(3)[np.argmin(abs(axis))]))
    basis=np.column_stack((u,np.cross(axis,u)))
    plane_points=(contour-plane)@basis
    A=np.column_stack((2*plane_points,np.ones(len(plane_points))))
    x,y,_=np.linalg.lstsq(A,(plane_points**2).sum(axis=1),rcond=None)[0]
    return plane+basis@np.array([x,y])

def wrist_anchor(cuff):
    pts=geometry(cuff)
    # The stitch band forms a complete narrow circle next to the hand.
    ids={i for face in cuff.data.polygons if 'Stitch' in cuff.data.materials[face.material_index].name
         for i in face.vertices}
    if not ids:
        return pts.mean(axis=0),'whole_cuff'
    return pts[list(ids)].mean(axis=0),'cuff_stitch'

def knuckle(hand,side):
    # Use the skin boundary between the middle metacarpal and proximal
    # phalanx. Weight labels identify anatomy; no bone transforms are read.
    pts=geometry(hand)
    weights=np.zeros((len(pts),2))
    groups={hand.vertex_groups[n+'_'+side].index:i for i,n in enumerate(('middle_metacarpal','middle_01'))}
    for v in hand.data.vertices:
        for g in v.groups:
            if g.group in groups:
                weights[v.index,groups[g.group]]=g.weight
    seg=edges(hand)
    relevant=(weights.sum(1)[seg]>.15).all(1)
    joint=section(pts,seg[relevant],weights[:,0]-weights[:,1])
    if len(joint)<3:
        raise ValueError('Could not locate the middle-knuckle skin boundary')
    return joint.mean(0),len(joint),np.average(pts,axis=0,weights=weights[:,0])

def measure(scene,side,placement):
    deps=bpy.context.evaluated_depsgraph_get()
    def evaluated(name):
        return bpy.data.objects[name].evaluated_get(deps)
    sleeve=evaluated('FishingSleeve_'+side)
    cuff=evaluated('JT_Cuff_'+side)
    hand=evaluated('SK_RealFishingArms')
    wrist,anchor=wrist_anchor(cuff)
    pts=geometry(sleeve)
    links=edges(sleeve)
    radius=np.linalg.norm(pts-wrist,axis=1)
    # Start from mesh vertices near the wrist, then fit a straight local
    # axis through three cross-sections and the measured cuff center.
    axis=unit(pts[(radius>5.)&(radius<15.)].mean(0)-wrist)
    distances=np.array([6.,10.,14.])
    for _ in range(4):
        centers=np.array([sleeve_center(pts,links,wrist,axis,d) for d in distances])
        axis=unit(distances@(centers-wrist))
    mcp,n,palm=knuckle(hand,side)
    forward,right,up=placement
    view=np.asarray(scene.camera.matrix_world.inverted())
    def project(p):
        x,y,z=view[:3,:3]@p+view[:3,3]*100.+np.array([right,up,-forward])
        if z>=0:
            raise ValueError('Point behind camera')
        focal=640./math.tan(math.radians(40))
        return np.array([640.-x*focal/z,360.+y*focal/z])
    forearm=wrist+axis*10.
    def vec(v):
        return np.round(v,2).tolist()
    def bend(a,b):
        return [round(degrees(wrist-a,b-wrist),2),
                round(degrees(project(wrist)-project(a),project(b)-project(wrist)),2)]
    return dict(frame=scene.frame_current,side=side,anchor=anchor,
                mcp_deg_3d_screen=bend(forearm,mcp),palm_deg_3d_screen=bend(forearm,palm),
                sleeve_axis_to_mcp_deg=round(degrees(centers[0]-centers[-1],mcp-wrist),2),
                sleeve_centers_cm=vec(centers),wrist_cm=vec(wrist),mcp_cm=vec(mcp),mcp_samples=n,
                screen_px_1280x720=[vec(project(pt)) for pt in (forearm,wrist,mcp)])

parser=argparse.ArgumentParser()
parser.add_argument('--side',choices=['l','r'],default='r')
parser.add_argument('--frames',default='1,13,25,37')
parser.add_argument('--placement',help='camera-space equipment offset in cm, forward,right,up')
args=parser.parse_args(sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else [])
placement=[float(x) for x in args.placement.split(',')] if args.placement else game_placement()
scene=bpy.context.scene
original_frame=scene.frame_current
print('WRIST_MESH placement_cm',placement)
try:
    for value in args.frames.split(','):
        scene.frame_set(int(value))
        print('WRIST_MESH',json.dumps(measure(scene,args.side,placement),ensure_ascii=False))
finally:
    scene.frame_set(original_frame)
