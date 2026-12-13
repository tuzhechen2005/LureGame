import unreal as u
from pathlib import Path
exec((Path(u.Paths.project_dir()).resolve()/'Tools/field_nodes.py').read_text(encoding='utf-8'))

twigs=imported('fir_tree_01_twig_diff_2k.jpg','T_FirSpray')
alpha=imported('fir_tree_01_twig_alpha_2k.png','T_FirMask')
alpha.set_editor_property('srgb',False)
alpha.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_MASKS)
save(alpha)
m=create('M_FirBough')
m.set_editor_property('used_with_instanced_static_meshes',True)
m.set_editor_property('two_sided',True)
m.set_editor_property('blend_mode',u.BlendMode.BLEND_MASKED)
m.set_editor_property('opacity_mask_clip_value',.32)
needles=sample(m,twigs)
mask=sample(m,alpha,'MASKS')
for n in (mask,needles):
    n.set_editor_property('mip_value_mode',u.TextureMipValueMode.TMVM_MIP_BIAS)
    n.set_editor_property('const_mip_value',-1)
prop(mask,P.MP_OPACITY_MASK,'R')
prop(code(m,'Needles','''
float patch=.5+.5*sin(Pos.x*.0021+sin(Pos.y*.0033)*1.6);
float light=saturate(.34+.00045*Pos.z);
return Tex.rgb*lerp(float3(.18,.36,.32),float3(.33,.53,.40),patch)*(.61+.39*light);
''',Tex=(needles,'RGB'),Pos=pos(m)),P.MP_BASE_COLOR)
prop(num(m,.85),P.MP_ROUGHNESS);prop(num(m,.13),P.MP_SPECULAR)
finish(m)
m=create('M_Ridgeline')
m.set_editor_property('used_with_instanced_static_meshes',True)
rock=u.load_asset('/Game/LureArt/rock_moss_set_01_diff_2k')
coords=code(m,'Strata coordinates','return float2(Pos.x*.00037+Pos.y*.00061,(Pos.y-Pos.x)*.00022+Pos.z*.00094);',2,Pos=pos(m))
stone=sample(m,rock,'COLOR',coords)
xy=code(m,'Alpine detail','return Pos.xy*.0013+Pos.zz*float2(-.0003,.00081);',2,Pos=pos(m))
crag=sample(m,rock,'COLOR',xy)
prop(code(m,'Distant spruce and shale','''
float variation=.5+.22*sin(Pos.y*.0015+sin(Pos.x*.001)*3)+.18*sin(Pos.x*.00043+Pos.y*.0007)+.1*sin(Pos.x*.003-Pos.y*.004);
float incline=saturate((.974-N.z)*2.8);
float ledge=smoothstep(.38,.91,incline+.28*variation+.52*Crag.g);
float3 spruce=lerp(float3(.012,.039,.029),float3(.035,.070,.048),variation);
float haze=smoothstep(15200.,48000.,length(Pos.xy));
float3 hill=lerp(spruce*(.55+Stone.g*3.85),Stone.rgb*float3(.65,.66,.66),ledge)*(.62+Crag.r*3.8);
return lerp(hill,float3(.065,.101,.146),.1+.36*haze);
''',Pos=pos(m),N=node(m,'PixelNormalWS'),Stone=(stone,'RGB'),Crag=(crag,'RGB')),P.MP_BASE_COLOR)
prop(num(m,.89),P.MP_ROUGHNESS);prop(num(m,.16),P.MP_SPECULAR)
finish(m)
mats={'Needles':ed.load_asset(asset('M_FirBough')),'Trunk':u.load_asset('/Game/LureArt/M_PBR_tree_small_02_trunk'),'Ridge':m}
m=create('M_FieldWoodline')
m.set_editor_property('two_sided',True)
m.set_editor_property('blend_mode',u.BlendMode.BLEND_MASKED)
m.set_editor_property('opacity_mask_clip_value',.38)
uv=node(m,'TextureCoordinate')
prop(code(m,'Forked crowns','''
float s=floor(U.x);
float x=2.*frac(U.x)-1.;
float y=saturate(1.-U.y);
x+=sin(y*12.+s)*.024;
float side=s+step(0.,x)*4.7;
float tiers=y*(13.+4.*frac(s*.412))+abs(x)*2.7+.36*sin(y*49.+side);
float fork=frac(tiers);
float needles=.13*sin(y*143.+side+27.*x)+.08*cos(y*251.-x*46.);
float reach=.026+pow(1.-y,.68)*(.48+.21*sin(tiers*1.7+side)+.47*fork+needles);
float lacy=sin(191.*x+173.*y+s)+sin(y*217.+47.*x+s)+cos(126.*y-73.*x);
return saturate(.45+6.*(reach-abs(x)))*smoothstep(0.,.21,y)*saturate(1.1-lacy*.49);
''',1,U=uv),P.MP_OPACITY_MASK)
prop(code(m,'Distant canopy','''
float g=frac(floor(U.x)*.794);
float height=1.-U.y;
float3 green=lerp(float3(.008,.019,.018),float3(.026,.058,.049),g);
float3 haze=float3(.058,.096,.134);
float branches=.97+.17*sin(height*77.+abs(frac(U.x)-.5)*29.);
return lerp(green*(.58+.43*height)*branches,haze,smoothstep(15000.,49100.,length(Pos.xy))*.52);
''',U=uv,Pos=pos(m)),P.MP_BASE_COLOR)
# A radial normal catches light on the sun-facing side of each crown.
m.set_editor_property('tangent_space_normal',False)
prop(code(m,'Crown normals','''
float2 d=normalize(Pos.xy);
float g=frac(floor(U.x)*.794);
float a=(frac(U.x)-.5)*3.4+.43*(g-.5)+.31*sin(U.y*117.+g*11.);
float up=.23+.34*(1.-U.y)+.23*g+.12*cos(a*5.+U.y*127.);
return normalize(float3(-d*cos(a)+float2(-d.y,d.x)*sin(a),up));
''',U=uv,Pos=pos(m)),P.MP_NORMAL)
prop(num(m,1.),P.MP_ROUGHNESS);prop(num(m,0.),P.MP_SPECULAR)
finish(m)
mats['Woodline']=m
for key in ['SM_FieldFirA','SM_FieldFirB','SM_FieldFirC','SM_FieldRidgeline']:
    opt=u.FbxImportUI()
    opt.import_mesh=True;opt.import_as_skeletal=False;opt.import_materials=False;opt.import_textures=False
    data=opt.static_mesh_import_data
    data.combine_meshes=True;data.auto_generate_collision=False;data.generate_lightmap_u_vs=False
    data.convert_scene=False;data.convert_scene_unit=True;data.normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    mesh=imported(key+'.fbx',key,opt)
    for i,slot in enumerate(mesh.static_materials):
        mesh.set_material(i,mats[str(slot.material_slot_name)])
    save(mesh)
    u.log('FIELD_MESH '+key+' '+str(mesh.get_bounding_box()))

