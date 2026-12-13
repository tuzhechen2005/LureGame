"""UE 5.8 editor Python. Add -RestoreFieldGear to restore the original slots.
No FBX import, image edits, model rebuild or changes to the workshop finish parents.
"""
from hashlib import sha256
import math
import unreal as u

ROOT = '/Game/Fishing/FieldGear'
RIG = '/Game/FirstPerson/Journey'
TAG = 'LureFieldGearRecipe'
ed, ml = u.EditorAssetLibrary, u.MaterialEditingLibrary
restore = '-restorefieldgear' in u.SystemLibrary.get_command_line().lower().split()
mesh = u.load_asset(RIG + '/SK_JourneyRig')
assert isinstance(mesh, u.SkeletalMesh)
rig = u.new_object(u.SkeletalMeshComponent)
rig.set_skeletal_mesh_asset(mesh)


def joint(name):
    """Accumulate the actual bind transforms. PreSkinnedPosition is in the same cm frame."""
    p = u.Vector(0, 0, 0)
    for _ in range(rig.get_num_bones()):
        index = rig.get_bone_index(name)
        assert index >= 0, str(name)
        transform = rig.get_ref_pose_transform(index)
        p = transform.transform_location(p)
        if index == 0:
            return (p.x, p.y, p.z)
        name = rig.get_parent_bone(name)
    raise RuntimeError('Unexpected bone hierarchy')


def vector(values):
    return 'float3(' + ','.join('%.7f' % v for v in values) + ')'


def sleeve_frame():
    wrist, axis = [], []
    for side in ('l', 'r'):
        a, b = joint('hand_' + side), joint('lowerarm_' + side)
        length = math.dist(a, b)
        assert 10 < length < 55, (side, length)
        wrist.append(vector(a))
        axis.append(vector([(j-i)/length for i, j in zip(a, b)]))
        u.log('FIELD_GEAR_BIND %s forearm_cm=%.2f' % (side, length))
    return f"""
float3 wl={wrist[0]}, wr={wrist[1]};
float rightArm=step(0.0,dot(P-(wl+wr)*0.5,wr-wl));
float3 d=P-lerp(wl,wr,rightArm);
float3 axis=lerp({axis[0]},{axis[1]},rightArm);
float3 sideAxis=normalize(cross(axis,abs(axis.z)<0.94?float3(0,0,1):float3(0,1,0)));
float a=dot(d,axis), b=dot(d,sideAxis), c=dot(d,cross(axis,sideAxis));
"""


# Every finish supplies four channels: dye depth, secondary yarn, and two
# shallow tangent slopes. Filter subpixel patterns before they shimmer in motion.
shell = """
float cut=a-7.55+0.44*b-0.18*c;
float panel=smoothstep(-0.06,0.06,cut);
float2 cloth=float2(a+0.12*c,b+0.41*c-0.17*a);
float2 phase=cloth*1.55;
float2 footprint=fwidth(phase);
float2 dist=abs(frac(phase+0.5)-0.5);
float2 grid=(1.0-smoothstep(0.025,0.075+footprint,dist))*(1.0-smoothstep(0.18,0.60,footprint));
float lattice=max(grid.x,grid.y);
float2 fiber=sin(cloth*40.84)*(1.0-smoothstep(0.04,0.13,footprint));
float fold=a*2.35+0.88*b-0.41*c+0.63*sin(b+0.7*a);
float strain=sin(fold)+0.48*sin(1.58*fold+1.7*c);
float crease=saturate(0.38-strain*0.48);
float welt=1.0-smoothstep(0.035,0.11+fwidth(cut),abs(cut));
float seam=abs(abs(cut)-0.21);
float dash=smoothstep(0.18,0.31,frac((b+0.47*c)*2.1));
float thread=(1.0-smoothstep(0.023,0.064+fwidth(cut),seam))*(0.18+0.69*dash);
float value=0.25+0.51*panel+0.065*strain-0.13*crease-0.20*welt
            +0.12*lattice+0.105*fiber.x*fiber.y;
float2 bump=float2(0.10*cos(fold),0.044*strain)+fiber*0.067+grid*0.055;
return float4(saturate(value),thread,bump);
"""

glove = """
float2 q=float2(P.x+0.52*P.z,P.y-0.64*P.z+0.31*P.x);
float2 rib=sin(q*32.0)*(1.0-smoothstep(0.045,0.11,fwidth(q)));
float2 web=sin(q*10.5);
float grain=dot(rib,float2(0.11,-0.12))+0.075*web.x*web.y;
float pad=smoothstep(1.1,2.8,sin(P.x*1.18)+cos(P.z*0.81)+sin(P.y*0.83));
return float4(0.52+grain+pad*0.20,0.0,rib*0.088+web*0.032);
"""

