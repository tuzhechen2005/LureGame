"""Run in UE after the Journey fish, named variants and natural perch imports.

Adds a vertex-only pass to the existing skin materials. No texture, mesh or
shading connections are replaced. Zero primitive data gives the authored pose.
"""
import unreal as u


LIB = u.MaterialEditingLibrary
WPO = u.MaterialProperty.MP_WORLD_POSITION_OFFSET
LABEL = 'Fish spine and gills'
SKINS = ('JourneyFish/M_Bass', 'JourneyFish/M_Pike', 'JourneyFish/M_Trout',
         'JourneyFish/M_GhostPike', 'JourneyFish/M_KingTail', 'Perch/M_PerchNatural_Skin')

# Unify the two meshes' local X coordinates. The joint is at station 1 on
# both meshes, including the shortened and oversized fins of the named fish.
# Both pieces use the body's world-space lateral axis, even when the outer
# fin has an extra small rotation. The jaw and eye sockets stay rigid.
SHADER = """
float station = (Stroke.z < 0.0 ? 1.0 : 0.0) - Rest.x * abs(Stroke.z);
float u = saturate((station + 0.38) / 2.08);
float drive = sin(Stroke.x - 4.85 * u) + Stroke.w;
float flex = u * u * (1.6 - 0.6 * u) * Stroke.y * drive;
float operculum = smoothstep(0.18, 0.39, -station) *
                  (1.0 - smoothstep(0.49, 0.60, -station));
float side = clamp(Rest.y * abs(Stroke.z) * 10.0, -1.0, 1.0);
return Flank.xyz * (flex + Flank.w * operculum * side);
"""


def append_motion(mat):
    def expression(kind, x, y, **settings):
        node = LIB.create_material_expression(mat, kind, x, y)
        for key, value in settings.items():
            node.set_editor_property(key, value)
        return node

    def primitive(name, index, y):
        return expression(u.MaterialExpressionVectorParameter, -910, y,
                          parameter_name=name, default_value=u.LinearColor(0, 0, 0, 0),
                          use_custom_primitive_data=True, primitive_data_index=index)

    rest = expression(u.MaterialExpressionLocalPosition, -910, 730,
                      included_offsets=u.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    sources = [('Rest', rest, 'XYZ'),
               ('Flank', primitive('FishFlank', 0, 870), 'RGBA'),
               ('Stroke', primitive('FishStroke', 4, 1150), 'RGBA')]
    pins = []
    for name, _, _ in sources:
        pin = u.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    wave = expression(u.MaterialExpressionCustom, -420, 810, description=LABEL,
                      inputs=pins, code=SHADER, output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
    for name, source, channel in sources:
        assert LIB.connect_material_expressions(source, channel, wave, name), name
    assert LIB.connect_material_property(wave, '', WPO)


def main():
    targets = []
    for path in SKINS:
        mat = u.load_asset('/Game/Fishing/' + path)
        assert isinstance(mat, u.Material), path
        current = LIB.get_material_property_input_node(mat, WPO)
        if current:
            assert isinstance(current, u.MaterialExpressionCustom) and (
                current.get_editor_property('description') == LABEL), 'Existing WPO on ' + path
        targets.append((mat, current))
    for mat, current in targets:
        if not current:
            append_motion(mat)
        elif current.get_editor_property('code') != SHADER:
            current.set_editor_property('code', SHADER)
        else:
            u.log('FISH_MOTION unchanged ' + mat.get_name())
            continue
        LIB.recompile_material(mat)
        assert u.EditorAssetLibrary.save_loaded_asset(mat, False)
        u.log('FISH_MOTION saved ' + mat.get_name())
    u.log('FISH_MOTION_COMPLETE materials=' + str(len(targets)))


main()
