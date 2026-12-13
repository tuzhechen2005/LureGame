"""Create tackle finishes and tint the jacket. Use -FieldJacketOnly to skip tackle."""
import unreal as u

ROOT = '/Game/Fishing/JourneyAngler'
assets = u.AssetToolsHelpers.get_asset_tools()
editor = u.EditorAssetLibrary
ml = u.MaterialEditingLibrary


def create(name, skinned=False):
    path = ROOT + '/' + name
    mat = u.load_asset(path) if editor.does_asset_exist(path) else assets.create_asset(
        name, ROOT, u.Material, u.MaterialFactoryNew())
    assert isinstance(mat, u.Material), name
    ml.delete_all_material_expressions(mat)
    if skinned:
        mat.set_editor_property('used_with_skeletal_mesh', True)
    return mat


def node(kind, x, y, **fields):
    item = ml.create_material_expression(material, kind, x, y)
    for key, value in fields.items():
        item.set_editor_property(key, value)
    return item


def tint(name, y):
    return node(u.MaterialExpressionVectorParameter, -840, y,
                parameter_name=name, default_value=u.LinearColor(0, 0, 0, 1))


def scalar(name, value, x, y):
    return node(u.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def paint(code, **sources):
    ports = []
    for name in sources:
        port = u.CustomInput()
        port.set_editor_property('input_name', name)
        ports.append(port)
    dye = node(u.MaterialExpressionCustom, -380, -170, code=code, inputs=ports,
               output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
    for name, source in sources.items():
        colour, channel = source if isinstance(source, tuple) else (source, '')
        assert ml.connect_material_expressions(colour, channel, dye, name), name
    assert ml.connect_material_property(dye, '', u.MaterialProperty.MP_BASE_COLOR)
    return dye


def save():
    ml.recompile_material(material)
    assert editor.save_loaded_asset(material, False)
    u.log('JOURNEY_FINISH ' + material.get_path_name())


# The body reads the original atlas material. M_AnglerFinish is only a
# runtime override on the handle, crank and shaft. Skip both tackle parents
# for a clothing-only update, preserving their workshop dye parameters.
jacket_only = '-fieldjacketonly' in u.SystemLibrary.get_command_line().lower().split()
if not jacket_only:
    # UVMap on the machined grip runs once around the circumference and once
    # from end to end. Fade the spiral at grazing angles to avoid moire.
    material = create('M_TackleFinish', True)
    paint("""
      float2 uv = GripUV.xy;
      float wind = uv.x * 2.0 + uv.y * lerp(8.0, -11.0, step(1.5, Wrap));
      float fade = 1.0 - smoothstep(0.10, 0.48, fwidth(wind));
      float3 cord = Dye.rgb * (0.84 + 0.16 * fade * sin(6.283185 * wind));
      float rib = abs(abs(uv.y - 0.5) - 0.37);
      float band = 1.0 - smoothstep(0.012, 0.020 + fwidth(uv.y), rib);
      float seam = 1.0 - smoothstep(0.02, 0.075, abs(frac(wind) - 0.5));
      return lerp(Dye.rgb, lerp(cord, Edge.rgb, max(band, seam * fade * 0.45)), step(0.5, Wrap));
    """, GripUV=node(u.MaterialExpressionTextureCoordinate, -840, -540),
          Dye=tint('Dye', -350), Edge=tint('Edge', -120), Wrap=scalar('Wrap', 0.0, -840, 110))
    assert ml.connect_material_property(scalar('Matte', .35, -380, 140), '', u.MaterialProperty.MP_ROUGHNESS)
    assert ml.connect_material_property(scalar('Metal', .4, -380, 300), '', u.MaterialProperty.MP_METALLIC)
    save()

    # build_journey_angler.py places each finish in its own inset UV tile. FBX
    # flips V on import. Indexing the tile keeps the mask stable at distant mips.
    material = create('M_AnglerFinish')
    cloth = node(u.MaterialExpressionTextureSample, -840, -820,
                 texture=u.load_asset(ROOT + '/T_AnglerCloth'),
                 sampler_type=u.MaterialSamplerType.SAMPLERTYPE_COLOR)
    rm = node(u.MaterialExpressionTextureSample, -380, 300,
              texture=u.load_asset(ROOT + '/T_AnglerRM'),
              sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    paint("""
      float2 grid = float2(Atlas.x, 1.0 - Atlas.y) * float2(8.0, 4.0);
      float tile = floor(grid.x) + 8.0 * floor(grid.y);
      float3 coat = 0.0;
      if (tile == 20.0 || tile == 18.0) coat = PoleDye.rgb;
      if (tile == 21.0) coat = Braid.rgb;
      if (tile == 15.0) coat = ReelDye.rgb;
      if (tile == 14.0) coat = Shaft > 0.5 ? PoleEdge.rgb : ReelEdge.rgb;
      float grain = 0.86 + 0.14 * saturate(Pigment.r * 2.1);
      return dot(coat, coat) > 0.0001 ? coat * grain : Pigment.rgb;
    """, Atlas=node(u.MaterialExpressionTextureCoordinate, -840, -1020),
          Pigment=(cloth, 'RGB'), PoleDye=tint('PoleDye', -500), PoleEdge=tint('PoleEdge', -270),
          ReelDye=tint('ReelDye', -40), ReelEdge=tint('ReelEdge', 190), Braid=tint('Braid', 420),
          Shaft=scalar('Shaft', 0.0, -840, 650))
    assert ml.connect_material_property(rm, 'R', u.MaterialProperty.MP_ROUGHNESS)
    assert ml.connect_material_property(rm, 'G', u.MaterialProperty.MP_METALLIC)
    save()


# Retain the cloth sample's weave, panel shading and separate roughness map.
# Tiles 0 and 1 are shell and fold in build_journey_angler.py. The cap,
# backpack, glove piping and all fishing equipment use different swatches.
material = u.load_asset(ROOT + '/M_JourneyAngler')
assert isinstance(material, u.Material)
base = ml.get_material_property_input_node(material, u.MaterialProperty.MP_BASE_COLOR)
label = 'Field jacket olive'
code = """
  float2 grid = float2(Atlas.x, 1.0 - Atlas.y) * float2(8.0, 4.0);
  float tile = floor(grid.x) + 8.0 * floor(grid.y);
  // Match field_gear_materials.py in linear light. The original green
  // channel carries the fabric texture at sRGB 129 (shell) or 88 (fold).
  if (tile == 0.0) return float3(0.095, 0.119, 0.081) * (Cloth.g / 0.2195);
  if (tile == 1.0) return float3(0.044, 0.057, 0.041) * (Cloth.g / 0.0976);
  return Cloth.rgb;
"""
if isinstance(base, u.MaterialExpressionCustom) and base.get_editor_property('description') == label:
    if base.get_editor_property('code') != code:
        base.set_editor_property('code', code)
        save()
else:
    assert isinstance(base, u.MaterialExpressionTextureSample), 'Unexpected angler base colour'
    assert base.get_editor_property('texture') == u.load_asset(ROOT + '/T_AnglerCloth')
    dye = paint(code, Atlas=node(u.MaterialExpressionTextureCoordinate, -840, -540), Cloth=(base, 'RGB'))
    dye.set_editor_property('description', label)
    save()
u.log('FIELD_JACKET_COMPLETE tiles=0,1')
if not jacket_only:
    u.log('JOURNEY_FINISHES_COMPLETE materials=2')