nap = """
float3 cell=P*6.4;
float3 p=frac(floor(cell)*float3(.1031,.1030,.0973));
p+=dot(p,p.yzx+33.33);
float2 dust=frac((p.xx+p.yz)*p.zy)-0.5;
float3 w=fwidth(cell);
dust*=1.0-smoothstep(0.36,1.25,max(w.x,max(w.y,w.z)));
return float4(0.51+0.60*dust.x,0.0,dust*0.16);
"""

# Machined parts have separate cylindrical UV islands in build_journey_tackle.py.
brushed = """
float lt=P.y*49.0;
float fade=1.0-smoothstep(0.10,0.56,fwidth(lt));
float brush=sin(lt*6.283+sin(lt*1.8))*fade;
float tone=0.48+0.13*brush+0.085*sin(P.y*15.7);
return float4(tone,0.0,0.0,brush*0.026);
"""
rubber = """
float2 uv=float2(P.x*44.0,P.y*20.0);
float2 bias=float2(uv.x+uv.y,uv.x-uv.y);
float2 ridges=cos(bias*6.283)*(1.0-smoothstep(.14,.56,fwidth(bias)));
return float4(0.48+0.16*(ridges.x+ridges.y),0.0,ridges*0.09);
"""
braid = """
float turn=P.y*21.0+P.x;
float winding=sin(turn*6.283)*(1.0-smoothstep(0.24,0.60,fwidth(turn)));
return float4(0.53+0.34*winding,0.0,0.0,0.085*winding);
"""
cork = """
float2 cell=P*float2(14.0,47.0);
float2 p=floor(cell);
float3 h=frac(p.xyx*float3(.1031,.1030,.0973));
h+=dot(h,h.yzx+33.33);
float2 rnd=frac((h.xx+h.yz)*h.zy);
float2 q=(frac(cell)-0.5)*float2(1.1,1.6);
float pit=(1.0-smoothstep(0.08,0.35,length(q)))*smoothstep(0.51,0.94,rnd.x);
float band=abs(frac(P.y*7.0+0.5)-0.5);
float joint=1.0-smoothstep(0.009,0.036+fwidth(P.y)*5.0,band);
float fade=1.0-smoothstep(0.28,1.1,fwidth(cell.y));
float tone=0.71+0.04*sin(floor(P.y*7.0)*5.0)-0.16*joint+fade*((rnd.y-0.5)*0.25-0.64*pit);
return float4(saturate(tone),0.0,q*pit*fade*0.28);
"""

# slot, dark/light linear colours, roughness endpoints, metallic, specular, shader
recipes = [
 ('OliveJacket',(.011,.018,.020),(.125,.154,.103),.89,.70,0,.31,shell),
 ('JT_Fabric',(.025,.031,.030),(.126,.149,.136),.86,.72,0,.33,glove),
 ('JT_Suede',(.008,.011,.012),(.061,.057,.048),.90,.78,0,.27,nap),
 ('JT_Stitch',(.25,.078,.020),(.80,.35,.070),.76,.62,0,.36,nap),
 ('JT_Grip',(.009,.011,.010),(.043,.051,.046),.80,.61,0,.40,rubber),
 ('JT_Obsidian',(.025,.035,.042),(.089,.109,.121),.43,.26,.58,.49,brushed),
 ('JT_Titanium',(.27,.31,.34),(.65,.69,.72),.39,.21,.91,.50,brushed),
 ('JT_Brass',(.40,.18,.047),(.87,.52,.21),.42,.23,.87,.50,brushed),
 ('JT_Braid',(.057,.114,.084),(.240,.414,.280),.67,.50,0,.41,braid),
 ('JT_Cork',(.041,.014,.006),(.55,.335,.152),.93,.76,0,.28,cork)
]

def node(mat, kind, x, y, **fields):
    obj = ml.create_material_expression(mat, kind, x, y)
    assert obj, str(kind)
    for key, value in fields.items():
        obj.set_editor_property(key, value)
    return obj


def custom(mat, source, port, code, output, x, y):
    pin = u.CustomInput()
    pin.set_editor_property('input_name', port)
    result = node(mat, u.MaterialExpressionCustom, x, y, inputs=[pin], code=code, output_type=output)
    assert ml.connect_material_expressions(source, '', result, port), port
    return result


