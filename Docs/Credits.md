# Asset credits

Powered by Poly Haven — https://polyhaven.com

The following source scans and textures are CC0, downloaded through the Poly Haven public API:
- https://polyhaven.com/a/rock_moss_set_01
- https://polyhaven.com/a/tree_small_02
- https://polyhaven.com/a/grass_medium_01

Models were reduced, repositioned and converted for this game. Source downloads and material mappings are retained in ArtSource/Nature and ArtSource/Realistic.

Fishing equipment, legacy fish geometry, water and gameplay are project-authored. The natural perch replacement is based on holmen's **Fish Perch**, released under CC0 on [Blend Swap](https://blendswap.com/blend/8888). Original source, license, pinned archive provenance, and conversion notes are retained in `ArtSource/ThirdParty/Perch`. The landing net is project-authored. Anatomical hands are adapted from the MakeHuman CC0 base mesh; the Aksel skin textures are by Mindfront from the MakeHuman skins02 CC0 pack. Source files and licenses are retained in ArtSource/HumanBase. Hand posing and sleeves are project modifications. Unreal Engine built-in sky and primitives remain subject to Epic's engine license. The DroidSansFallback font is distributed under Apache 2.0; see Apache-2.0.txt.
- Shore ground: https://polyhaven.com/a/brown_mud_leaves_01 (CC0).

The new first-person skeleton and initial finger articulation derive from Epic's
Unreal Engine mannequin template and `MF_Pistol_Idle_ADS` animation, installed
with UE 5.8. These Epic-derived parts remain subject to the Unreal Engine license;
they are not CC0. The visible human mesh and skin retain the MakeHuman/Mindfront
credits above. The fishing pose solver, reeling motion, mesh fitting and weighted
jacket are project modifications.

The Journey update retains the authored first-person skeleton and left-hand
motion, with new right-arm keyframes in `A_JourneyReel`. The new gloves are fitted to that mesh. The glove seams, wrist
guards, cork grip, reel, third-person angler, additional bank cover and the
bass, pike and trout meshes and textures were created for this project.
Rebuild scripts are under `Tools/build_journey_*.py`. The original perch
source and the licensing of the first-person skeleton remain as described above.

## Field scenery and sky

[Poly Haven](https://polyhaven.com/license) publishes the following assets under
[CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/).
The three source files are in `ArtSource/Field/`.

| Source and contributors | Local file | Use in Field |
| --- | --- | --- |
| [Fir Tree 01](https://polyhaven.com/a/fir_tree_01) · Rob Tuytel (photography), Rico Cilliers (original model) | `fir_tree_01_twig_diff_2k.jpg` | The foliage shader tints the twig colours by position and height. |
| [Fir Tree 01](https://polyhaven.com/a/fir_tree_01) · same contributors | `fir_tree_01_twig_alpha_2k.png` | The opacity mask defines the outlines of the needles and twigs. |
| [Kloofendal 48d Partly Cloudy (Pure Sky)](https://polyhaven.com/a/kloofendal_48d_partly_cloudy_puresky) · Greg Zaal (original HDRI), Jarod Guest (sky edits) | `kloofendal_48d_partly_cloudy_puresky_4k.exr` | The sky shader samples cloud detail and relights it for the current weather and time of day. |

The project generates the fir and ridgeline geometry in `Tools/build_field_scenery.py`.
The fir branches use selected regions of the two twig maps. The trunk and
canopy materials reuse [Tree Small 02](https://polyhaven.com/a/tree_small_02)
by Rico Cilliers. The ridgeline shader uses the diffuse texture from
[Rock Moss Set 01](https://polyhaven.com/a/rock_moss_set_01) by Kless Gyzen.

`Tools/import_field_scenery.py` and `Tools/import_field_weather.py` create
the Unreal materials. The first-person jacket, glove and tackle finishes are
procedural materials created for the project in `Tools/field_gear_materials.py`.
