"""Layer a wet flank, uneven scale colour and smoother eye over Journey Fish.
Run in UE Python after the base and named materials. No new texture reads.
Restoring the original atlas materials is supported via -RestoreJourneySkin.
"""
import json
from pathlib import Path
import unreal as u

exec((Path(u.Paths.project_dir()).resolve()/'Tools/field_nodes.py').read_text(encoding='utf-8'))

TAG = 'RiverFishSkin'
restore = '-restorejourneyskin' in u.SystemLibrary.get_command_line().lower().split()
outputs = ('MP_BASE_COLOR', 'MP_ROUGHNESS', 'MP_NORMAL')

# UV0 in the FBX is V-flipped. The lower two rows are constant patches for
# eye and jaw vertices, then a fin strip. Only the flank receives scales.
SKIN = """
float v = 1.0-Atlas.y;
float z = (v-.372)/.35;
float side = 1.-smoothstep(.724,.74,v);
float fin = smoothstep(.74,.75,v)*(1.-smoothstep(.910,.925,v));
float belly = 1.-smoothstep(-.87,-.22,z);
float cheek = smoothstep(.62,.84,Atlas.x);
float paleness = dot(Pigment,float3(.26,.62,.12));
float2 tiles = float2(Atlas.x*Count+.15*sin(z*2.),(z-.08*sin(4.*Atlas.x))*Count*.265);
float fade = 1.-smoothstep(.32,.94,max(fwidth(tiles.x),fwidth(tiles.y)));
tiles.x += floor(tiles.y)*.5;
float3 h = frac(floor(tiles).xyx * float3(.1031,.1030,.0973));
h += dot(h,h.yzx+33.33);
float dye = frac((h.x+h.y)*h.z)-.5;
float2 xy = frac(tiles)-.5;
float edge = saturate(1.-dot(xy,xy)*2.8);
float scales = fade*(1.-cheek*.72)*smoothstep(-1.,-.52,z)*(1.-smoothstep(.78,.99,z));
float tilt = clamp(Relief.y*3.8-Relief.x*1.2,-1.,1.);
float pearl = scales * (edge*dye + tilt*.30);
float3 tint = lerp(float3(.82,.94,1.02),float3(1.05,1.,.79),saturate(.45+z+.66*pearl));
float3 colour = lerp(Pigment*tint,paleness*float3(.97,1.01,1.07),belly*.39);
colour *= 1.-.41*smoothstep(.14,.85,z);
colour *= 1.+pearl*.72;
colour += float3(.057,.074,.069)*pow(saturate(pearl*1.85),3.);
float3 surface = lerp(Pigment*(1.-.18*fin),colour,side);
float rough = lerp(.163,.36,fin);
rough = lerp(rough,clamp(.232+abs(tilt)*.086+pearl*.15+.042*belly,.15,.38),side);
return float4(saturate(surface),rough);
"""


def layer(mat, count):
    saved = ed.get_metadata_tag(mat, TAG)
    nodes = {n.get_name():n for n in lib.get_material_expressions(mat)}
    if saved:
        record = json.loads(saved)
        # Source reimports rebuild all connections and discard these nodes.
        if any(isinstance(nodes.get(k),u.MaterialExpressionCustom)
               and nodes[k].get_editor_property('description') == 'River scales' for k in record['added']):
            for name,(key,channel) in record['inputs'].items():
                prop(nodes[key],getattr(P,name),channel)
            for key in record['added']:
                if key in nodes:
                    lib.delete_material_expression(mat,nodes[key])
        ed.remove_metadata_tag(mat,TAG)
    if restore:
        if saved:
            finish(mat)
        return

    before = {n.get_name() for n in lib.get_material_expressions(mat)}
    sources = {}
    record = dict(inputs={})
    for key in outputs:
        output = getattr(P,key)
        n = lib.get_material_property_input_node(mat,output)
        channel = lib.get_material_property_input_node_output_name(mat,output)
        assert n, key
        sources[key] = (n,channel)
        record['inputs'][key] = [n.get_name(),channel]
    packed = code(mat,'River scales',SKIN,4,Atlas=node(mat,'TextureCoordinate'),
                  Pigment=sources['MP_BASE_COLOR'],Relief=sources['MP_NORMAL'],Count=num(mat,count))
    for rgb, key in [(True, P.MP_BASE_COLOR),(False,P.MP_ROUGHNESS)]:
        pick = node(mat,'ComponentMask',r=rgb,g=rgb,b=rgb,a=not rgb)
        link(packed,pick,'')
        prop(pick,key)
    prop(code(mat,'Wet scale normals','return normalize(float3(N.xy*1.32,N.z));',
              N=sources['MP_NORMAL']),P.MP_NORMAL)
    record['added'] = [n.get_name() for n in lib.get_material_expressions(mat) if n.get_name() not in before]
    ed.set_metadata_tag(mat,TAG,json.dumps(record))
    finish(mat)


for species, count in [('Bass',76), ('KingTail',76), ('Trout',99), ('Pike',107), ('GhostPike',107)]:
    mat = ed.load_asset('/Game/Fishing/JourneyFish/M_'+species)
    assert isinstance(mat,u.Material),species
    layer(mat,count)
u.log('FISH_FINISH '+('restored' if restore else 'ready'))