def wrap(name,source,label,expr):
    m=dup(name,source)
    base=lib.get_material_property_input_node(m,P.MP_BASE_COLOR)
    if isinstance(base,u.MaterialExpressionCustom) and base.get_editor_property('description')==label:
        base.set_editor_property('code',expr)
    else:
        chan='RGB' if isinstance(base,u.MaterialExpressionTextureSample) else ''
        prop(code(m,label,expr,Base=(base,chan),Pos=pos(m)),P.MP_BASE_COLOR)
        prop(num(m,.17),P.MP_SPECULAR)
    finish(m)
wrap('M_FieldLeaves','/Game/LureArt/M_PBR_tree_small_02_leaves','Canopy variation','''
float g=.5+.22*sin(Pos.x*.0031+Pos.y*.0012)+.17*cos(Pos.y*.0033-Pos.x*.001)+.11*sin(Pos.z*.018+Pos.x*.006);
return Base.rgb*lerp(float3(.25,.58,.43),float3(.78,.88,.36),smoothstep(.23,.87,g));
''')
wrap('M_FieldBank','/Game/Fishing/Trails/M_Watershed','Wet strand and moss','''
float g=.5+.21*sin(Pos.x*.0062+sin(Pos.y*.005))+.18*sin(Pos.y*.0091+sin(Pos.x*.018))+.11*sin(Pos.x*.025-Pos.y*.023);
float dry=smoothstep(1,28,Pos.z-12*g);
float cover=smoothstep(40,120,Pos.z)*smoothstep(-1400,-450,Pos.x);
float3 turf=lerp(float3(.19,.46,.27),float3(.65,.90,.52),g);
return Base.rgb*lerp(float3(.42,.46,.40),lerp(float3(.85,.95,.82),turf,cover),dry);
''')
