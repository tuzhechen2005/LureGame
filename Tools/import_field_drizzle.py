import unreal as u
from pathlib import Path
exec((Path(u.Paths.project_dir()).resolve()/'Tools/field_nodes.py').read_text(encoding='utf-8'))

# Instanced mesh quads; one changing scalar instead of per-drop CPU uploads.
m=create('M_FieldDrizzle')
m.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
m.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
m.set_editor_property('used_with_instanced_static_meshes',True)
m.set_editor_property('two_sided',True)
seed=node(m,'PerInstanceRandom')
clock=param(m,'RainTime',0.)
motion=code(m,'Wind drift in centimetres','''
float fall=frac(R+T*(1.07+.31*frac(R*83.9)))-.5;
return float3(61.,-107.,-608.)*fall;
''',T=clock,R=seed)
prop(motion,P.MP_WORLD_POSITION_OFFSET)
prop(code(m,'Soft streaks away from the lens','''
float edge=1.-smoothstep(.08,.5,abs(UV.x-.5));
float thin=1.-smoothstep(.02,.5,abs(UV.y-.5));
float dist=distance(P.xyz,Eye.xyz);
return .49*edge*thin*Strength*smoothstep(110.,260.,dist)*(1.-smoothstep(690.,1050.,dist));
''',1,UV=node(m,'TextureCoordinate'),Eye=node(m,'CameraPositionWS'),P=pos(m),
    Strength=param(m,'RainStrength',1.)),P.MP_OPACITY)
prop(code(m,'Reflected sky in rain','return float3(.34,.43,.52)/max(Exposure,.000001);',
        Exposure=node(m,'EyeAdaptation')),P.MP_EMISSIVE_COLOR)
finish(m)
