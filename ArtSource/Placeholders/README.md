# ArtSource/Placeholders

M0 placeholder items and body hide regions, generated from body_a (MakeHuman CC0 data, license:
[../licenses/makehuman-cc0.md](../licenses/makehuman-cc0.md)). Not final art (CLAUDE.md §11).
Generated files: don't edit them by hand, rebuild them.

| Folder / file | What |
|---|---|
| `hair_short_01/SK_Hair_Short01.fbx` | Short hair: offset shell of the scalp down to the nape |
| `hair_ponytail_01/SK_Hair_Ponytail01.fbx` | Scalp shell plus a generated ponytail on the head bone |
| `top_tank_01/SK_Top_Tank01.fbx` | Sleeveless top from the hips to the shoulders; hides body region `torso` |
| `body_a_regions/SK_BodyA_Hide_torso.fbx` | Body skin faces under the top, at least 3 cm from its edge, at the exact body positions (Mutable Remove Mesh) |
| `placeholders.blend` | Blender source of all of the above |
| `placeholders.build.json` | Build record: offsets, triangles, morph deltas, hidden regions |

Rebuild (after `build_base_body.py`, Blender 5.3, no add-ons needed):

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" --background ArtSource/MakeHuman/body_a/body_a.blend --python Scripts/Blender/build_placeholder_items.py -- --out ArtSource/Placeholders
# then, with the editor closed:
./Scripts/run_editor_script.ps1 Scripts/Editor/import_placeholder_items.py
./Scripts/run_editor_script.ps1 Scripts/Editor/build_character_object.py
./Scripts/run_editor_script.ps1 Scripts/Editor/create_creator_stage.py
```

How they follow the body (spec §5.2, D17): each item is an outer and an inner (flipped) offset shell
of body faces with a rim, so it keeps the body's skin weights (height bone scale, animation) and
gets every body shape key re-offset along that key's normals (morph targets of the same names).
Unreal drops morphs that don't move a mesh, so e.g. the hair has no `chest_*` morphs.

Edges (fix for dark strips at the armpits): the inner layer's boundary goes 0.3 cm into the skin and
the rim is flat-shaded with sharp edges, so the edge seals against the body; hide regions keep a 3 cm
margin to the item's edge in every shape key, so the skin the edge tucks into is never removed.
Materials: `import_placeholder_items.py` makes instances of `M_Placeholder`, which has the skeletal
mesh and morph target usage flags Mutable's generated meshes need (`Scripts/Editor/placeholder_material.py`).
