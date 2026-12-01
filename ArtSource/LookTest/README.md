# ArtSource/LookTest

Reference models for judging the toon look (spec §6.1, D16) on an anime face. **Look test only**: not
items, not part of the item pipeline, never cooked (`/Game/AttiresDesire/LookTest` is in
`DirectoriesToNeverCook`, Config/DefaultGame.ini; D26).

| Folder | Model | License |
|---|---|---|
| `seed_san/` | Seed-san by VirtualCast, Inc. (VRM 1.0) | VRM Public License 1.0, credit required: [../licenses/vrm-seed-san.md](../licenses/vrm-seed-san.md) |

Rebuild (Blender 5.3 with the "VRM format" extension, MIT: `blender --command extension install --enable vrm`):

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" --background --python Scripts/Blender/convert_look_test.py -- --vrm ArtSource/LookTest/seed_san/Seed-san.vrm --out ArtSource/LookTest/seed_san
./Scripts/run_editor_script.ps1 Scripts/Editor/import_look_test.py   # editor closed
```

In play: `ad.LookTest on` spawns it next to the creator character; the `ad.Look.*` variants apply to it too.