def connect(source, prop):
    assert ml.connect_material_property(source, '', prop), str(prop)


def finish(slot, low, high, dry, worn, metal, spec, code):
    name = 'M_Field_' + slot
    path = ROOT + '/' + name
    skinned = slot in ('OliveJacket', 'JT_Fabric', 'JT_Suede', 'JT_Stitch')
    if slot == 'OliveJacket':
        code = sleeve_frame() + code
    dye = ('return lerp(lerp(%s,%s,Surface.x),float3(0.38,0.218,0.072),Surface.y);'
           % (vector(low), vector(high)))
    rough = 'return lerp(%.4f,%.4f,Surface.x)-0.056*Surface.y;' % (dry, worn)
    normal = 'return normalize(float3(Surface.zw,1.0));'
    signature = sha256(repr((skinned, code, dye, rough, normal, metal, spec)).encode()).hexdigest()
    if ed.does_asset_exist(path):
        mat = u.load_asset(path)
        assert isinstance(mat, u.Material), path
        previous = ed.get_metadata_tag(mat, TAG)
        assert previous, 'Refusing to replace an unmanaged asset at ' + path
        if previous == signature:
            return mat
        ml.delete_all_material_expressions(mat)
    else:
        mat = u.AssetToolsHelpers.get_asset_tools().create_asset(name, ROOT, u.Material, u.MaterialFactoryNew())
    assert mat, path
    mat.set_editor_property('used_with_skeletal_mesh', True)
    if skinned:
        bind = node(mat, u.MaterialExpressionPreSkinnedPosition, -1430, -150)
        source = node(mat, u.MaterialExpressionVertexInterpolator, -1190, -150)
        assert ml.connect_material_expressions(bind, '', source, 'VS')
    else:
        source = node(mat, u.MaterialExpressionTextureCoordinate, -1190, -150)
    typ, prop = u.CustomMaterialOutputType, u.MaterialProperty
    packed = custom(mat, source, 'P', code, typ.CMOT_FLOAT4, -900, -150)
    connect(custom(mat, packed, 'Surface', dye, typ.CMOT_FLOAT3, -460, -350), prop.MP_BASE_COLOR)
    connect(node(mat, u.MaterialExpressionConstant, -250, -130, r=metal), prop.MP_METALLIC)
    connect(node(mat, u.MaterialExpressionConstant, -250, 0, r=spec), prop.MP_SPECULAR)
    connect(custom(mat, packed, 'Surface', rough, typ.CMOT_FLOAT1, -460, 150), prop.MP_ROUGHNESS)
    connect(custom(mat, packed, 'Surface', normal, typ.CMOT_FLOAT3, -460, 350), prop.MP_NORMAL)
    ml.recompile_material(mat)
    ed.set_metadata_tag(mat, TAG, signature)
    assert ed.save_loaded_asset(mat, False), path
    return mat


def original(slot):
    if slot == 'JT_Cork':
        return '/Game/LureArt/M_PBR_Cork'
    return RIG + '/M_' + ('JT_Jacket' if slot == 'OliveJacket' else slot)


slots = mesh.get_editor_property('materials')
names = [str(s.material_slot_name) for s in slots]
assert set(names) == {r[0] for r in recipes}, str(names)
# Never overwrite a hand-edited slot. All ten bindings must be known first.
for name, slot in zip(names, slots):
    path = slot.material_interface.get_path_name().split('.')[0]
    assert path in (original(name), ROOT + '/M_Field_' + name), (name, path)

if restore:
    target = {name: u.load_asset(original(name)) for name in names}
else:
    if not ed.does_directory_exist(ROOT):
        assert ed.make_directory(ROOT)
    target = {r[0]: finish(*r) for r in recipes}
assert all(target.values())

changed = 0
for index, name in enumerate(names):
    slot = slots[index]
    if slot.material_interface != target[name]:
        slot.material_interface = target[name]
        slots[index] = slot
        changed += 1
if changed:
    mesh.set_editor_property('materials', slots)
    assert ed.save_loaded_asset(mesh, False)

check = u.new_object(u.SkeletalMeshComponent)
check.set_skeletal_mesh_asset(mesh)
for index, name in enumerate(names):
    assert str(check.get_material_slot_names()[index]) == name
    assert check.get_material(index) == target[name], name
    u.log('FIELD_GEAR_SLOT %s=%s' % (name, check.get_material(index).get_name()))
u.log('FIELD_GEAR_COMPLETE restored=%d slots=%d changed=%d' % (restore, len(names), changed))
