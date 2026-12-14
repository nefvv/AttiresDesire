# ArtSource/Placeholders

M0 placeholder items and body hide regions, generated from body_a (MakeHuman CC0 data, license:
[../licenses/makehuman-cc0.md](../licenses/makehuman-cc0.md)). Not final art (CLAUDE.md §11).
Generated files: don't edit them by hand, rebuild them.

| Folder / file | What |
|---|---|
| `hair_short_01/SK_Hair_Short01.src.fbx` | Draft of the short hair (offset shell of the scalp down to the nape), no morphs; `SK_Hair_Short01.fbx` (+ `.morphs.json`) is made from it by the morph transfer step |
| `hair_ponytail_01/SK_Hair_Ponytail01.src.fbx` | Draft: scalp shell plus a generated ponytail on the head bone (output `SK_Hair_Ponytail01.fbx` as above) |
| `top_tank_01/SK_Top_Tank01.src.fbx` | Draft: sleeveless top from the hips to the shoulders; hides body region `torso` (output `SK_Top_Tank01.fbx` as above) |
| `body_a_regions/SK_BodyA_Hide_torso.fbx` | Body skin faces under the top, at least 3 cm from its edge, at the exact body positions (Mutable Remove Mesh) |
| `placeholders.blend` | Blender source of all of the above |
| `placeholders.build.json` | Build record: offsets, triangles, morph deltas, hidden regions |

Rebuild (after `build_base_body.py`, Blender 5.3, no add-ons needed):

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" --background ArtSource/MakeHuman/body_a/body_a.blend --python Scripts/Blender/build_placeholder_items.py -- --out ArtSource/Placeholders
# then, with the editor closed (import_item.py runs the Blender morph transfer step for every item first):
./Scripts/run_editor_script.ps1 Scripts/Editor/import_placeholder_items.py   # hide regions
./Scripts/run_editor_script.ps1 Scripts/Editor/import_item.py
./Scripts/run_editor_script.ps1 Scripts/Editor/build_character_object.py
./Scripts/run_editor_script.ps1 Scripts/Editor/create_creator_stage.py
```

How they follow the body (spec §5.2, D17, D36): each draft is an outer and an inner (flipped) offset shell of body faces with a rim, so it keeps the body's skin weights (height bone scale, animation). The body's shape keys (weight, chest incl. `chest_max_half`, muscle, hips) are transferred to it by `Scripts/Blender/transfer_body_morphs.py`, the same step a real item goes through; morphs that don't reach an item are not carried (hair has no `chest_*` / `hips_*`, listed in `<mesh>.morphs.json`).

Edges (fix for dark strips at the armpits): the inner layer's boundary goes 0.3 cm into the skin and
the rim is flat-shaded with sharp edges, so the edge seals against the body; hide regions keep a 3 cm
margin to the item's edge in every shape key, so the skin the edge tucks into is never removed.
Materials: `import_placeholder_items.py` makes instances of `M_Placeholder`, which has the skeletal
mesh and morph target usage flags Mutable's generated meshes need (`Scripts/Editor/placeholder_material.py`).
