# ArtSource/MakeHuman

Sources built from MakeHuman CC0 data (license: [../licenses/makehuman-cc0.md](../licenses/makehuman-cc0.md)).
Generated files: don't edit them by hand, rebuild them.

## body_a (base body, FR-020/FR-021, spec §5.2)

| File | What |
|---|---|
| `body_a/body_a.blend` | Blender source (mesh + `game_engine` rig + shape keys) |
| `body_a/SK_BodyA.fbx` | Export for Unreal, imported by `Scripts/Editor/import_base_body.py` |
| `body_a/body_a.build.json` | Build record: macros, versions, slider extremes, stats |

Rebuild (Blender 5.3 with the MPFB extension installed, Blender closed or not, it runs headless):

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" --background --python Scripts/Blender/build_base_body.py -- --out ArtSource/MakeHuman/body_a
# then in Unreal (or headless via -run=pythonscript):
#   Scripts/Editor/import_base_body.py, then Scripts/Editor/create_creator_stage.py
```

- Neutral: feminine young adult (gender 0, age 0.5 = 25 y, all other macros 0.5). MakeHuman's own head (placeholder until the anime head, D26).
- Shape keys `weight_min/_max`, `chest_min/_max` (cup size). Height is a bone-scale slider (D31): the build record stores the Root scale for macro 0.30/0.65 (≈ 1.45-1.79 m) under `bone_scale_sliders`.
- Exported in centimeters (scene unit scale 0.01, applied transforms), so bones have scale 1 in Unreal.
- Sections: `M_BodyA_Skin`, `M_BodyA_Underwear` (placeholder region of the body mesh, FR-125), `M_BodyA_Eyes` (MakeHuman eyeball helpers).
