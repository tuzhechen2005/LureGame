import unreal as u
from pathlib import Path
exec((Path(u.Paths.project_dir()).resolve()/'Tools/field_nodes.py').read_text(encoding='utf-8'))

# The panorama supplies cloud detail only. The atmosphere LUT provides
# the directional colour, exposure, and sun position for every time of day.
hdr=imported('kloofendal_48d_partly_cloudy_puresky_4k.exr','T_FieldClouds')
u.log('FIELD_SKY '+str(hdr.get_class().get_name()))
hdr.set_editor_property('srgb',False)
hdr.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_HDR_COMPRESSED)
save(hdr)
m=create('M_FieldSky')
m.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
m.set_editor_property('two_sided',True)
m.set_editor_property('is_sky',True)
view=node(m,'CameraVectorWS')
uv=code(m,'Panorama coordinates','''
float3 d=-normalize(V);
return float2(atan2(d.y,d.x)*.15915494+.687+T*.00032,.5-asin(clamp(d.z,-.99999,.99999))*.31830989);
''',2,V=view,T=node(m,'Time'))
clouds=sample(m,hdr,'LINEAR_COLOR',uv)
sky=code(m,'Clouds relit by the atmosphere','''
float3 light=max(Air.rgb,0.);
float luma=dot(light,float3(.23,.62,.15));
float altitude=saturate(-V.z);
float field=min(Plate.r,1.25);
float veil=smoothstep(.28,.62,field+.09*altitude);
float3 sunlit=lerp(light*float3(.64,.82,1.03),
                     lerp(light,luma.xxx,.76)*(.68+field*1.7)*float3(1.09,1.045,.98),veil);
float3 grey=lerp(light,luma.xxx,.73)*(.42+.65*field);
float3 lit=lerp(light,lerp(grey,sunlit,Fair),smoothstep(-.025,.07,altitude)*(.95-.45*Night));
return lit+Disk.rgb*Fair*(1.-veil*.94);
''',V=view,Disk=node(m,'SkyAtmosphereLightDiskLuminance'),Air=node(m,'SkyAtmosphereViewLuminance'),Plate=(clouds,'RGB'),
        Fair=param(m,'ClearSky',1.),Night=param(m,'NightMix',0.))
prop(sky,P.MP_EMISSIVE_COLOR)
finish(m)

# Use the single-layer water pass for real depth and shore transitions.
m=create('M_FieldWater')
m.set_editor_property('blend_mode',u.BlendMode.BLEND_OPAQUE)
model=next(key for key in dir(u.MaterialShadingModel) if 'SINGLE' in key and 'WATER' in key)
m.set_editor_property('shading_model',getattr(u.MaterialShadingModel,model))
m.set_editor_property('tangent_space_normal',False)
out=node(m,'SingleLayerWaterMaterialOutput',150,200)
link(vec(m,(.00023,.00048,.00036)),out,'ScatteringCoefficients')
link(vec(m,(.0031,.0014,.0012)),out,'AbsorptionCoefficients')
link(num(m,.20),out,'PhaseG')
prop(vec(m,(0,0,0)),P.MP_BASE_COLOR)
prop(num(m,.49),P.MP_SPECULAR);prop(num(m,.20),P.MP_OPACITY)
prop(param(m,'WaterRoughness',.135),P.MP_ROUGHNESS)
surface=code(m,'Wind lanes and intermittent drops','''
float2 p=Pos.xy;
float range=distance(Eye.xyz,Pos.xyz);
float gust=.5+.24*sin(p.y*.0053+p.x*.0018-T*.55+sin(p.x*.0031))
              +.17*sin(p.x*.0061-p.y*.0016-T*.27)+.09*sin(p.y*.012+p.x*.0091-T*.83);
float2 slope=0.;
float k=.022;
float amp=.021;
float2 dir=float2(.85,.527);
float footprint=max(length(ddx(p)),length(ddy(p)));
[unroll] for(int i=0;i<9;i++){
    float phase=dot(p,dir)*k-T*sqrt(981.*k)+i*4.19+gust*2.3+sin(dot(p,dir.yx)*k*.31+T*.69)*.95;
    float fade=1.-smoothstep(.45,2.95,footprint*k);
    slope+=dir*(sin(phase)*amp*fade);
    dir=mul(float2x2(.614,-.789,.789,.614),dir);
    k*=1.535;
    amp*=.888;
}
slope*=Wind*(.46+gust*1.46);
[branch] if(Rain>.001 && range<3800.){
    float2 q=p/42.;
    [unroll] for(int j=0;j<2;j++){
        float2 cell=floor(q);
        float3 rnd=frac(float3(cell.xyx)*float3(.1031,.103,.0973));
        rnd+=dot(rnd,rnd.yzx+33.33);
        rnd=frac((rnd.xxy+rnd.yxx)*rnd.zyx);
        float age=frac(T*1.27+rnd.x);
        float2 delta=frac(q)-(.39+.22*rnd.yz);
        float r=length(delta);
        float d=r-age*.33;
        float a=sin(d*116.)*(1.-smoothstep(.0,.083,abs(d)))*(1.-age);
        slope+=delta/max(.015,r)*a*.116*Rain*(1.-smoothstep(1200.,3800.,range));
        q=q.yx*1.54+5.71;
    }
}
return normalize(float3(-slope,1.));
''',Pos=pos(m),Eye=node(m,'CameraPositionWS'),T=node(m,'Time'),
        Wind=param(m,'WaveStrength',.8),Rain=param(m,'RainLevel',0.))
prop(surface,P.MP_NORMAL)
finish(m)
