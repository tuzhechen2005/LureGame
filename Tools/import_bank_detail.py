"""UE Python, run after import_field_scenery.py. Use -RestoreFieldBank to undo.

Only M_FieldBank changes. Keep its original nodes disconnected for restoration.
SM_Watershed UV0 contains trail distances, so its tangent basis cannot orient
a world-projected normal map. The normal output below is in world space.
"""
import json
from pathlib import Path
import unreal as u

exec((Path(u.Paths.project_dir()).resolve()/'Tools/field_nodes.py').read_text(encoding='utf-8'))

TAG = 'LureBankDetailGraph'
properties = ('MP_BASE_COLOR', 'MP_NORMAL', 'MP_ROUGHNESS', 'MP_SPECULAR')
restore = '-restorefieldbank' in u.SystemLibrary.get_command_line().lower().split()
m = ed.load_asset(asset('M_FieldBank'))
assert isinstance(m, u.Material), 'Import field scenery first'


def original_graph():
    connections = {}
    for name in properties:
        output = getattr(P, name)
        source = lib.get_material_property_input_node(m, output)
        assert source, 'Missing original bank input ' + name
        connections[name] = [source.get_name(), lib.get_material_property_input_node_output_name(m, output)]
    return dict(inputs=connections, tangent=m.get_editor_property('tangent_space_normal'))


def reset_graph(record):
    nodes = {n.get_name(): n for n in lib.get_material_expressions(m)}
    assert all(key in nodes for key, _ in record['inputs'].values()), 'Original bank graph changed'
    for name, (key, channel) in record['inputs'].items():
        prop(nodes[key], getattr(P, name), channel)
    m.set_editor_property('tangent_space_normal', record['tangent'])
    for key in record['added']:
        if key in nodes:
            lib.delete_material_expression(m, nodes[key])


def detail(tex):
    world = pos(m)
    # Different tile scales and bearings suppress the repeating leaf islands.
    # One soft sample at a much larger scale controls the blend and damp line.
    main_uv = code(m, 'Litter metres', 'return W.xy / 318.;', 2, W=world)
    small_uv = code(m, 'Cross grain', '''
return float2(.8*W.x+.6*W.y, -.6*W.x+.8*W.y)/171. + float2(.19,.63);
''', 2, W=world)
    large_uv = code(m, 'Ground cover extent', '''
return float2(.6*W.x-.8*W.y, .8*W.x+.6*W.y)/1350. + float2(.59,.08);
''', 2, W=world)
    first = sample(m, tex['diff'], coords=main_uv)
    second = sample(m, tex['diff'], coords=small_uv)
    broad = sample(m, tex['diff'], coords=large_uv)
    for image, bias in ((first, -1), (second, -1), (broad, 4)):
        image.set_editor_property('mip_value_mode', u.TextureMipValueMode.TMVM_MIP_BIAS)
        image.set_editor_property('const_mip_value', bias)

    # R picks the local leaf layer. G is the trodden part of the baked
    # trail, including its feathered shoulder. B is water saturation.
    masks = code(m, 'Cover trail and water', '''
float cover = saturate(.44 + 5.8*(Patch.g-.075) - 2.3*(Patch.r-.105));
float blend = smoothstep(.23,.76,cover + clamp((B.g-A.g)*1.6,-.17,.17));
float grain = lerp(A.g,B.g,blend);
float edge = clamp((grain-.09)*.49,-.04,.055) + (cover-.5)*.075;
float trail = (1.-smoothstep(.21,.39,TrailUV.x+edge)) *
              saturate(1.-TrailUV.y)*smoothstep(.002,.035,1.-TrailUV.y);
float level = W.z - 11.*cover - clamp(23.*(grain-.08),-2.,3.);
float wet = 1.-smoothstep(-3.,20.,level);
return float3(blend,trail,wet);
''', W=world, TrailUV=node(m, 'TextureCoordinate'), Patch=(broad, 'RGB'),
                 A=(first, 'RGB'), B=(second, 'RGB'))
    prop(code(m, 'Worn earth and leaf litter', '''
float3 soil = lerp(A,B,Fields.x);
float lum = dot(soil,float3(.30,.58,.12));
float leaf = smoothstep(-.025,.055,soil.g-.76*soil.r-.32*soil.b);
float turf = smoothstep(10.,48.,W.z)*(1.-Fields.y);
float3 clay = lerp(soil,lum*float3(1.21,.96,.70),.37);
float3 green = lerp(clay*float3(.75,.94,.71),soil*float3(.61,.89,.59),leaf);
float3 bed = lerp(clay,green,turf);
float3 tread = lum*float3(1.42,1.15,.82) + float3(.013,.008,.004);
bed = lerp(bed,tread,Fields.y*.92);
float3 silt = lerp(bed,lum*float3(1.08,1.,.81),.49);
return lerp(bed,silt*float3(.46,.53,.55),Fields.z);
''', W=world, Fields=masks, A=(first, 'RGB'), B=(second, 'RGB')), P.MP_BASE_COLOR)

    # Rotate the second map's XY slopes back into the first projection.
    # Project the perturbation onto the real terrain normal; the mesh is
    # smooth even where the path-distance UVs are constant or reversed.
    n1 = sample(m, tex['nor_gl'], 'NORMAL', main_uv)
    n2 = sample(m, tex['nor_gl'], 'NORMAL', small_uv)
    m.set_editor_property('tangent_space_normal', False)
    prop(code(m, 'World soil relief', '''
float3 up = normalize(Geo);
float2 rotated = float2(.8*B.x-.6*B.y,.6*B.x+.8*B.y);
float2 slopes = A.xy*(1.-.84*Fields.x) + rotated*(.16+.84*Fields.x);
float3 offset = float3(slopes,0.);
float relief = (1.12-.38*Fields.y-.32*Fields.z);
return normalize(up + (offset-up*dot(offset,up))*relief);
''', Geo=node(m, 'VertexNormalWS'), Fields=masks, A=(n1, 'RGB'), B=(n2, 'RGB')), P.MP_NORMAL)
    rough = sample(m, tex['rough'], 'LINEAR_COLOR', main_uv)
    prop(code(m, 'Moist soil roughness', '''
float dry = clamp(.43 + Grain*.53 - .05*Fields.y,.63,.96);
return lerp(dry,.30+.21*Grain,Fields.z);
''', 1, Fields=masks, Grain=(rough, 'R')), P.MP_ROUGHNESS)
    prop(code(m, 'Damp sheen', 'return .17+.13*Fields.z;', 1, Fields=masks), P.MP_SPECULAR)


previous = ed.get_metadata_tag(m, TAG)
if previous:
    reset_graph(json.loads(previous))
if restore:
    if previous:
        ed.remove_metadata_tag(m, TAG)
        finish(m)
    u.log('BANK_DETAIL_RESTORED')
else:
    textures = {k: ed.load_asset('/Game/LureArt/brown_mud_leaves_01_'+k+'_2k')
                for k in ('diff', 'nor_gl', 'rough')}
    assert all(textures.values()), 'Missing scanned bank textures'
    record = original_graph()
    before = {n.get_name() for n in lib.get_material_expressions(m)}
    detail(textures)
    record['added'] = [n.get_name() for n in lib.get_material_expressions(m)
                       if n.get_name() not in before]
    ed.set_metadata_tag(m, TAG, json.dumps(record))
    finish(m)
    u.log('BANK_DETAIL_COMPLETE nodes=%d samples=6' % len(record['added']))
