# Seed-san (VRM sample model) — look test only

| | |
|---|---|
| Asset | `ArtSource/LookTest/seed_san/Seed-san.vrm` (VRM 1.0) |
| Author / copyright | VirtualCast, Inc. |
| Source | https://github.com/vrm-c/vrm-specification/tree/master/samples/Seed-san (downloaded 2026-12-01, `vrm/Seed-san.vrm`) |
| License | VRM Public License 1.0, https://vrm.dev/licenses/1.0/ (as stated in the sample's README and in the file's `VRMC_vrm.meta`) |
| Credit (required) | "Seed-san model by VirtualCast, Inc." |
| Use in this project | Anime-face look test for the toon comparison (spec §13 M0, D26). Not an item, not shipped: `/Game/AttiresDesire/LookTest` is in `DirectoriesToNeverCook` (Config/DefaultGame.ini). |

License fields in the file (`VRMC_vrm.meta`, read 2026-12-01):

| Field | Value | Meaning for us |
|---|---|---|
| avatarPermission | everyone | anyone may use the avatar |
| commercialUsage | corporation | commercial use, also by companies |
| modification | allowModificationRedistribution | modification and redistribution of modified versions allowed |
| allowRedistribution | true | storing it in our (private) repository is fine |
| creditNotation | required | credit "VirtualCast, Inc." wherever it is shown (Credits, if it were ever shipped; the asset records carry the attribution) |
| allowExcessivelySexualUsage / Violent / PoliticalOrReligious / AntisocialOrHate | true | not relevant; the look test shows the model as is |

Conversion (`Scripts/Blender/convert_look_test.py`): VRM → FBX in centimeters (shape keys and helper
objects removed), base color textures extracted unchanged, materials replaced by our placeholder /
toon materials for the comparison.

## Not used: AvatarSample_M (VRoid)

`ArtSource/VRoid/AvatarSample_M.vrm` (pixiv VRoid Project) was proposed first. Its embedded VRM 1.0
meta says `avatarPermission: onlyAuthor`, `commercialUsage: personalNonProfit`,
`modification: prohibited`, `allowRedistribution: false`, `creditNotation: required`. That rules out
converting it (modification) and committing it (redistribution), and it is non-commercial / no-
derivatives, which CLAUDE.md §11 never allows. VRoid's official sample-model terms could not be read
automatically (the site refuses automated access), so the file's own terms apply. Decision
(2026-12-01, developer): use a model with a permissive license instead; the VRoid file stays
uncommitted.
