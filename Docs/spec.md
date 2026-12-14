# Technical Specification — Attire's Desire

| | |
|---|---|
| Status | Draft v0.4 — **Unreal Engine version** (replaces the web/Three.js version v0.2; reviewed 2026-11-25) |
| Implements | [`requirements.md`](./requirements.md) |
| Agent rules | [`../CLAUDE.md`](../CLAUDE.md) |

This document describes **how** the requirements are built. Requirement IDs (`FR-xxx`, `NFR-xxx`) refer to `requirements.md`. If you change a decision here, update the **Decision log** (§15).

Items marked **[verify in M0]** depend on engine features whose exact behavior has to be confirmed in the tech spike before building on them.

---

## 1. Architecture overview

```
┌──────────────────── Windows PC: Unreal Engine 5.8 game ─────────────────────┐
│                                                                             │
│  ADUI (CommonUI / UMG)            ADGame (game mode, flow, camera)          │
│   ├─ Creator screens               │                                        │
│   ├─ Gallery / Detail / Leaderboard│                                        │
│   ├─ Stories / Suggestions / Login │                                        │
│   └─ Moderator panel (role-gated)  │                                        │
│        │ edits                     ▼                                        │
│        ▼                     ADCharacter                                    │
│  ADCore: FCharacterData ───► ├─ UCharacterAssembler (Mutable instance)      │
│   (USTRUCT, JSON, validation,├─ Item catalog (UItemDefinition data assets)  │
│    migrations)               ├─ Toon materials, decals, camera presets      │
│        │                     └─ Thumbnail capture (SceneCapture2D)          │
│        ▼                                                                    │
│  ADBackend: HTTP client (FHttpModule) → Supabase Auth / REST / Storage      │
└───────────────────────────────────┬─────────────────────────────────────────┘
                                    │ HTTPS (JSON)
┌───────────────────────── Supabase (EU, Frankfurt) ──────────────────────────┐
│ Auth (email OTP, OAuth) │ Postgres + RLS │ Storage (thumbnails)            │
│ Edge Functions (publish-character, …) │ pg_cron (leaderboards, cleanup)     │
└─────────────────────────────────────────────────────────────────────────────┘
```

**Key principles**
1. **`FCharacterData` (JSON) is the single source of truth.** UI edits it, the character system renders it, the server stores it. Meshes are never uploaded. (FR-062)
2. **Character logic lives in C++ modules**, independent of UI (NFR-060). Blueprints are thin: layout, animation, visual tuning.
3. **Data-driven items.** Adding an item = asset + `UItemDefinition` data asset. No code change (NFR-061).
4. **Fast path for small changes.** Colors and sliders only update material parameters and morph weights; only item swaps trigger a Mutable rebuild (§5.3).
5. **Vanilla engine.** Use the launcher build of Unreal Engine 5.8, no engine source changes. This keeps plugins (Mutable, Meshy, Unreal MCP) and updates simple.
6. **Community features are in the game first** (FR-070 ff.). A web gallery on the same backend comes later (M5).

## 2. Technology choices

| Area | Choice | Why |
|---|---|---|
| Engine | Unreal Engine 5.8 (launcher build) | Visual quality, native performance, Mutable for character customization |
| Character customization | **Mutable** (Customizable Objects plugin, Epic; 1.8.0 Beta in UE 5.8) | Built for character creators: mesh/texture merging, body-hiding under clothes, parameters. Verified in M0 (D18): item swaps ~35 ms, real-time morph targets, Remove Mesh body hiding |
| Fallback | Leader Pose (one component per item) + morph targets | Kept as a code path (`ECharacterAssemblyBackend::LeaderPose`). `FSkeletalMeshMerge` drops morph targets, so a merged-mesh fallback can't follow the sliders |
| Language | C++ (core and UI layout), Blueprints (animation graphs, visual tuning, glue), Python editor scripts (asset automation) | Agents work best with text code; Python editor scripting automates asset setup |
| UI | CommonUI + UMG widgets built in C++ (no Blueprint layout assets, D38), plain-delegate view models (D21) | Mouse/keyboard and gamepad from the start; headless-friendly and reviewable |
| Toon look | Custom toon material functions + post-process (outline), no engine shading-model changes | Keeps vanilla engine [approach chosen in M0, §6] |
| Base body | **MakeHuman** base mesh + targets (CC0) via **MPFB2** in Blender, plus own anime head | Clean, animation-ready body with hundreds of shape targets, no license obligations |
| Asset sources | MakeHuman (CC0), open-source (CC0/CC-BY), Meshy (AI-generated), VRoid, later commissioned | See §10 |
| Backend | Supabase (Postgres, Auth, Storage, Edge Functions, pg_cron), EU region | Unchanged from the web version |
| Backend access from Unreal | Own `ADBackend` module on `FHttpModule` + `Json` (no official Supabase Unreal SDK) | Small surface: auth, REST, storage, functions |
| Schema | JSON Schema file `Schema/character.schema.json` (source of truth) + shared fixtures | Used by C++ tests and the TypeScript edge function |
| Version control | Git + Git LFS (lockable `.uasset` / `.umap`) | Binary assets can't be merged; locking prevents conflicts |
| AI tooling | Claude Code + **Unreal MCP** plugin (Epic, plugin name `ModelContextProtocol`, Experimental in 5.8; MCP server in the editor) + **`EditorToolset`** (Epic, editor-only, Experimental; provides the MCP tools for PIE, viewport screenshots, actors, assets and scripted tool calls, D27), Meshy plugin. Not needed: `MCPClientToolset` (the reverse direction) | Editor automation, asset import |
| Crash reporting | Sentry (EU region) Unreal SDK or BugSplat, decided in M4 | Crash dumps from testers |
| Distribution | itch.io / Steam Playtest for closed beta, Steam for release (M5) | |

## 3. Repository layout

```
/
├─ AttiresDesire.uproject
├─ CLAUDE.md                      (agent rules, read automatically by Claude Code)
├─ .gitattributes                 (LFS + lockable for *.uasset, *.umap, *.fbx, *.blend, *.png …)
├─ Config/                        DefaultEngine.ini, DefaultGame.ini, Scalability, Localization
│  └─ WordFilter/                 word lists EN + DE (source for client and server filter, §12)
├─ Plugins/                       project plugins only (never engine plugins)
├─ Source/
│  ├─ AttiresDesire/              primary game module (thin)
│  ├─ ADCore/                     FCharacterData, JSON, validation, migrations, word filter, config
│  ├─ ADCharacter/                assembler (Mutable), item catalog, materials, decals, camera, thumbnails
│  ├─ ADBackend/                  Supabase client: auth, REST, storage, functions, rate-limit handling
│  ├─ ADUI/                       CommonUI base widgets, view models, screen flow
│  ├─ ADGame/                     game mode, player controller, creator stage, input
│  └─ ADEditor/                   (editor-only) validators, catalog/credits export, import helpers
│     (tests live in each module under Private/Tests/)
├─ Content/AttiresDesire/
│  ├─ Characters/Base/            base body, head, skeleton, physics asset, CO_Character (Mutable)
│  ├─ Items/<Slot>/<ItemId>/      meshes, textures, materials, DA_<ItemId> (UItemDefinition)
│  ├─ Materials/Toon/             master materials, material functions, MPC
│  ├─ Decals/                     make-up and face detail masks
│  ├─ Animations/                 idle, poses
│  ├─ UI/                         widget Blueprints, styles, icons
│  ├─ Maps/                       L_MainMenu, L_CreatorStage, L_PerfTest, L_Thumbnail
│  └─ Data/                       data tables, catalog config, localization
├─ Schema/
│  ├─ character.schema.json       source of truth for CharacterData
│  └─ fixtures/                   valid/invalid examples per schema version (used by C++ + TS tests)
├─ Backend/supabase/
│  ├─ migrations/                 SQL migrations (only way to change the DB)
│  ├─ functions/publish-character/
│  └─ seed.sql
├─ ArtSource/                     .blend, MPFB2 projects, VRoid files, Meshy downloads (Git LFS)
│  └─ licenses/                   saved terms, licenses, contracts (FR-133)
├─ Scripts/
│  ├─ Editor/                     Unreal Python editor scripts (import, setup, batch operations)
│  ├─ build.ps1, test.ps1, validate.ps1, package.ps1, perf.ps1, vscode.ps1
│  └─ ci/
└─ Docs/
   ├─ requirements.md, spec.md
   └─ art-style-guide.md          (created in M0)
```

---

## 4. Data model — CharacterData

`Schema/character.schema.json` is the contract. In C++ it is mirrored by `USTRUCT FCharacterData` (ADCore) and serialized with `FJsonObjectConverter` plus custom handling for versioning. Example (schema version 1):

```jsonc
{
  "schemaVersion": 1,
  "catalogVersion": "2026.12.01-1",       // item catalog the character was made with
  "base": "body_a",                        // FR-020: only body_a until M5
  "body": {                                // normalized 0..1, default 0.5 → MakeHuman targets (§5.2)
    "height": 0.5, "headSize": 0.5, "shoulders": 0.5, "chest": 0.5,
    "waist": 0.5, "hips": 0.5, "armLength": 0.5, "legLength": 0.5,
    "weight": 0.5, "muscle": 0.5
  },
  "skin": { "tone": "#F2C9A9" },
  "face": {
    "eyes":   { "shape": "eyes_02", "irisLeft": "#3A7BD5", "irisRight": "#3A7BD5" },
    "brows":  { "style": "brows_01", "color": "#3B2A20" },
    "mouth":  { "style": "mouth_01" },
    "sliders": { "eyeSize": 0.5, "eyeSpacing": 0.5, "jaw": 0.5 },
    "details": [ { "id": "freckles_01", "opacity": 0.6 } ]
  },
  "hair": { "style": "hair_03", "color": "#2B1B17", "highlight": "#7A4A3A" },
  "outfit": {
    "top":       { "id": "top_hoodie_01", "colors": ["#222222", "#FFFFFF"] },
    "bottom":    { "id": "bottom_jeans_01", "colors": ["#2F4A6D"] },
    "fullBody":  null,
    "outerwear": null,
    "legwear":   null,
    "shoes":     { "id": "shoes_sneaker_01", "colors": ["#FFFFFF", "#D33F49"] }
  },
  "accessories": [ { "id": "glasses_round_01", "colors": ["#C9A227"] } ],
  "makeup": {
    "lipstick":  { "style": "lip_01", "color": "#B0444F", "opacity": 0.7 },
    "blush":     null,
    "eyeshadow": { "style": "shadow_02", "color": "#7D5BA6", "opacity": 0.5 },
    "eyeliner":  null
  },
  "pose": "idle_01"
}
```

### 4.1 Validation rules (client and server)
- All IDs exist in the item catalog of `catalogVersion` (or a newer one) and fit `base` and their slot (`FItemCatalog::Validate`, ADCharacter, M1; the server runs the same rules from `ItemCatalog.json`). Retired ids are valid, they load as their replacement (§4.1a). This includes eye/brow/mouth shapes, make-up styles, face details and poses: they are all catalog entries with their own slot (§5.4).
- Colors `#RRGGBB` in **sRGB**; the assembler converts to linear before setting material parameters. Sliders and opacity `0 ≤ x ≤ 1`; `colors` length = item's color region count.
- `fullBody` set ⇒ `top` and `bottom` are `null`. Accessories: max 1 per accessory slot (head, face, ears, neck, wrist, hand, waist, back), so at most 8. Face details: max 8.
- Max serialized size 8 KB, measured on the canonical form (condensed, fixed key order, slider keys sorted; `FCharacterDataJson::ToJsonString`). Raw input is capped at 32 KB before parsing so pretty-printed exports still load.
- Formats (M1, `ADCore`; the same rules in `character.schema.json`): ids `^[a-z][a-z0-9_]{0,63}$`; slider names (body and face) `^[a-z][A-Za-z0-9]{0,31}$`, at most 32 each, missing sliders mean 0.5; `catalogVersion` `^[0-9A-Za-z._-]{1,32}$`; colors upper-case `#RRGGBB`; at most 8 colors per item; accessory ids and face detail ids are unique.
- All top-level sections and all slot keys are required; empty slots and make-up layers are written as `null` (in C++ an empty `Id` / `Style`). Slider names are not hard-coded in C++ or the schema: they are validated against `DT_BodySliders` / face data later.
- **Unknown fields are an error** at the current schema version (`additionalProperties: false`, error `unknown_field`). A newer version is detected by `schemaVersion` first (`unsupported_version`) and never parsed further.
- Errors carry a stable code (`malformed_json`, `too_large`, `missing_field`, `unknown_field`, `wrong_type`, `out_of_range`, `invalid_format`, `too_many`, `duplicate`, `conflict`, `unsupported_version`, `no_migration`, `migration_failed`; catalog rules, M1: `unknown_item`, `wrong_slot`, `incompatible_base`, `wrong_color_count`; accessory slot used twice is `too_many`) and a JSON path; the edge function returns the same codes.

### 4.1a Loading data the client doesn't fully know
- **Unknown item ID** (e.g. a gallery character made with a newer catalog): the slot's fallback item is used and the character still loads (NFR-031).
- **Newer `schemaVersion`** than the client supports: the character is not shown in 3D; the detail view shows the thumbnail and an "update the game" message. Never crash, never down-migrate.

### 4.2 Versioning and migrations (NFR-030, NFR-031)
- Migrations `vN → vN+1` in `ADCore/Private/Migrations/` (C++) and mirrored in the edge function (TS). Both are tested against the same fixtures in `Schema/fixtures/`.
- Migrations are registered steps `FCharacterMigrations::AddStep(N, fn)` operating on the raw JSON (so old shapes need not fit the current struct); the framework bumps `schemaVersion` after each step and fails with `no_migration` on a gap. Schema version 1 is the first version, so there are no shipped steps yet; the chain is tested with test-only steps (`Schema/fixtures/migration/test-v0-*.json`).
- Fixtures (`Schema/fixtures/`): `valid/*.json` must load; `invalid/<errorCode>--<reason>.json` must be rejected with that code; `migration/` holds old-version inputs and the expected current-version result. The C++ tests and (M2) the edge function tests use the same files.
- Load = parse → migrate step by step → validate. The DB keeps the original JSON plus `schema_version`.
- Retired items: the catalog keeps retired IDs with `replacedBy`; the assembler substitutes them silently.

### 4.3 Local storage (FR-009, FR-060)
- Drafts are JSON files in `<FPaths::ProjectSavedDir()>/Characters/<uuid>.json` (packaged game: `%LOCALAPPDATA%/AttiresDesire/Saved/`; editor: the project's `Saved/`), auto-saved every 10 s when dirty.
- Export / import: file dialog to any `.json` file. Imported files go through the same parse → migrate → validate path as everything else.
- Share code (FR-073): published characters are identified by a short code: 8 random characters of Crockford base32 (40 bits, no `I L O U`), shown as `AD-XXXX-XXXX` (e.g. `AD-7K3Q-M2XA`). Generated server-side; on a unique-constraint collision a new code is drawn. Input is case-insensitive and ignores the `AD-` prefix and dashes. Entering it in-game opens the character.

---

## 5. Character system (`ADCharacter`)

### 5.1 Public C++ API (simplified)

```cpp
UCLASS()
class ADCHARACTER_API UCharacterAssembler : public UObject
{
    GENERATED_BODY()
public:
    void Initialize(USkeletalMeshComponent* Target, UItemCatalog* Catalog);
    void Load(const FCharacterData& Data, FOnAssembled OnDone);   // full build
    void Apply(const FCharacterData& Next);                        // diff → minimal work (§5.3)
    void Preload(const TArray<FName>& ItemIds);                   // async load on hover/focus
    void SetPose(FName PoseId);
    FCharacterStats GetStats() const;                              // tris, sections, texture memory
};

UCLASS()
class ADCHARACTER_API UThumbnailCapture : public UObject
{
    GENERATED_BODY()
public:
    void Capture(const FCharacterData& Data, FOnThumbnailReady OnDone); // 512×768 PNG, transparent
};
```

**M0 state (D18):** `UCharacterAssembler` exists with the item part of this API only: `Initialize(Body, Backend, CharacterObject, Items)`, `SetItem(Slot, ItemId, OnDone)` (async, reports the swap latency), `GetItem`, `GetMeshComponents`, `OnMeshChanged` (a new mesh clears morph weights; the owner re-applies the body sliders). Backends: `Mutable` (default; in the editor the CO is compiled on first use per session, < 1 s, swaps requested meanwhile are queued) and `LeaderPose` (fallback; followers also take the body's `SetMorphTarget` weights through the leader pose). `Load`/`Apply` with `FCharacterData`, `Preload`, `SetPose` come in M1. `ACreatorCharacter` owns it in play; console `ad.Item` (prints the outcome: `Success`, `AlreadyWorn`, `ErrorOptimized` = Mutable rebuilt nothing), `ad.Assembler mutable|leaderpose`, `ad.ItemBench [swaps]`, `ad.Shot <name> [yaw focus framed elevation]` (scene capture of the character in the current world, `Saved/Screenshots/Creator/`). Agents verify in PIE through the editor-only `ACreatorCharacter::DebugConsoleCommand` property (set via Unreal MCP `set_properties`; runs the string as a console command in that world), because MCP can't type into the console. Note: an unfocused editor throttles PIE to ~3 fps, so swap wall times there are ~1 s (still 2-3 frames).

**M1 state, CharacterData apply path (task 3):** `ACreatorCharacter::ApplyCharacterData(FCharacterData, FOnCharacterApplied, FOnItemSwapped)` builds the character from a full `FCharacterData`; `ReadCharacterData()` returns the current state. The pieces live in ADCharacter (`CharacterApply.h`: `CharacterApply::Diff`, `CharacterColors::BuildTable / Apply / ParseSrgb`, `FCharacterApplyResult`); the actor drives them and owns the stored state.
1. **Resolve.** `FItemCatalog::ApplyFallbacks` (the catalog is built from the actor's item list; `catalogVersion` from config) substitutes retired, unknown and misfit ids and fits `colors` to the item's regions (§4.1a). One log line per substitution (`ApplyCharacterData: catalog fallback ...`), also in `FCharacterApplyResult::FallbackNotes`.
2. **Diff** against `ReadCharacterData()` (live sliders, worn items, stored colors): `FCharacterDiff` lists changed sliders (missing = 0.5), changed item ids per slot, `bColors` (skin, iris, brows, hair, item regions) and `bOther` (anything the 3D view doesn't show yet).
3. **Act** (§5.3): sliders -> morph weights / bone scales (`SetBodySliderInternal`, one `OnBodyChanged` for all), colors -> material parameters (`CharacterColors::Apply`), both inside the call; each changed item slot the assembler `SupportsSlot` -> `UCharacterAssembler::SetItem` (the only Mutable rebuilds; they merge when requested together). Slots without items yet (eyes, brows, mouth, pose, make-up, accessories, face details) are stored in the data and counted in `ItemsNotRendered`. `FOnCharacterApplied` fires when the last swap is visible (immediately without swaps).
4. **Read-back.** `ReadCharacterData()` = the stored data (what the last apply resolved, plus colors) with body sliders and worn items read from the live character (neutral sliders the data doesn't mention stay out). `ApplyCharacterData(ReadCharacterData())` is a no-op (empty diff, no swap, `UCharacterAssembler::GetUpdateCount()` unchanged; tested with every `Schema/fixtures/valid` file, also through the canonical JSON).
- `ad.Body`, `ad.Item` and the dev panel use the same code: sliders go through the slider setter the apply path uses; `SetItem` builds the changed data and calls `ApplyCharacterData`, so `ad.Item hair foo` (unknown) now wears the slot fallback instead of failing (the dev tool shows the substitution in the log).
- **Files (dev tool):** `ad.Char.Save <file>` writes `ReadCharacterData()` as pretty JSON, `ad.Char.Load <file>` loads (parse -> migrate -> validate), logs catalog violations (not fatal: they degrade, §4.1a) and applies. Relative names are `Saved/Characters/<file>[.json]` (§4.3), absolute paths work. Until the catalog has eyes / brows / mouth / pose items (later M1 tasks) `Save` writes the placeholder ids `eyes_01`, `brows_01`, `mouth_01`, `idle_01` for these required slots so the file is valid CharacterData; they are unknown to the catalog and load as the (empty) slot fallback. The real export / import UI is a later task.

Camera presets (`full`, `upper`, `face`) and orbit/zoom live in `ADGame` (`ACreatorCameraRig`). Region focus (FR-010) reuses the same animated transition with a framing taken from `DT_BodyRegions` (§8.2a): `ACreatorCameraRig::FocusRegion`, `IsRegionFocus`, `GetTargetOrbitState`.
- The rig is the possessed pawn of `ACreatorGameMode` and orbits the actor tagged `CreatorSubject`. Preset framing is stored as fractions of the subject's height (focus height, framed height, elevation), so it follows the height slider (call `RefreshSubjectFrame()` after body changes). Presets keep the current yaw and blend in 0.35 s (ease in/out, distance blended logarithmically); any user input cancels a blend. The camera math is a pure namespace (`CreatorOrbit`) with unit tests.
- Controls (`ACreatorPlayerController`, Enhanced Input built in C++): LMB/MMB drag orbit, RMB drag pan (1:1 with the cursor), wheel zoom; A/D/W/S orbit, arrows pan, Q/E zoom, 1/2/3 presets, F3 stats overlay, F6 developer panel (§8.3a; not F1, which the engine binds to wireframe view in non-Shipping builds); gamepad right stick orbit, left stick pan, triggers zoom, D-pad down/left/up presets. Panning is clamped to the subject's bounds; the camera stays at least 15 cm above the floor (no view from below, also for content safety, FR-125).
- The rig ticks only while a preset blend runs; everything else is event-driven.
- Until the base body exists, `ACreatorPlaceholderMannequin` (175 cm, engine basic shapes) is the subject.

### 5.2 Base body and body shape (FR-020, FR-021, FR-030)
- **Base body** = MakeHuman base mesh exported from Blender with MPFB2, using MPFB2's game-engine rig [verify in M1: bone naming vs. UE retargeting, checked when the first idle animation (FR-007) is retargeted; not exercised in M0], plus an **own anime head** joined at a neck seam (same skin material, matched normals at the seam).
- **Slider mapping**: each slider maps to one or more MakeHuman targets exported as shape keys → Unreal morph targets. Slider `v ∈ [0,1]` drives `<name>_min` with weight `max(0, 1 − 2v)` and `<name>_max` with `max(0, 2v − 1)`; 0.5 = neutral. The mapping table (`DT_BodySliders`) lives in a data table, not in code.
  - MakeHuman's macro modifiers (weight, muscle, proportions) blend several targets non-linearly. Exporting each extreme as a delta from the neutral body and adding them linearly is an approximation; combined extremes are checked for artifacts. M0 result: weight/chest/height combined extremes show no artifacts or clothing clipping (developer check with the dev panel, 2026-12-12). **M1 result (resolved, 2026-12-14, decided by Claude, to be reviewed by the developer):** with the five sliders every extreme and 15 combinations (the worst of a 108-combination clearance search in Blender, e.g. chest + muscle + weight, chest + hips + weight, all min, all max) were rendered with the tank top and both hairstyles (`Saved/Screenshots/ClippingCheck/`, 4 views x 20 poses, Mutable; plus the leader-pose fallback). The automated hole check of the render test (`AttiresDesire.Render.Creator`, skin tinted magenta and the top green, counting skin pixels enclosed by top pixels in front / three-quarter / side / back views) finds **0 pixels at every pose**, so no skin shows through the top. What is not clean: in the Blender clearance search the top's inner layer ends up to ~1.2 cm under the skin at the worst combinations (chest max + muscle min, 136 of 2,196 vertices) and ~0.5 cm for single keys; that part is hidden because Mutable removes the skin under the top (3 cm margin) and the leader-pose fallback hides nothing; it would show on a real item without body hiding, so every item with `HidesBodyRegions` relies on region margins measured in all keys. The linear sum of the macro extremes does not produce visible artifacts on the body itself.
  - **The five M1 sliders (D36):** `weight` (MakeHuman macro weight 0/1), `chest` (macro cupsize 0/1, two-stage below), `height` (bone scale, D31), `muscle` (macro muscle 0/1) and `hips` (MakeHuman measure targets `measure-hips-circ-decr` / `-incr` at weight 1). Muscle and hips were chosen by Claude because FR-021's list has muscle and hips and they change the silhouette of an anime fashion character most (waist-to-hip ratio, athletic vs soft); MakeHuman's `proportions` macro (ideal proportions) was not taken because it fights the anime head. `DT_BodySliders` rows `weight`, `chest`, `height`, `muscle`, `hips`; the dev panel and `ad.Body` list the rows of the table (no code names a slider).
  - **Two-stage morphs (FR-021, M0 known issue fixed):** `FBodySliderRow` has optional `MinHalfMorph` / `MaxHalfMorph`. A half-way morph is a delta from the neutral body at the half-way macro value (`chest_max_half` = cupsize 0.75). Weights for slider value V, u = 2V - 1 on the max side: below u = 0.5 the half morph has weight 2u; above it the half morph has 2 - 2u and the full morph 2u - 1, so the shape is piecewise linear neutral -> half-way -> full and each normal blend covers half the rotation (`BodySliders::StagedWeights`, data-driven: a row without half-way morphs behaves as before). Only `chest_max` needs it (chest min is within 11 deg, weight, muscle and hips within 24 deg at half weight on the body). Result (test `AttiresDesire.Editor.MorphNormals`, body, normal error vs the morphed surface): slider 0.625 18 -> 8 deg, 0.75 **50 -> 9 deg**, 0.875 69 -> 33 deg; render before/after at chest 0.75: `Saved/Screenshots/ClippingCheck/chest075_single_stage_*.png` / `chest075_two_stage_*.png` (the dark tilted band under the breast is gone). On the top the in-between error is limited by the transfer's own shape error (about 50 deg at full chest weight, single or two stages, below the M0 bound of 62 deg), so the top does not gain from the second stage; the test asserts the body improvement (two stages <= 0.6 x single) and the top's 62 deg bound.
- **Default underwear** (FR-125) is part of the base body (texture or non-removable mesh section). Body-hiding regions never remove it.
- **body_a as built in M0** (`Scripts/Blender/build_base_body.py` → `ArtSource/MakeHuman/body_a/`, imported by `Scripts/Editor/import_base_body.py`; D29, D30):
  - MPFB `create_human` with gender 0, age 0.5 (25 y), all other macros 0.5; MakeHuman's own head; eyeball helpers kept as an `Eyes` section; all other helper/joint geometry removed.
  - Rig: MPFB `game_engine` (53 bones), exported in centimeters with unit scale 0.01 so every bone has scale 1 in Unreal (with the default meter export, `Root` carried ×100). Shape keys = mesh at a macro extreme: `weight` (macro 0/1), `chest` (cup size 0/1, plus the half-way key `chest_max_half`, cup size 0.75), and since M1 `muscle` (macro 0/1) and `hips` (measure targets), 9 morph targets in all.
  - **Height is a bone-scale slider (D31):** `DT_BodySliders` row `height` has `Driver = BoneScale`, `ScaleBone = Root` (at the feet, so they stay grounded), `KeepSizeBones = [head]` (scaled 1/s, as MakeHuman's height macro keeps the head size), `MinScale/MaxScale` = 0.913/1.126 measured from macro 0.30/0.65 (≈ 1.45-1.79 m, D29). `UBodyAnimInstance` (ADCharacter) applies the scales after the pose, so animation and leader-pose / Mutable clothing follow; for animations (M1) it becomes the Anim Blueprint's parent class. Cost: ~0.03 ms game thread + 0.02 ms worker per body.
  - LOD1: 50 % triangles with morph targets remapped (`bRemapMorphTargets`), used below screen size 0.3 (gallery, thumbnails); generated by `import_base_body.py` via `UBodyAssetLibrary` (ADEditor) because the LOD reduction settings are not exposed to Python.
  - The creator camera frames the body's current size (`ACreatorCharacter::GetBodyBounds`, not the inflated render bounds) and keeps the user's view relative to it when a slider changes (`CreatorOrbit::Rescale`).
  - Underwear placeholder: a `M_BodyA_Underwear` section selected by our own geometric rule (briefs + bra band; faces pushed forward by `chest_max` count as bra). Replaced by a texture region with the toon materials.
  - Stats: LOD0 27,036 triangles (skin 25,440 / underwear 1,316 / eyes 280), LOD1 13,516, 3 sections, 53 bones, no textures yet; 159 cm.
  - **Bone naming vs. UE retargeting (resolved, M0):** UE4-mannequin style names (`pelvis`, `spine_01..03`, `neck_01`, `head`, `clavicle_l`, `upperarm_l`, `lowerarm_l`, `hand_l`, finger `_01.._03`, `thigh_l`, `calf_l`, `foot_l`, `ball_l`), root bone `Root` (UE uses `root`). Differences to UE5 Manny: 3 instead of 5 spine bones, 1 instead of 2 neck bones, no twist, IK or metacarpal bones. Retargeting UE4/UE5 mannequin animation works with an IK Retargeter (chains map by name; spine chain 3↔5), not with a shared skeleton.
  - Height as a morph target (first M0 version) moved vertices but not bones, so animated joints would pivot at the neutral positions; replaced by the bone-scale slider above (D31).
- **Proportions** (height, head size, limb length) can be done with targets or bone scaling; choose per slider in M0 based on how clothing follows.
- **Clothing follows the body (decided in M0, D17): every item carries the body slider morph targets** of the same names (`weight_min/_max`, `chest_min/_max`, ...) and is skinned to the body skeleton, so bone-scale sliders (height) and animation follow through the skin weights. Mutable merges the morphs by name into **real-time morph targets** of the generated mesh (`bEnableRealTimeMorphTargets` on CO_Character, all morphs of every mesh node), so slider drags stay morph weight changes with no rebuild (§5.3).
  - Items carry every body morph that moves the body next to them (Unreal drops morphs without deltas; e.g. hair has no `chest_*`, `hips_*`). The validator rule (`ItemRules::MissingBodyMorphs`, `UItemDefinitionValidator`, also run by the import) fails an item that lacks a body morph moving a body vertex by >= 0.1 cm within 1.5 cm of one of the item's LOD0 vertices; the exemption (a morph does not reach the item) is computed from the meshes, not listed per item.
  - **Morph transfer step (M1, D36): `Scripts/Blender/transfer_body_morphs.py`.** Input: a draft FBX (item mesh skinned to the base skeleton, no shape keys) and `ArtSource/MakeHuman/<base>/<base>.blend`; output: the item FBX with every body shape key transferred (`<mesh>.fbx`) plus `<mesh>.morphs.json` (carried morphs and their largest delta, morphs that do not reach the item, clearance check). Method (own algorithm): each item vertex is anchored to the body skin (nearest point refined along the interpolated normal, so a shell offset along the normals gets its exact counterpart) as barycentric position + signed distance d along the normal; for each key it goes to foot_k + tangential + d f(|d|) normal_k + d (1 - f) normal_0 (f = 1 up to 2 cm from the skin, 0 from 5 cm: tight clothing rotates its offset with the surface, loose parts like the ponytail translate). The delta field of each key is Laplacian-smoothed over the item's edges (4 x 0.5) because the anchor jumps between triangles in creases (without it the top's normals were off by up to 154 deg at full chest weight; with it 51 deg). The step also reports a clipping pre-check over 108 slider combinations. Hook: an item manifest with `"morphSource": "<draft>.fbx"` makes `Scripts/Editor/import_item.py` run the step (Blender 5.x found via `$env:AD_BLENDER` or the default install folder) before importing `mesh`, and the import requires every carried morph on the imported mesh; for a new slider or a new body rerun the import. The placeholders (`build_placeholder_items.py` now writes `<Name>.src.fbx` without morphs) go through the same step, so the pipeline is exercised for real.
  - M0 placeholders were built as an offset shell of body faces with each shape key re-offset along that key's normals (`Scripts/Blender/build_placeholder_items.py`); since M1 they get their morphs from the transfer step above. Item edges seal against the body: the inner layer's boundary goes 0.3 cm into the skin and the rim is flat with sharp edges, so no one can look under a raised edge (M0 bug: underwear showing as dark strips at the armpits). Real items use the transfer step above (pipeline, M1); a hand-fixed result can still replace its output.
  - Not chosen: Mutable mesh reshape (approach 1). It needs a Mutable rebuild per slider change, so a slider drag can't be same-frame (§5.3), and the body morphs would have to become build-time Mutable morphs too.
- **Body hiding (M0):** each body region is a mesh `BodyA/Regions/SK_BodyA_Hide_<region>` with the body's skin faces under the region at the body's exact vertex positions (Mutable's Remove Mesh matches vertices by position, tolerance 1e-5 x the region's size). Body sections in `HideableBodySlots` (skin) get the tag `AD_BodyHideable`; each item with `HidesBodyRegions` gets a Remove Mesh modifier per region on that tag. Underwear and eyes are separate sections and never hidden (FR-125). Regions keep a **3 cm margin** to the item's edge, measured in the basis and every shape key (at a raised edge, e.g. armholes in the concave armpit, a removed face shows as a hole at grazing angles). Region `torso` (454 skin faces) removes 736 of the body's 25,440 skin triangles under `top_tank_01`. Only LOD0 matches exactly (the reduced LOD1 has moved vertices, so fewer faces are removed there). The leader-pose fallback hides nothing.
- **Morph normals (M0 check, test `AttiresDesire.Editor.MorphNormals`):** imported morph normals are recomputed from the shapes (Interchange default) and match the morphed surface at full weight (body ≤ 18°, top ≤ 62°). The GPU blends normals linearly, so where a morph rotates normals strongly the in-between normal is off: under the breast `chest_max` at weight 0.5 (slider 0.75) is up to 50° off on the body and 87° on the top. The very dark breast underside at chest 1 is not a normal error: the surface faces down and back, away from the key light (no GI). **Fixed in M1 (task 3b, two-stage chest, see above; approved by the developer 2026-12-12):** the half-way morph `chest_max_half`, carried by every item the chest reaches (the transfer step and the validator rule require both stages).
- Slider ranges are limited to what all catalog items can follow. Clipping check (M0): the render test `AttiresDesire.Render.Creator` renders the outfit at every slider extreme and combination (10 poses x 4 views, both backends) into `Saved/Screenshots/ClippingCheck/` for review; a per-item `L_ClippingCheck` utility comes with the item pipeline (M1).

### 5.3 Change → action table (FR-003)

| Change | Action | Target latency |
|---|---|---|
| Color (skin, hair, iris, item region) | Set material parameters (`Region0..2Color`, §6.1 Tinting) on the generated / toon material instances | same frame (M1: `ApplyCharacterData` with colors + sliders changed: avg 0.049 ms, p95 0.057 ms game thread, including read-back and diff) |
| Body / face slider | Set morph target weights directly while dragging; no Mutable commit on release, because items carry the slider morphs as real-time morph targets (D17). M0: 0.002 ms per slider change (p95, game thread), drag judged instant by the developer | same frame while dragging, ≤ 150 ms on release |
| Make-up / face detail | Update decal layer parameters (mask texture, color, opacity) | ≤ 1 frame (parameters) / ≤ 100 ms (layer change) |
| Item swap (loaded) | Change Mutable parameter → async rebuild | ≤ 250 ms (M0: avg 34 ms, p95 51 ms) |
| Item swap (not loaded) | Async load (`FStreamableManager`) + rebuild, spinner on tile | ≤ 500 ms on SSD (M0: ≤ 46 ms) |
| Base body change (M5) | Full rebuild | ≤ 2 s |

Mutable rebuilds run asynchronously; the previous result stays visible until the new one is ready, so the UI never freezes.

M0 measurement (D18; render test `AttiresDesire.Render.Creator`, RTX 5080 dev machine, editor build, real RHI, 40 swaps per backend, body + hair + top, wall time from request until the new mesh is set):

| | Mutable | Leader pose (fallback) |
|---|---|---|
| Hair swap (loaded) | avg 33.8, p95 51.2 ms | avg 0.1, p95 0.2 ms |
| Top on (loaded) / off | avg 34.3, p95 41.2 / avg 28.8 ms | avg 0.2 / 0.0 ms |
| First use of an item (cold) | 30-46 ms | 0.2-36 ms (async load) |
| Slider drag | morph weights, same frame (no rebuild) | morph weights, same frame |
| Character (hair + top), LOD0 | 32,848 triangles, 5 sections, 1 component | 33,584 triangles (no body hiding), 5 sections, 3 components |

M1 re-measure with the region masks and color regions (task 3; render test, 40 swaps, headless-equivalent dev machine): Mutable hair swap avg 30.0 / p95 48.1 ms, top on avg 33.2 / p95 35.4 ms, top off avg 27.0 / p95 39.0 ms; `perf.ps1` (97 swaps) avg 36.7 / p95 54.2 ms, +0.36 MB per swap, frame 2.76 ms avg (p95 3.21), GPU 1.96 ms avg at baseline: no change from M0 (the masks add 0.2 MB of textures and one texture sample per tinted pixel).

M1 task 3b re-measure with 9 body morphs (5 sliders; `perf.ps1`, 97 swaps): swap avg 40.8 / p95 49.4 ms, +0.54 MB per swap, frame 2.63 ms avg (GPU 2.08 ms), slider sweeps 2.63 ms, character with hair + top 28,904 LOD0 triangles (render test: 32,852 with the second hair/top combination), 4-5 sections, 53 bones, 0.2 MB textures; morph targets in memory 18 (9 per mesh) with no change in the other object counts.

Mutable swaps take 2-3 frames. With real-time morph targets the body sliders don't touch Mutable at all, so the "commit to Mutable on release" step is not needed.

### 5.4 Item catalog (NFR-061)

```cpp
UCLASS()
class ADCHARACTER_API UItemDefinition : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly) FName ItemId;                 // e.g. top_hoodie_01 (stable, never reused)
    UPROPERTY(EditDefaultsOnly) EItemSlot Slot;               // Top, Bottom, FullBody, Outerwear, Legwear, Shoes, Hair, Accessory, Eyes, Brows, Mouth,
                                                              // Lipstick, Blush, Eyeshadow, Eyeliner, FaceDetail, Pose
    UPROPERTY(EditDefaultsOnly) EAccessorySlot AccessorySlot; // for accessories
    UPROPERTY(EditDefaultsOnly) TArray<FName> CompatibleBases;// FR-031
    UPROPERTY(EditDefaultsOnly) TSoftObjectPtr<USkeletalMesh> Mesh;    // skinned to the base skeleton, with the body slider morphs (§5.2)
    UPROPERTY(EditDefaultsOnly) TSoftObjectPtr<UTexture2D> Thumbnail;
    UPROPERTY(EditDefaultsOnly) TArray<FColorRegion> ColorRegions;     // name + default color (1–3)
    UPROPERTY(EditDefaultsOnly) TArray<FName> HidesBodyRegions;
    UPROPERTY(EditDefaultsOnly) TArray<FName> Tags;
    UPROPERTY(EditDefaultsOnly) FAssetLicense License;        // FR-133–FR-135, §10.3
    UPROPERTY(EditDefaultsOnly) FItemStats Stats;             // measured by the import script: LOD0 triangles, sections, bones, LODs, texture KB
    UPROPERTY(EditDefaultsOnly) bool bSlotFallback = false;   // the slot's fallback item (§4.1a), at most one per slot
    UPROPERTY(EditDefaultsOnly) bool bRetired = false;
    UPROPERTY(EditDefaultsOnly) FName ReplacedBy;
};
```

- **Mutable mapping:** `CO_Character` is generated from all item definitions by `UCharacterObjectBuilder` (ADEditor, `Scripts/Editor/build_character_object.py`, D32): slot -> object group (parameter name = slot in lower camel case, as in CharacterData, e.g. `hair`, `fullBody`), `ItemId` -> option. A slot with a default item is "one", otherwise "one or none" (empty option `None`). Adding or changing an item = import + rerun the build script; no hand-edited graph.
- M0 implements `UItemDefinition` (ADCharacter) with the fields above plus `FAssetLicense` and `FColorRegion`; the license validator checks item records too. `ACreatorCharacter::Items` stands in for the catalog until M1.
- Items are discovered through the **Asset Manager** (primary asset type `Item`, scanned in `/Game/AttiresDesire/Items`, cook rule AlwaysCook, `[/Script/Engine.AssetManagerSettings]` in `DefaultGame.ini`). `UItemCatalog::LoadAsync` loads all definitions with `LoadPrimaryAssets` (meshes stay soft references) and builds an `FItemCatalog`.
- **M1 implementation (ADCharacter):** `FItemCatalog` is plain data built from `FCatalogItem` (a copy of the definition's catalog fields): `Find`, `ItemsInSlot`, `GetFallback`, `Resolve(slot, id, base)` (retired → `ReplacedBy` chain, loop safe → slot fallback → empty), `Validate(FCharacterData)` (the catalog rules of §4.1) and `ApplyFallbacks(FCharacterData)` (the loading rule of §4.1a: unknown / retired / misfit ids are substituted, colors are fitted to the replacement's regions, duplicates created by that are dropped). `catalogVersion` comes from `[AttiresDesire.Catalog] Version` in `DefaultGame.ini` (`YYYY.MM.DD-N`, bumped by hand with every change of the item set).
- Each slot has one **fallback item** (`bSlotFallback` on the item, at most one per slot, never retired) used for retired-without-replacement, unknown and misfit IDs (§4.1a). Required slots (`hair`, `eyes`, `brows`, `mouth`, `pose`: CharacterData always fills them) must have one as soon as they have items; slots that may be empty (`null` in the JSON) fall back to empty.
- **Region masks (M1):** every placeholder item has a mask (`ArtSource/Placeholders/<item>/T_<Name>_M.png`, 512 x 512, baked into the item's UVs by `Scripts/Blender/bake_placeholder_masks.py` from simple geometric rules): hair items R = `color`, G = `highlight` (55-72 % of the height); `top_tank_01` R = `main`, G = `trim` (hem and top edge). The catalog entries of these items therefore have 2 color regions (`catalogVersion` 2026.12.14-2). The base body's eyes have `T_BodyA_Eyes_M` (R = left iris, G = right iris, 256 x 256, faces that look forward within 40 degrees; the sclera stays black = `Color`).
- **ItemId ledger:** `Schema/item-ids.json` lists every ItemId ever released (append-only, written by `import_item.py`). The validators fail when a ledger id is no longer in the catalog (deleted, NFR-031) and warn about ids that are not in the ledger yet.
- `ADEditor` exports `ItemCatalog.json` and `Credits.json` (`UnrealEditor-Cmd.exe <uproject> -run=ItemCatalogExport [-Out=<dir>]`, `Scripts/export_catalog.ps1`; default `Build/Catalog/`; fails on catalog rule violations). The catalog file is uploaded to the backend for server-side validation (§9.3), the credits file feeds the **Credits** screen (FR-134). Formats are documented in `ADEditor/Public/ItemCatalogExport.h` (format 1): `ItemCatalog.json` = `format`, `catalogVersion`, `slots{<slot>: required, fallback}`, `items[]` (`id, slot, accessorySlot, bases, colorRegionCount, colorRegions[{name, default}], retired, replacedBy, fallback, tags, triangles`, sorted by slot then id), `retired{id: replacedBy}`; `Credits.json` = `format`, `catalogVersion`, `entries[]` (`itemId, slot, source, author, license, attribution, originUrl, attributionRequired`). No timestamps, so the files are diffable. `package.ps1` (not written yet) runs the same commandlet.

### 5.5 Thumbnails (FR-062)
- `L_Thumbnail` sub-level (or an off-screen stage) with fixed camera, neutral pose and lighting; `USceneCaptureComponent2D` renders to a 512×768 render target with alpha.
- Encoded as PNG via `IImageWrapper` (≤ 400 KB; JPEG fallback without alpha if larger). Same limits are enforced server-side (NFR-042).
- The player's view is not affected.

---

## 6. Rendering and the "realistic-anime" look (NFR-010)

### 6.1 Approach (decided in M0: D16)
**Chosen (D16, 2026-12-12): toon shading A (material functions, MPC light direction) + inverted-hull outline + TSR anti-aliasing.** This is the default of the creator stage and the game (`FLookVariant::Default()`). The comparison below documents how it was chosen; the other variants stay as development-only console commands (`ad.Look.*`), not player options. Two candidates were prototyped in M0 on the same character:

| | A: Toon material functions (chosen) | B: Post-process cel shading |
|---|---|---|
| How | Character materials compute a toon ramp from light direction (Material Parameter Collection), plus rim light and highlights; scene lit simply | Default lit materials, a post-process material quantizes lighting on pixels marked via Custom Depth/Stencil |
| Pros | Full control per material (skin, hair, eyes), stable look | Fewer custom materials |
| Cons | Lighting must be fed via MPC; shadows need care | Less control, artifacts with complex lighting |

Common to both:
- **Outlines**: inverted-hull outline as overlay material of the character meshes (width in screen space, default 1.5 px at 1080p, thinner on Low); post-process edge detection on Custom Depth was the alternative (D16). Inverted hull roughly doubles the character's draw calls (§7.3).
- **Anti-aliasing**: TSR (D16). TAA, FXAA and forward shading + MSAA were compared; temporal AA can smear or shimmer thin outlines and hard toon edges, so every new outline or ramp setting is checked with a slow orbit.
- **Face shadows**: SDF face shadow texture (light direction → smooth anime face shadow), High preset.
- **Hair**: anisotropic "angel ring" highlight + highlight color mask.
- **Eyes**: layered (sclera, tinted iris, pupil, highlight that follows the camera slightly). Budget extra time; the eyes carry the anime look.
- **Tinting**: textures are neutral/grayscale with RGB region masks; material parameters set the colors (one material per item, any color). **M1 convention** (`M_Placeholder`, `M_PlaceholderMasked`, `M_ToonA`, `M_ToonA_Masked`, all with the same parameters; built by `Scripts/Editor/placeholder_material.py` `add_region_tint`, run through `setup_region_materials.py` and `create_toon_materials.py`):
  - `RegionMask` (texture, linear, TC_Masks): R = region 0, G = region 1, B = region 2; default `T_RegionMask_Default` (all red, so a material without a mask is one region). Where all channels are 0 the material's own `Color` shows (e.g. the sclera).
  - `Region0Color`..`Region2Color` (vector, linear rgb, alpha 1 = set, default alpha 0 = the material's own `Color`): `tint = Color; tint = lerp(tint, RegionNColor, mask.channelN * alpha)`; then `tint * BaseColorTexture` as before. Colors come from CharacterData as sRGB `#RRGGBB` and are converted exactly (`FLinearColor::FromSRGBColor`) by `CharacterColors::ParseSrgb`.
  - `ColorGroup` (scalar on the material instance) says which part of CharacterData colors the material: 1 skin (`skin.tone`), 2 eyes (region 0 = `irisLeft`, region 1 = `irisRight`), 3 brows (`face.brows.color`), 4 hair (region 0 = `hair.color`, region 1 = `hair.highlight`), 16 + `EItemSlot` for outfit slots (regions = the item's `colors`), 64 + `EAccessorySlot` for accessories; 0 = never tinted (underwear, FR-125). `CharacterColors::GroupForSlot` is the one definition; Python gets it through `UItemImportLibrary::ColorGroupForItem / ColorGroupForBodyPart`, `import_item.py` sets it on `MI_<Name>` together with `RegionMask`. A material is found by its group, not by item id (no `if (ItemId == ...)`).
  - The assembler's materials are rewritten, never rebuilt: `CharacterColors::Apply` writes the stored colors into the current materials of all mesh components after every mesh or look change (`OnMeshChanged`, `UCreatorLookSubsystem::OnMaterialsChanged`). The toon instances copy group, mask and region colors from their source (`ToonMaterials::MakeToonInstance`).
  - Test materials: `AttiresDesire.Character.ColorMaterials` checks every item's material (group = the slot's group, own mask, 1-3 regions) and the body's skin / eyes / underwear.
- **Skin**: neutral base × skin tone parameter, warm shade color.

**M0 comparison (decided: D16).** All variants stay switchable at runtime in play, as development tools only (not player options; no UI)
(`UCreatorLookSubsystem`, ADGame; assets from `Scripts/Editor/create_toon_materials.py` in `Materials/Toon/`, `DA_ToonLook`
on the creator character):

| Console | Variant | Implementation |
|---|---|---|
| `ad.Look.Shading lit` | reference | placeholder materials (`M_Placeholder`, default lit) |
| `ad.Look.Shading a` | A | per-section dynamic instances of `M_ToonA` (unlit; `Color × BaseColorTexture`, N·L ramp from `MPC_Toon` LightDirection with ShadeThreshold / ShadeSoftness / ShadeTint, ambient, fresnel rim). The key light's direction and color are copied into `MPC_Toon` at play start (`ad.Look.Light`); unlit materials receive no shadows. Masked sources use `M_ToonA_Masked`. |
| `ad.Look.Shading b` | B | original materials; the character renders custom depth with stencil 1 (`r.CustomDepth=3`); `PP_ToonCel` (before tonemapping) divides scene color by the diffuse color to get the lighting, quantizes it at CelThreshold into lit / shade (CelShadeLevel × ShadeTint). Deferred shading only (needs the GBuffer). |
| `ad.Look.Outline hull` | inverted hull | `M_ToonOutline` as the mesh components' **overlay material**: two-sided, masked to back faces, pushed out along the vertex normal by `OutlineWidth` px at 1080p. One extra draw per section (+42 draw calls in the bench). |
| `ad.Look.Outline post` | post-process | `PP_ToonOutline`: custom-depth jumps (silhouette, overlaps) plus world-normal creases between character pixels, width in px. Needs custom depth. |
| `ad.Look.AA tsr\|taa\|fxaa\|none` | AA | `r.AntiAliasingMethod`. |
| `ad.Look.AA msaa` | forward + MSAA | only if the renderer runs forward shading, which is read-only at runtime: `Scripts/play.ps1 -Forward` / `perf.ps1 -Forward` start with `r.ForwardShading=True`. B and the post outline's crease detection need deferred shading. |

`ad.Look.OutlineWidth <px>` sets the width (default 1.5 px, × `ad.Look.OutlineScale` from the quality preset);
`ad.Look.Bench` cycles the variants, measures and writes side-by-side sheets (front, side, face, look-test face) plus
a table to `Saved/Look/`. `ad.LookTest on|off` spawns the anime-face look-test model (Seed-san, §13). Measured on the
RTX 5080 dev machine, 1920×1080, scalability 3, deferred, body + short hair (`perf.ps1 -LookBench`, 2026-12-01; the GPU
time includes the stage, ~2 ms in total, so differences are small on this machine):

| Variant | GPU ms avg (p95) | Draw calls |
|---|---|---|
| lit, no outline, TSR | 2.03 (2.30) | 116 |
| A, no outline, TSR | 2.00 (2.15) | 116 |
| B, no outline, TSR | 2.04 (2.19) | 136 |
| A + hull, TSR | 2.00 (2.15) | 158 |
| A + post outline, TSR | 1.98 (2.01) | 130 |
| A + hull, TAA | 1.04 (1.04) | 154 |
| A + hull, FXAA | 1.02 (1.02) | 155 |
| A + hull, forward + MSAA ×4 | 0.79 (0.93) | 143 |

**D16 default = the "A + hull, TSR" row: 2.00 ms avg GPU, 158 draw calls.** With the look as the default, `perf.ps1` (2026-12-12, look variant `toonA_hull_tsr`) measures frame 2.65 ms avg (p95 3.30), GPU 2.09 ms (p95 2.32) at baseline; PASS. TSR costs ~1 ms of the ~2 ms at 1080p here; the shading and outline variants differ by < 0.1 ms. Target hardware (D25,
M4) will show larger differences. Forward shading (`perf.ps1 -Forward -LookBench`) is cheaper on this stage overall:
lit 0.80, A 0.76, A + hull with MSAA 0.79 / TSR 1.73 / TAA 0.74 / FXAA 0.69 ms. In forward, B and the post outline don't
work (no GBuffer); `ad.Look` falls back to A / inverted hull with a warning and the bench skips them.

### 6.2 Scene setup
- The creator stage is a small, controlled scene: key directional light, fill, rim, simple backdrop. **Lumen off** (not needed for toon lighting), **Nanite off for skeletal meshes**, anti-aliasing TSR (D16), subtle bloom, color grading LUT.
- Shadows: Virtual Shadow Maps (UE5 default) vs. classic shadow maps. Classic maps are likely cheaper on minimum hardware and enough for one character. Not compared in M0; decide with the M1 quality presets [verify in M1].
- Background/lighting presets (FR-008) are data assets swapping lights + backdrop.

### 6.3 Quality presets (NFR-012)
Mapped onto Unreal scalability groups (`Config/DefaultScalability.ini`) plus project settings:

| | Low | Medium | High |
|---|---|---|---|
| Resolution scale | 75 % + TSR upscaling | 100 % | 100 % |
| Textures | 1K | 2K | 2K |
| Shadows | 1 dynamic, low res | soft, medium | soft, high |
| Outlines (inverted hull, D16) | thin | yes | yes |
| Outline width (`ad.Look.OutlineScale`, Config/DefaultScalability.ini via `sg.PostProcessQuality`) | × 0.7 | × 0.85 | × 1.0 |
| Toon shading (D16) | A, same on all presets | A | A |
| Anti-aliasing (D16) | TSR with upscaling (75 % screen percentage) | TSR | TSR |
| Custom depth + stencil (B, post outline) | off (the default look needs none; dev variants enable it on demand) | off | off |
| Hair / cloth physics | off | on | on |
| SDF face shadows | off | on | on |
| Post-processing | minimal | bloom + LUT | bloom + LUT |

Auto-detect on first start via `UGameUserSettings::RunHardwareBenchmark()`, then lowered if average fps < 50 for 10 s.
Mapping of our presets onto engine scalability levels: Low = 0, Medium = 2, High = 3 (`perf.ps1` measures "High" at level 3).

### 6.4 Rendering rules
- Frame rate cap configurable (60 / 120 / unlimited), menu screens capped at 60.
- No per-frame allocations or Blueprint Tick for character logic; character updates are event-driven.
- Async loading for all item assets; no synchronous loads in gameplay code.
- **Character materials need the usage flags `SkeletalMesh` and `MorphTargets` set in their base material asset.** The editor adds missing flags on the fly only for saved meshes; Mutable's generated (transient) meshes then render with the default material ("Material with missing usage flag was applied to skeletal mesh /Engine/Transient..."). Engine materials (e.g. `BasicShapeMaterial`) can't carry them, so placeholders are instances of `/Game/AttiresDesire/Materials/M_Placeholder` (`Scripts/Editor/placeholder_material.py`); the toon materials (D16) set them too. Test: `AttiresDesire.Editor.CharacterMaterials` (body and item meshes) and the Mutable assembler test (generated mesh).

---

## 7. Performance budgets

### 7.1 Target hardware (NFR-001)
- **Recommended**: GTX 1660 Super / RTX 2060 class, 6-core CPU, 16 GB RAM, SSD → **60 fps at 1080p, High**.
- **Minimum**: GTX 1060 6 GB, 4-core CPU, 8 GB RAM → **30 fps at 1080p, Low**.
- Dev machine (RTX 5080) is far above target. **Until M4 it is the fps reference** (D25): 60 fps at 1080p High on it is the bar for M0–M3. Because it hides almost any cost, the per-character budgets (§7.3) and GPU / game-thread ms are measured and reported from M0 on. Recommended and minimum hardware are tested before the closed beta (M4 exit).

### 7.2 Frame budget
16.6 ms at 60 fps: ≤ 10 ms GPU, ≤ 6 ms game thread on recommended hardware (creator stage, one character).

### 7.3 Per-character budget (NFR-005)

| Metric | Budget |
|---|---|
| Triangles LOD0 | ≤ 100 k (incl. hair) |
| Mesh sections after merge | ≤ 12 |
| Draw calls (base pass, incl. outlines) | ≤ 24 |
| Bones | ≤ 160 (body + face + hair/cloth chains) |
| Texture memory | ≤ 400 MB (High), ≤ 150 MB (Low) |
| LODs | LOD0, LOD1 (50 %) for detail view / gallery preview |

### 7.4 Per-item triangle budgets

| Slot | Triangles |
|---|---|
| Base body + head | ≤ 30 k |
| Hair | ≤ 20 k |
| Top / outerwear / full body | ≤ 15 k |
| Bottom | ≤ 10 k |
| Shoes (pair) | ≤ 6 k |
| Legwear | ≤ 4 k |
| Accessory | ≤ 4 k |

Per item (M1 allotments of the §7.3 character budgets, `ItemBudgets` in ADCharacter; decided by Claude 2026-12-14, to be reviewed by the developer): mesh sections ≤ 2 (legwear and accessories ≤ 1), bones ≤ 160 and all in the base skeleton, texture memory (all mips of the textures used by the item's materials) ≤ 32 MB (hair, top, outerwear, full body, bottom), 16 MB (shoes), 8 MB (legwear, accessories); LOD0 and LOD1 are required. Slots without meshes (eyes, brows, mouth, make-up, face details, poses) have no mesh budget: a mesh there is an error until the spec gives it one.

The editor validator (§10.4) rejects items over budget. The per-item budgets can add up to more than the 100 k character budget (e.g. full outfit + 8 accessories), because body hiding removes covered body triangles and few characters use every slot. `perf.ps1` therefore also loads a **worst-case character** (heaviest item per slot + max accessories); if it exceeds §7.3, the per-item budgets get lowered.

### 7.5 Other budgets
- Install size ≤ 6 GB (MVP).
- Cold start to main menu ≤ 10 s, main menu to usable creator ≤ 5 s on SSD (NFR-002).
- Gallery: thumbnails only, max 2 live 3D characters on screen (detail view) (NFR-004).
- Memory stable after 100 item swaps (NFR-006): checked by an automation test (generated object counts + process memory with the shipped allocator, see §7.6) and by `perf.ps1`.

### 7.6 Measuring
- In-game stats overlay (`ACreatorHUD`; `-debugstats`, F3 or `ad.StatsOverlay 1`): fps, `stat unit` values (frame, game, draw, RHI, GPU ms, same smoothing as `stat unit`), resolution, quality level, and character stats (`FCharacterStats` in `ADCharacter`: LOD0 triangles, sections, bones, texture memory, the LOD currently rendered and its triangles) against the §7.3 budgets (`CharacterBudget` constants, shown red when exceeded). Draw calls are not counted by the overlay; sections approximate base-pass draws without outlines.
- Item swap latency: `ad.ItemBench [swaps]` in play (min/avg/p95/max per slot, cold vs. loaded) and the render test `AttiresDesire.Render.Creator`.
- `L_PerfTest` map + `Scripts/perf.ps1`: runs a scripted sequence (load, 100 swaps, slider sweeps), records with CSV profiler, fails if budgets are exceeded. Run before every milestone exit.
  - **M0 implementation:** `L_PerfTest` = copy of the stage + `APerfTestDirector` (built by `create_creator_stage.py`), active only with `-perftest`. `perf.ps1` starts the uncooked game (`-game`, 1920×1080 windowed, vsync off, scalability 3); the director waits for the character and the shader compiler, then records with `csvprofile`: 600 baseline frames, 100 item swaps (memory before/after, each taken once the object counts stayed unchanged for 60 ticks with GC + allocator trim: Mutable releases old generated meshes over several ticks, so a snapshot right after the last swap varied by 0-2 meshes, ~80 MB each; `FMemorySnapshot::CaptureSettled`), a 0→1→0 sweep of every body slider, optionally `ad.Look.Bench` (`-LookBench`, with the look-test model). Checks: §7.3 budgets (triangles, sections, bones, texture memory, LODs), average frame ≤ 16.7 ms per phase (D25 reference), loaded swap p95 ≤ 250 ms, no failed swaps, memory growth ≤ 64 MB over the swaps (NFR-006). Output: `Saved/Perf/perf_result.md` + `.json`, CSV in `Saved/Profiling/CSV/`; exit code 0 / 1. Options: `-Forward`, `-Llm` (LLM tags into a CSV), `-Backend LeaderPose`.
  - **M0 result (2026-12-12, RTX 5080): PASS.** Frame 2.9 ms avg (GPU 2.1 ms), swaps p95 56 ms, budgets met, memory +60 MB over 100 Mutable swaps (+0.6 MB/swap; leader pose -3 MB), generated meshes/textures/morph targets/material instances unchanged. The earlier FAIL (2026-12-01, ~39 MB per swap, +3.9 GB, also after GC) was the **editor binary's allocator, not a leak**: `UnrealEditor.exe -game` uses mimalloc (UE default for editor builds), which keeps Mutable's large temporary buffers (LLM: all of it `FMallocUnused`, live tags flat). Same run with `-ansimalloc` +106 MB, `-binnedmalloc2` +79 MB, `-binnedmalloc3` +59 MB, `-mimalloc` +3936 MB. The cooked Development game (Binned3, `Saved/Cook`, built with `RunUAT BuildCookRun ... -pak -iostore`) measures +27 MB (+0.27 MB/swap), swaps p95 22 ms, frame 3.1 ms. Therefore `perf.ps1` and the headless `test.ps1` pass `-binnedmalloc3` (the shipped allocator; `perf.ps1 -EditorAllocator` restores mimalloc and fails by design). `FMemorySnapshot` (ADCharacter) counts the generated UObjects next to the process memory, so a leak of generated resources is caught in every allocator; test `AttiresDesire.Character.Assembler` "does not leak over 100 item swaps" asserts both. Editor sessions with many swaps still show growing memory under mimalloc; restart the editor or use `-binnedmalloc3`.
- Unreal Insights for deeper analysis.

---

## 8. UI (`ADUI`)

### 8.1 Screens

| Screen | Content | Auth |
|---|---|---|
| Main menu | Story of the Week, active stories, Free mode, Gallery, Suggested stories, Profile, Settings | – |
| Creator | Viewport + category panel, story prompt card (story mode), undo/redo, camera presets, randomize, save, publish | publish: yes |
| Story list | Active + archived stories with entry counts and preview thumbnails | – |
| Story gallery | Thumbnail grid, sort New / Top, tab Leaderboard (week / all time) | – |
| Character detail | Live 3D view, title, creator, description, like, comments, share code, report | like/comment: yes |
| Suggested stories | Approved submissions, upvote, submit form | yes |
| Profile | User's characters, total likes | – |
| Login | Email + 6-digit code, OAuth button | – |
| Settings | Graphics (quality preset, resolution, fps cap), language, account (username, delete account, export data), legal (privacy, terms, Impressum), credits | partly |
| Moderator panel | Report queue, submission queue, actions (role `mod`/`admin` only) | mod |

### 8.2 Creator layout
- Viewport left (~65 %), category tabs + panel right. Story prompt as a collapsible card. Camera preset buttons and undo/redo overlaid on the viewport.
- Categories: Body · Skin · Face · Eyes · Hair · Outfit · Accessories · Make-up · Pose.
- **M1 implementation of the shell (task 5a, D39; decided by Claude, to be reviewed by the developer):**
  - `UCreatorScreen` (ADUI): left 65 % is the 3D view (not hit-testable, so the camera keeps the mouse there), right 35 % is `UADPanelFrame` with `UADCategoryTabs` and the open panel. Over the view: camera preset buttons Full / Upper / Face (bottom left) and an empty `UHorizontalBox` slot for undo / redo (top right, task 6). The character is centered in the full viewport, not in the left 65 %; tight framings (face, upper) reach under the panel's left edge (open point: a view-center offset in the camera rig).
  - **Tabs:** all nine categories are shown, in spec order. A tab is **enabled when the character has content for it** (`UCreatorViewModel::GetCategories`, data-driven): body = `DT_BodySliders` has rows; a category with item slots (hair: Hair; outfit: Top / Bottom / FullBody / Outerwear / Legwear / Shoes; face: Brows / Mouth / FaceDetail; eyes: Eyes; accessories; make-up: four layers; pose) = at least one non-retired item in the catalog for those slots; skin and eyes are also enabled by their intrinsic CharacterData colors (skin tone, iris color; FR-022, FR-023). In M1 that enables body, skin, eyes, hair, outfit and disables face, accessories, make-up, pose (dimmed, cannot be opened). Chosen over hiding them so the layout stays stable and shows what is coming; a disabled tab becomes enabled by adding catalog items, no code change.
  - **Body panel:** one `UADSlider` row per `DT_BodySliders` row in table order (label = the row's `DisplayName` text, value 0-100, reset button = row default). Dragging applies every value change through `UCreatorViewModel::SetBodySlider` -> `ApplyCharacterData` in the same frame (morph weights / bone scale, no Mutable rebuild, asserted by `GetUpdateCount`); a drag is one edit step. Other panels are a text placeholder until task 5b.
  - **Region <-> tab:** `OnRegionSelected(Region, Category, SubSection)` opens the category (and sub-section) if it is enabled (the camera is already focused by the controller); a region of a disabled category still focuses the camera and leaves the open tab. Selecting a tab focuses the camera on the region of that category **iff exactly one `DT_BodyRegions` row has the category and no sub-section** (face, hair); otherwise (body: torso / arms / legs; outfit; skin; eyes) the whole body is the subject, so a focused camera returns to the full view and nothing is focused if the camera was not. Back / Escape / Backspace / gamepad B (`ClearSelection`) clears the region and returns to the full view but **keeps the open tab**; the player usually keeps editing what they were editing.
  - **Cost (`perf.ps1`, RTX 5080, 1080p, creator screen open vs. `-nocreatorui`):** baseline frame 2.94 vs 2.91 ms, game thread 1.25 vs 1.05 ms, GPU 2.00 vs 1.99 ms; slider sweeps frame 2.91 vs 2.89 ms, GPU 2.02 vs 2.00 ms. The UI adds about 0.2 ms of game-thread time (Slate / UMG ticking) and no measurable GPU time; budgets unchanged.
  - **Input:** the side panel swallows mouse button, move and wheel events; preset buttons and the panel also count as "pointer over the UI" for `ACreatorPlayerController` through `CreatorUiHooks::IsCameraInputBlocked` (orbit / pan / zoom / click-select / hover pick ignore the mouse there; a slider drag blocks until released); the view area is `SelfHitTestInvisible`. Tab switching: **PageUp / PageDown** and gamepad **X / Y** (CommonUI actions, they consume the keys); chosen because the stage controller uses A/D/W/S/Q/E/1/2/3, arrows, `[ ]`, Tab, Enter, Esc, Backspace, F3, F6 and, on the gamepad, sticks, triggers, D-pad, shoulders (region cycling, FR-011), A and B, and none of PageUp / PageDown / X / Y is an engine debug key. With the gamepad the open tab takes UI focus (D-pad / stick navigation, A to click); with mouse and keyboard the UI takes no focus so camera keys keep working.

### 8.2a Click-to-edit (FR-010–FR-012)
- **Region table** `DT_BodyRegions` (data, not code): `RegionId` (e.g. `face`, `hair`, `torso`, `arms`, `legs`, `feet`), the physics-asset bodies / bones that belong to it, the category (and sub-section) to open, camera framing (focus bone + framing as a fraction of body height, so it follows the height slider), and for FR-012 the drag axes → slider IDs.
- **Picking**: on hover/click, a line trace from the cursor against the character's physics asset on a dedicated trace channel (`CreatorPick`) returns the hit bone → region. This works the same for the base body and for clothing, because everything shares the base skeleton. No per-frame allocation; trace only when the cursor moves [verify in M1: physics asset traces on the Mutable-generated mesh].
- **Hover highlight**: custom-depth stencil per region (or a region-mask parameter on the toon materials) + a soft outline/tint post-process. Must stay within the frame budget (§7.2) and is part of the quality preset table only if it adds a pass.
- **M1 implementation (D37):** `DT_BodyRegions` (`FBodyRegionRow`, `ADGame/BodyRegions.h`, built by `Scripts/Editor/setup_body_regions.py`) has the rows `face`, `hair`, `torso`, `arms`, `legs`, `feet` (table order = cycling order). Each row: physics bodies, optional pick zones (boxes in the reference-pose space, used to split the head body between face and hair) with a priority, item slots (`hair` -> hair, `top` -> torso, `bottom` -> legs, `shoes` -> feet, eyes/brows/mouth/make-up -> face) with `bRequiresItem` (hair can only be picked while hair is worn), category + sub-section, camera framing (`FCreatorCameraPresetSpec`: focus height, framed height and elevation as fractions of the body height, optional yaw) and the highlight capsules. Picking is `ACreatorCharacter::PickRegion`: one line trace on the `CreatorPick` channel (`ECC_GameTraceChannel1`, `Config/DefaultEngine.ini`) against the body component's physics asset only (the body blocks the channel, everything else ignores it). The physics asset of SK_BodyA has 21 hand-placed picking bodies (capsules per bone, a sphere on the head, `BuildPickPhysicsAsset`) that follow the bones, also the height slider's bone scale; the shapes keep their size (about +-12 % at the height extremes, radii are generous). Mutable's generated mesh gets the base body's physics asset set on the component after every mesh change (tested: picking works on the Mutable mesh at all slider extremes). The hover trace runs only when the cursor (or the camera) moved, from `ACreatorPlayerController::PlayerTick`.
- **Controller (M1):** LMB press picks and starts a click; release within `ClickThresholdPixels` (5 px, `CreatorClick::FTracker`) of the press, cursor path included, selects the pressed region, a click on the background clears the selection, a longer path is a drag (orbit/pan exactly as before, no highlight while any mouse button is down). `SelectRegion` moves the camera with `ACreatorCameraRig::FocusRegion` (same 0.35 s blend, orbit limits and floor clamp as the presets, current yaw kept unless the row sets one) and broadcasts `OnRegionSelected(RegionId, Category, SubSection)`; `ClearSelection` (Escape, Backspace, gamepad B, click on the background) animates back to the **full** view and broadcasts `OnSelectionCleared`. Cycling: `]` / Tab / right shoulder = next, `[` / left shoulder = previous (skipping regions that aren't available, e.g. hair without hair; the highlight shows the cycled region), Enter / gamepad A selects it.
- **Hover highlight (M1):** no extra pass, no stencil, no extra draw. `UCreatorLookSubsystem::SetHighlight` writes up to six capsules (world position + radius, from the region's bones, scaled with the height slider; refreshed after each bone update while a region is highlighted) and a tint into `MPC_Toon`; `M_ToonA` / `M_ToonA_Masked` brighten and warm the surface inside the capsules (`HighlightGroup` limits it to a `ColorGroup`, hair uses the hair group). While it is off the shader costs one uniform branch. Works with toon A + hull + TSR (D16); the lit / post-process look variants of the dev tools have no highlight. Not part of the quality preset table because it adds no pass.
- **Flow**: `UCreatorViewModel` owns the selected region; picking lives in `ADGame` (controller), the panel switch in `ADUI`. Clicking a region is not an undo step (camera/selection only).
- **Input**: LMB click (press + release without drag beyond a few pixels) selects; LMB drag still orbits. Gamepad/keyboard cycle regions (FR-011).
- Shared widgets (C++ only, D38): `UADSlider` (value field + reset), `UADColorPicker` (swatches + HSV + recent), `UADItemGrid` (virtualized `UListView`/`UTileView`, async thumbnails, keyboard/gamepad navigation), `UADCategoryTabs`.
- Gamepad support through CommonUI input routing (Should).

### 8.3 State
- `UCreatorViewModel` (C++, `UObject`) owns the current `FCharacterData`, undo/redo history (slider drags coalesced into one step) and dirty flag, and calls `UCharacterAssembler::Apply()`.
- Widgets bind to the view model with plain delegates (D21, decided 2026-12-14): `UCreatorViewModel` is a C++ `UObject` with native multicast delegates (`OnDataChanged`, `OnDirtyChanged`, `OnEditCommitted`, `OnCategoryChanged`, `OnRegionChanged`); no UMG MVVM plugin.
- **UI layout in C++ (D38):** creator widgets are CommonUI classes (`UCommonActivatableWidget` screen, `UCommonUserWidget` panels, `UCommonButtonBase` buttons) that build their widget trees in C++ in `Initialize()`; there are no UMG Blueprint layout assets (agents work headless, C++ is reviewable). Styling is code too (`ADUIPalette`, `UADButton` draws its own rounded background; the CommonUI style class only carries empty brushes). Thin Blueprint subclasses for styling or animation can be added later; they hold no logic.
- **CommonUI setup (M1):** plugin enabled in `AttiresDesire.uproject`; `GameViewportClientClassName=/Script/CommonUI.CommonGameViewportClient` (`DefaultEngine.ini`) so CommonUI routes UI actions; `CommonInputSettings.bEnableDefaultInputConfig=False` (`DefaultGame.ini`) because `ACreatorPlayerController` sets the input mode itself (game and UI, cursor visible); no CommonUI input-data or style assets: the UI actions are a table built in code (`ADUIActions`, rows of `FADInputActionRow`).
- **Seam ADGame <-> ADUI** (`ADGame/CreatorUiHooks.h`): `ACreatorHUD::BeginPlay` broadcasts `OnHudBeginPlay` (not with `-nocreatorui`), the ADUI module answers by opening `UCreatorScreen` for the stage's `ACreatorCharacter`; `OnHudEndPlay` closes it. The screen registers a camera input blocker.

### 8.3a Developer slider panel (M0, dev-only)
- Not the creator UI. A minimal C++ Slate panel (`ADGame/CreatorDevPanel.*`, no Blueprint/UMG assets) so the M0 exit criteria "slider drag feels instant" and "clothing follows sliders without clipping" can be judged by hand: one 0..1 slider per row of `DT_BodySliders` (with its value), a button per non-retired item of the character's item list per slot plus `none` (worn one marked `>`), and a reset button. The M1 creator UI (CommonUI + view models, D21, D38) exists since task 5a and the panel is no longer shown by default (D39).
- It calls the same functions as the console commands (`ACreatorCharacter::SetBodySlider` / `ResetBodySliders` / `SetItem`, the latter through `ApplyCharacterData`, §5.1): sliders apply on every value change while dragging (morph weights / bone scale only, no Mutable rebuild, §5.3), items swap through the assembler.
- **Dev-only, not in Shipping:** the code is inside `#if !UE_BUILD_SHIPPING` and `ADGame.Build.cs` links Slate only when `Target.Configuration != Shipping`. **Hidden by default since task 5a** (the creator screen replaces it); `F6` or the console command `ad.DevPanel [0|1]` toggles it.
- Mouse input over the panel (or while dragging one of its sliders) is swallowed by the panel and ignored by `ACreatorPlayerController`; orbit / pan / zoom work everywhere else unchanged.
- Tests `AttiresDesire.Game.DevPanel`: the panel path gives the same body state as `ad.Body` (values, morph weights, bone scales), the item buttons come from the item list, and the cost of a slider change is measured (200 changes with the top on, game thread; no rebuild asserted, p95 < 1 ms asserted). Measured on the dev machine (headless, game thread): the call p95 0.002 ms; call + world tick p95 0.043 ms (a tick without a change p95 0.035 ms). Render-thread / GPU cost is not part of it: see the `slider sweeps` phase of `perf.ps1`.

### 8.4 User text (NFR-041)
All user-generated text is shown in plain `UTextBlock`/`URichTextBlock` **without rich-text decorators** for user content; no markup is parsed from user strings.

---

## 9. Backend (Supabase)

The database design is unchanged from the web version.

### 9.1 Tables

```sql
create table profiles (
  id uuid primary key references auth.users on delete cascade,
  username text not null check (username ~ '^[A-Za-z0-9_]{3,20}$'),
  display_name text check (char_length(display_name) <= 40),
  role text not null default 'user' check (role in ('user','mod','admin')),
  username_changed_at timestamptz,
  suspended_until timestamptz,
  created_at timestamptz not null default now()
);
create unique index profiles_username_ci on profiles (lower(username));   -- FR-111: case-insensitive

create table stories (
  id uuid primary key default gen_random_uuid(),
  title text not null check (char_length(title) <= 80),
  prompt text not null check (char_length(prompt) <= 500),
  tags text[] not null default '{}',
  status text not null default 'draft' check (status in ('draft','active','archived')),
  featured boolean not null default false,
  starts_at timestamptz, ends_at timestamptz,
  submitted_by uuid references profiles on delete set null,     -- FR-059a credit
  created_at timestamptz not null default now()
);

create table characters (
  id uuid primary key default gen_random_uuid(),
  share_code text unique not null,                              -- FR-073
  user_id uuid not null references profiles on delete cascade,
  story_id uuid references stories on delete set null,          -- null = free mode
  title text not null check (char_length(title) between 1 and 60),
  description text check (char_length(description) <= 300),
  data jsonb not null,
  schema_version int not null,
  catalog_version text not null,
  thumbnail_path text not null,
  like_count int not null default 0,
  comment_count int not null default 0,
  status text not null default 'published'
    check (status in ('published','unpublished','hidden','removed')),  -- unpublished = owner; hidden/removed = moderator
  remixed_from uuid references characters on delete set null,
  created_at timestamptz not null default now(),
  updated_at timestamptz not null default now()
);
create index on characters (story_id, status, created_at desc);
create index on characters (story_id, status, like_count desc, created_at asc);
create unique index one_entry_per_story on characters (user_id, story_id)
  where story_id is not null and status <> 'removed';           -- FR-054

create table likes (
  user_id uuid references profiles on delete cascade,
  character_id uuid references characters on delete cascade,
  created_at timestamptz not null default now(),
  primary key (user_id, character_id)
);
create index on likes (character_id, created_at);

create table comments (
  id uuid primary key default gen_random_uuid(),
  character_id uuid not null references characters on delete cascade,
  user_id uuid not null references profiles on delete cascade,
  body text not null check (char_length(body) between 1 and 500),
  status text not null default 'visible' check (status in ('visible','hidden','removed')),
  created_at timestamptz not null default now()
);
create index on comments (character_id, created_at desc);

create table story_submissions (
  id uuid primary key default gen_random_uuid(),
  user_id uuid not null references profiles on delete cascade,
  title text not null check (char_length(title) <= 80),
  prompt text not null check (char_length(prompt) <= 500),
  tags text[] not null default '{}',
  status text not null default 'pending'
    check (status in ('pending','approved','rejected','selected')),
  vote_count int not null default 0,
  story_id uuid references stories on delete set null,
  reviewed_by uuid references profiles, reviewed_at timestamptz,
  created_at timestamptz not null default now()
);
create index on story_submissions (status, vote_count desc, created_at asc);

create table submission_votes (
  user_id uuid references profiles on delete cascade,
  submission_id uuid references story_submissions on delete cascade,
  created_at timestamptz not null default now(),
  primary key (user_id, submission_id)
);

create table reports (
  id uuid primary key default gen_random_uuid(),
  reporter_id uuid not null references profiles on delete cascade,
  target_type text not null check (target_type in ('character','comment','profile','submission')),
  target_id uuid not null,
  reason text not null check (reason in ('spam','harassment','sexual','hate','illegal','other')),
  details text check (char_length(details) <= 1000),
  status text not null default 'open' check (status in ('open','actioned','dismissed')),
  resolved_by uuid references profiles, resolved_at timestamptz,
  created_at timestamptz not null default now()
);

create table blocks (
  blocker_id uuid references profiles on delete cascade,
  blocked_id uuid references profiles on delete cascade,
  primary key (blocker_id, blocked_id)
);

create table item_catalogs (                                    -- uploaded per game build (§9.3)
  version text primary key,
  catalog jsonb not null,
  created_at timestamptz not null default now()
);
```

Further tables referenced elsewhere in this spec (columns defined in their migrations): `rate_events` (§9.4), `settings` (key/value, e.g. `STORY_ROTATION_DAYS`, §9.5), `story_winners` (§9.5), `filter_words` (§9.4a), `moderation_log` (§12), `notifications` (FR-059b, DSA statements of reasons, §12).

- Counters (`like_count`, `comment_count`, `vote_count`) are maintained by triggers.
- Triggers reject self-likes/self-votes (FR-081, FR-058), likes on archived stories (FR-052) or on characters that aren't `published`, and actions from unverified or suspended users (FR-083).
- A trigger on `profiles` enforces the 30-day username change rule (FR-111).
- Replacing a story entry (FR-054) sets the old entry to `removed` and deletes its likes and comments in the same transaction.

### 9.2 Row-level security (NFR-040)
Enabled on every table:

| Table | Select | Insert | Update | Delete |
|---|---|---|---|---|
| profiles | everyone | own (on sign-up) | own: only `username`, `display_name` (column grants; `role` and `suspended_until` only via mod/admin functions) | via account deletion function |
| stories | `status <> 'draft'` or admin | admin | admin | admin |
| characters | `status = 'published'` or own or mod | **only via edge function** | own: `title`, `description`, `status` `published ↔ unpublished` only (never out of `hidden`/`removed`); mod: `status` | own |
| likes | everyone | own, verified | – | own |
| comments | `status = 'visible'` or own or mod | own, not suspended | mod (status) | own |
| story_submissions | `approved`/`selected` or own or mod | own, verified (status forced `pending`) | mod | own while `pending` |
| submission_votes | everyone | own, verified, not own submission, only `approved` | – | own |
| reports | own or mod | own | mod | – |
| blocks | own | own | – | own |
| item_catalogs | everyone | service role (CI) | – | – |
| rate_events, filter_words | – (functions only) | – | – | – |
| settings | everyone | admin | admin | admin |
| story_winners | everyone | – (cron job) | – | – |
| moderation_log | mod | – (mod functions) | – | – |
| notifications | own | – (functions/triggers) | own (`read_at`) | own |

- The materialized view `weekly_likes` (§9.5) can't have RLS: it only contains `published` characters and is read through a `security definer` function, not granted to `anon`/`authenticated` directly.
- Storage bucket `thumbnails`: public read, writes only by the service role (edge function). Thumbnails are deleted when a character is deleted or `removed`.

### 9.3 Edge function `publish-character` (FR-061–FR-063)
1. Verify JWT, verified email, not suspended, rate limit.
2. Body: `{ storyId?, title, description?, data, thumbnail (base64 PNG/JPEG) }`.
3. Migrate `data` to the current `schemaVersion` (same migrations as C++, §4.2), then validate against `character.schema.json` (Ajv) and the item catalog: `data.catalogVersion` must exist in `item_catalogs`; IDs are checked against the newest catalog (catalogs only grow, retired IDs stay listed). The original JSON is stored.
4. Check story `active`; enforce one entry per story (replace existing, FR-054).
5. Word filter on title/description (same SQL function as everywhere else, §9.4a).
6. Thumbnail: PNG/JPEG magic bytes, 512×768, ≤ 400 KB → bucket `thumbnails/<userId>/<characterId>.<png|jpg>`.
7. Insert with service role, generate `share_code`, return `{ id, shareCode }`.

The packaging script uploads `ItemCatalog.json` to `item_catalogs` for every build that is distributed (CI, service role key only in CI secrets).

### 9.4 Rate limits (FR-123)

| Action | Limit |
|---|---|
| Publish | 10 / day |
| Comment | 30 / hour, 200 / day |
| Like | 300 / hour |
| Report | 20 / day |
| Story submission | 3 / week |
| Submission vote | 100 / day |

Postgres function `check_rate_limit(user_id, action, window, max)` over `rate_events` (pruned daily). Likes, comments, reports, submissions and votes are written directly through PostgREST, so their limits are checked in `before insert` triggers; the edge function calls the same function for publishing. When a limit is hit, the trigger raises SQLSTATE `PT429`, which PostgREST returns as HTTP 429. The game shows a friendly message on HTTP 429.

### 9.4a Server-side text checks (FR-122, FR-090, NFR-063)
Several user-text fields are written directly through PostgREST (comments, usernames, display names, submissions, character title edits), so the server-side word filter lives **in Postgres**, not only in edge functions:
- SQL function `check_user_text(text)` normalizes (lowercase, `unaccent`, leetspeak mapping) and matches against `filter_words`. `filter_words` is filled from `Config/WordFilter/` by a seed/migration build step, so client and server use the same list.
- `before insert/update` triggers call it on `profiles.username`, `profiles.display_name`, `comments.body`, `story_submissions.title/prompt`, `characters.title/description` and `reports.details`; the edge function calls it via RPC.
- The `comments` trigger also rejects links (URL / `www.` / domain patterns), FR-090.

### 9.5 Leaderboards and weekly stories (FR-100–FR-103, FR-043)
- All time: `order by like_count desc, created_at asc limit 50`.
- This week: materialized view `weekly_likes`, refreshed every 10 min by pg_cron.
- Weekly rotation: pg_cron job every hour checks `STORY_ROTATION_DAYS` (default 7, stored in a `settings` table): archives the ended story, writes top 3 to `story_winners`, activates the next scheduled story.

### 9.6 Authentication from the game (FR-110)
- **Email + one-time code** (Supabase email OTP, 6 digits): the player enters email → receives code → enters code in-game. No browser needed. The Supabase email template must contain the code (`{{ .Token }}`), not only a magic link. Supabase's built-in email sender is for development only; the beta needs a custom SMTP provider hosted in the EU (FR-132). **Must, M2.**
- **OAuth (Discord / Google)**: opens the system browser with PKCE; redirect to a local loopback listener (`http://127.0.0.1:<port>/callback`) started by `ADBackend`, using a small fixed port range that is registered in Supabase's redirect allow-list [verify in M3: wildcard/port support]. **Should, M3.**
- **Steam login**: Steam session ticket → edge function verifies with the Steam Web API → creates/links the Supabase user and returns a session. **M5 (Steam release).**
- Tokens: access token in memory, refresh token stored locally encrypted with Windows DPAPI (`CryptProtectData` / `CryptUnprotectData` from Crypt32, wrapped in `ADBackend` behind a small platform interface; Unreal has no built-in wrapper).
- Only the Supabase **anon key** ships with the game (`Config/DefaultGame.ini` → `[AttiresDesire.Backend] AnonKey`, next to `BaseUrl` and `PublicBaseUrl`). The service role key never leaves CI and the server.

### 9.7 Account deletion (FR-112)
RPC `delete_my_account()` marks the account; a nightly job deletes characters, thumbnails, likes, votes, submissions and reports, anonymizes comments, and deletes the `auth.users` row. Local drafts stay on the player's PC (shown in the dialog).

### 9.8 Client trust
The game client can be modified, so the server never trusts it: all validation, counters, rate limits and permissions are enforced in Postgres/edge functions. The client-side checks only exist for instant feedback.

---

## 10. Assets and pipeline

### 10.1 Sources (FR-135)

| Source | Use for | License handling |
|---|---|---|
| **MakeHuman / MPFB2** system assets | Base body, body-shape targets, skeleton, eyes/teeth base | CC0; record `source: makehuman`. **Only assets — never copy MPFB2 (GPL) or MakeHuman (AGPL) code.** Community-repository assets: check each (CC0 or CC-BY) |
| **VRoid Studio** | Anime head/face base, hair drafts | Own creation; check VRoid's terms for any bundled assets |
| **Meshy** (AI-generated, Unreal plugin) | Accessories, shoes, props, drafts for clothing | Paid plan: own output; free plan: CC-BY 4.0 → attribution in Credits. Save terms in `ArtSource/licenses/` |
| Other open-source (CC0 / CC-BY) | Anything that fits | `spdx` + `attribution` |
| Fonts (SIL OFL 1.1, or CC0/CC-BY) | UI | `spdx` + license text in Credits |
| Commissioned artists (later) | Key items, final head/hair | Contract with usage rights in `ArtSource/licenses/` |

Not allowed: NC or ND licenses, ripped game assets, assets without recorded license. CC-BY-SA needs explicit approval.

### 10.2 Pipeline

```
MakeHuman/MPFB2 (Blender) ──► base body + targets as shape keys + game-engine rig
VRoid / sculpt ─────────────► anime head (joined to body at neck seam)
Meshy / open-source / artist ─► item draft
            │
            ▼  Blender cleanup (EVERY item):
            │   • retopology to budget (§7.4), clean UVs
            │   • weight to the base skeleton; morph targets or reshape setup (§5.2)
            │   • neutral/grayscale textures + RGB region masks (no baked lighting)
            │   • body region tags (what it hides)
            ▼
     FBX export (naming per art style guide)
            ▼
Unreal import via Python editor script (Scripts/Editor/import_item.py, manifest ArtSource/**/<ItemId>/item.json)
   ├─ fails first if the license record is missing or incomplete (FR-133)
   ├─ creates meshes (LOD1), textures, material instance
   ├─ creates DA_<ItemId> (UItemDefinition) incl. license fields and measured stats, appends the id to Schema/item-ids.json
   ├─ adds the item to CO_Character (Mutable) by rerunning build_character_object.py (D32)
   └─ renders the item thumbnail (not yet: needs the creator UI tooling)
            ▼
Editor validators (ADEditor) ─► budgets, naming, morphs, bones, license
            ▼
ItemCatalog.json + Credits data exported with each build
```

### 10.3 License record

```cpp
USTRUCT(BlueprintType)
struct FAssetLicense
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) EAssetSource Source;   // Own, MakeHuman, OpenSource, AIGenerated, Commissioned, Bought
    UPROPERTY(EditAnywhere) FString Author;        // who made / cleaned up the item
    UPROPERTY(EditAnywhere) FString Spdx;          // e.g. CC0-1.0, CC-BY-4.0 (open-source / makehuman)
    UPROPERTY(EditAnywhere) FString Attribution;   // shown in Credits (required for CC-BY)
    UPROPERTY(EditAnywhere) FString OriginUrl;
    UPROPERTY(EditAnywhere) FString Generator;     // AI-generated: tool + version (e.g. Meshy 6)
    UPROPERTY(EditAnywhere) FString TermsRef;      // file in ArtSource/licenses/
    UPROPERTY(EditAnywhere) FDateTime CreatedAt;
    UPROPERTY(EditAnywhere) bool bApprovedShareAlike = false;
};
```

### 10.4 Validators (ADEditor, `UEditorValidatorBase`)
Run on save and in CI (`-run=DataValidation`, `Scripts/validate.ps1`). M1 implementation: `UAssetLicenseValidator` (meshes, textures, items) and `UItemDefinitionValidator` (items; rules in `ItemRules` / `ItemValidation`, ADEditor). Fail when:
- license incomplete for its source type (CC-BY without attribution, AI-generated without generator/terms, NC/ND license, CC-BY-SA without approval);
- triangle budget exceeded; missing LOD1;
- morph targets that don't exist on the body or bones not in the base skeleton, wrong skeleton, unknown hidden regions (the check that every moving body morph exists is done by the import script from the Blender data, §5.2);
- naming convention violated (id `<name>_<nn>` with the slot prefix for outfit and hair, folder `Items/<Slot>/<ItemId>/`, `DA_`, `SK_`, `MI_`, `T_..._<BC|M|N>` per the art style guide); `ItemId` duplicated, reused from a retired item or deleted (ledger, NFR-031); a missing `TermsRef` file; recorded stats that differ from the mesh;
- a `ReplacedBy` that is missing, in another slot or loops; more than one fallback per slot; a required slot without fallback.

### 10.5 Art style guide (M0)
`Docs/art-style-guide.md`: toon ramp, outline width, texel density, texture layout and region mask channels, morph and bone naming, MPFB2 export settings, neck-seam rules, Meshy prompt/reference conventions for a consistent style.

---

## 11. Development workflow and tools

### 11.1 Version control
- Git + Git LFS. `.gitattributes` marks `*.uasset`, `*.umap`, `*.fbx`, `*.blend`, `*.png`, `*.tga`, `*.psd` as LFS and lockable.
- Binary assets can't be merged: lock before editing (`git lfs lock`), one person/agent per asset at a time.

### 11.2 AI tooling
- **Claude Code** in the repo root (reads `CLAUDE.md` automatically).
- **Unreal MCP** (Epic plugin `ModelContextProtocol` + `EditorToolset` for the editor tools, both enabled in the project; server auto-starts with the editor on port 8100 via `Config/DefaultEditorPerProjectUserSettings.ini`; `.mcp.json` is committed in the repo root; the editor must be running for agents to use it) for editor actions: inspecting assets, setting properties, placing actors, running Python, taking screenshots.
- **Meshy plugin** for importing generated models into the editor.
- Preferred order for agents: C++ → Python editor scripts → MCP editor actions → manual Blueprint editing (CLAUDE.md §6).

### 11.3 Build, test, package (Windows)
Wrapper scripts in `Scripts/` call the standard Unreal tools:

| Script | Calls |
|---|---|
| `build.ps1` | `Engine\Build\BatchFiles\Build.bat AttiresDesireEditor Win64 Development -Project=<uproject>` |
| `test.ps1` | `UnrealEditor-Cmd.exe <uproject> -ExecCmds="Automation RunTests AttiresDesire;Quit" -unattended -nullrhi -nosplash -log` + Deno tests for edge functions + SQL/RLS tests. Tests that need a GPU (screenshot, thumbnail capture) are named `AttiresDesire.Render.*`, excluded from the `-nullrhi` run and run in a second pass with RHI (`-Render`, also in CI). Backend tests are skipped with a clear message when no local Supabase is running (M0/M1 have no backend). |
| `validate.ps1` | `UnrealEditor-Cmd.exe <uproject> -run=DataValidation` |
| `package.ps1` | `RunUAT.bat BuildCookRun -project=<uproject> -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -archive -archivedirectory=Build/` + catalog export/upload |
| `perf.ps1` | Launches `L_PerfTest` with CSV profiler, compares against budgets (§7) |
| `vscode.ps1` | `UnrealBuildTool.exe -projectfiles -project=<uproject> -game -VSCode` (VS Code is the project's source code editor; workspace files are generated, not committed) |

All scripts find the engine via the `UE_ROOT` environment variable (fallback: the launcher install path from the registry) and exit non-zero on failure.

### 11.4 CI
GitHub Actions on a **self-hosted Windows runner** (the dev PC or a dedicated machine with UE 5.8 installed); GitHub-hosted runners don't have Unreal. Jobs: build editor, automation tests, data validation, backend tests. Packaging on tags only.
- Self-hosted runners execute whatever a workflow contains: keep the repository private (or never run workflows for pull requests from forks), and don't run the runner as an admin user on the dev PC.

---

## 12. Moderation (FR-120–FR-125)
- Word filter list (EN + DE) in `Config/WordFilter/`: used by the client (`ADCore`) for instant feedback and loaded into the `filter_words` table for the server-side check (§9.4a); normalizes leetspeak and diacritics. Client and server normalization are tested against the same fixtures.
- In-game moderator panel (roles `mod`/`admin`): report queue with target preview, submission queue, actions (hide, remove, dismiss, approve/reject submission, suspend 1/7/30 days/permanent). All actions logged in `moderation_log`.
- Stories are managed in Supabase Studio until an in-game admin screen exists (FR-051).
- DSA: report reason "illegal content" with explanation; affected users get a statement of reasons (in-game notification).
- No nudity items; the base body always renders default underwear (FR-125).

## 13. Milestones

### M0 — Tech spike (2–3 weeks) → go / no-go
- UE 5.8 project, C++ modules skeleton, Git LFS, CLAUDE.md, Unreal MCP + Claude Code connected.
- MakeHuman base body (MPFB2) with **MakeHuman's own head as placeholder** (no neck seam yet), 3 morph sliders (`weight`, `chest`, `height`).
- Look test for the toon comparison: an anime-style VRM character converted to FBX in Blender (VRM add-on, MIT), imported as a separate test mesh. It is not joined to the body and not part of the item pipeline. The real anime head (neck seam, §5.2) is built after M0. **Used: Seed-san** (VirtualCast, Inc., VRM Public License 1.0, commercial use / modification / redistribution allowed, credit required; `ArtSource/licenses/vrm-seed-san.md`), in `/Game/AttiresDesire/LookTest/` which is never cooked. The VRoid sample AvatarSample_M was not used: its VRM license forbids modification and redistribution and is non-commercial.
- Mutable `CO_Character` with 2 hairstyles and 1 top that follows the morphs; body hiding under the top.
- Toon approach A vs. B, outline approach and anti-aliasing method compared on the same character.
- Orbit camera + presets, stats overlay.
- First version of `Docs/art-style-guide.md` (§10.5).
- Developer slider panel (§8.3a, dev-only, not in Shipping) to judge the two slider exit criteria by hand.
- **Exit criteria**: 60 fps at 1080p High on the dev machine (RTX 5080) with §7.3 budgets reported (D25); slider drag feels instant; clothing follows sliders without clipping; you like the look. Decisions D16–D18 (§15) recorded.

### M1 — Creator prototype, offline (4–6 weeks)
- `FCharacterData` + JSON + schema fixtures + migration framework.
- `UItemDefinition`, Asset Manager setup, catalog export, validators, import script.
- Categories: body (5 sliders), skin, eyes, hair (≥ 5), top/bottom/shoes (≥ 4 each), color regions.
- Click-to-edit body regions with camera focus (FR-010, FR-011).
- Undo/redo, randomize, reset, local drafts, JSON export/import.
- Quality presets (manual).
- **Exit criteria**: FR-001–FR-006, FR-007 (1 idle, Should), FR-009–FR-011, FR-020–FR-023, FR-025, FR-026 (top, bottom, shoes), FR-030, FR-032, FR-033, FR-041 (local), FR-060, FR-125, FR-133, FR-135; NFR-001–NFR-003, NFR-006.

### M2 — Accounts, publishing, in-game gallery (3–4 weeks)
- Supabase (EU), migrations, RLS, seed stories; `ADBackend` (auth OTP, REST, storage, functions).
- Story mode, publish with thumbnail capture, story list, story gallery (New), character detail.
- Accessories, make-up, face options. Credits screen.
- **Exit criteria**: FR-024, FR-027, FR-028, FR-040, FR-041, FR-050, FR-051 (Studio), FR-053, FR-055, FR-061–FR-064, FR-070 (New), FR-071, FR-072, FR-110 (email), FR-111, FR-132, FR-134.

### M3 — Community (3 weeks)
- Likes, comments, leaderboards, Top sorting, profiles, share codes.
- Word filter, rate limits, OAuth login.
- Remaining sliders and clothing slots, poses.
- **Exit criteria**: all M3 requirements.

### M4 — Closed beta (3–4 weeks)
- Reports, moderator panel, blocks, moderation log.
- Story submissions (submit, moderate, upvote, select), winners, weekly rotation job.
- Account deletion / export, age confirmation, legal screens (+ simple legal web page for Impressum/privacy).
- Auto quality preset, gamepad polish, German localization.
- Packaging, distribution via itch.io or Steam Playtest, crash reporting, backups.
- **Exit criteria**: all Must requirements up to M4; NFR-001 verified on recommended and minimum hardware (D25); success criteria in `requirements.md` §7.

### M5 — Post-MVP
- Feminine and masculine base bodies (FR-020, FR-031).
- Steam release + Steam login; Steam Deck check.
- **Web gallery** on the same backend with share links and link previews (FR-073 web part).
- Automatic weekly story selection (FR-059c), remix, comment replies, global creator leaderboard.
- Commissioned art replacing first-draft items.

## 14. Testing strategy

| Level | Tool | What |
|---|---|---|
| Unit (C++) | Unreal Automation Spec (`BEGIN_DEFINE_SPEC`) | FCharacterData JSON round-trip, validation, migrations (shared fixtures), slider → morph mapping, diff logic, word filter, share codes |
| Integration (C++) | Automation tests with a test map | assembler load/apply/dispose, 100 swaps without memory growth, thumbnail capture |
| Functional | Functional test actors in `L_FunctionalTests` | creator flow, undo/redo, save/load |
| Visual | Screenshot comparison (Automation screenshot tests) + clipping check renders | default character, camera presets, slider extremes (manual review) |
| Backend | Deno tests (edge functions, same fixtures), SQL/RLS tests on local Supabase | validation, permissions per role, rate limits |
| End-to-end | Manual checklist per milestone (later: Gauntlet) | create → publish → gallery → like → comment → leaderboard |
| Performance | `perf.ps1` + CSV profiler | §7 budgets |

## 15. Decision log

| # | Date | Decision | Reason |
|---|---|---|---|
| D1 | 2026-11-25 | **Unreal Engine 5.8** desktop game instead of web/Three.js (supersedes web decision of 2026-11-24) | Visual quality, native performance, Mutable for character customization |
| D2 | 2026-11-25 | Mutable for character assembly, with skeletal-merge fallback | Built for character creators. Confirmed in M0, see D18 |
| D3 | 2026-11-24 | Store CharacterData JSON, never meshes | Tiny uploads, server-side validation, migrations |
| D4 | 2026-11-24 | Supabase (EU) backend | Auth + Postgres + RLS + storage; GDPR-friendly region |
| D5 | 2026-11-25 | CommonUI + UMG, C++ view models | Mouse/keyboard + gamepad; logic testable in C++ |
| D6 | 2026-11-25 | Vanilla launcher engine, no engine source changes | Simpler updates, plugins and tooling |
| D7 | 2026-11-24 | Name: **Attire's Desire** | Product decision |
| D8 | 2026-11-24 | One base body until MVP; feminine + masculine in M5 | Halves asset work; data model supports multiple bases |
| D9 | 2026-11-24 | Entries are never anonymous | Product decision |
| D10 | 2026-11-24 | Community story submissions with moderation and upvotes | Players decide future stories |
| D11 | 2026-11-24 | First-draft assets: open-source + AI-generated; commissioned later | No budget yet; same pipeline + license checks for all |
| D12 | 2026-11-24 | One new story per week (`STORY_ROTATION_DAYS = 7`, configurable) | Product decision |
| D13 | open | Budget, logo, domain | Not defined (see `requirements.md` §10). Placeholders: text logo, config-driven URLs |
| D14 | 2026-11-25 | **MakeHuman / MPFB2 as asset source (CC0), not as code base** | Saves the hardest asset work; GPL/AGPL code would force the game to be GPL |
| D15 | 2026-11-25 | **Community features inside the game first**; web gallery in M5 | Product decision |
| D16 | 2026-12-12 | **Toon shading A** (material functions, light direction from `MPC_Toon`) **+ inverted-hull outline (1.5 px at 1080p) + TSR anti-aliasing**, the default of the creator stage and the game. Compared and rejected: B (post-process cel shading), post-process edge outline, TAA, FXAA, forward + MSAA. The other variants remain as development-only `ad.Look.*` console commands, not player options | Measured on the RTX 5080, 1080p, deferred (§6.1): A + hull + TSR 2.00 ms GPU avg (p95 2.15), 158 draw calls; lit 2.03, B 2.04, A + post outline 1.98: shading and outline variants differ by < 0.1 ms, so cost does not decide. TAA 1.04 / FXAA 1.02 / forward + MSAA 0.79 ms are ~1 ms cheaper, TSR's ~1 ms is acceptable here (target hardware: D25, M4; Low preset renders at 75 % with TSR upscaling). Look decides: A is the cleanest anime look on the look-test face; B put blotchy hard shadow shapes on the cheek. A + hull also works in forward shading if it is ever needed (B and the post outline need the GBuffer). Quality presets (§6.3) differ only in outline width (× 0.7 / 0.85 / 1.0) |
| D17 | 2026-11-25 | **Clothing follows the body through per-item morph targets** (same names as the body slider morphs, merged by Mutable as real-time morph targets) plus the body skin weights for bone-scale sliders; not Mutable reshape | Slider drags stay same-frame morph weight changes without any Mutable rebuild (§5.3); reshape needs a rebuild per change (~35 ms, as measured for swaps) and build-time body morphs. The placeholders follow the weight/chest/height extremes without visible clipping (M0 clipping renders). Cost: each item needs the morph transfer in Blender (automated for the M0 placeholders; a pipeline step for real items in M1) |
| D18 | 2026-11-25 | **Mutable** for character assembly; the leader-pose path stays as a debug/fallback backend | Swaps take 2-3 frames (avg 34 ms, p95 51 ms; target ≤ 250 ms), real-time morphs work, Remove Mesh hides 1,010 skin triangles under the top (fallback: none; per-region body sections would add sections), one merged component. Leader pose swaps faster (< 1 ms when loaded) but has no body hiding and a component per item; `FSkeletalMeshMerge` can't keep morphs. Risks: Mutable is Beta; the editor compiles the CO once per session (< 1 s); the graph builder relies on Mutable's private node classes (D32) |
| D19 | 2026-11-25 | Email OTP login first, OAuth via loopback later, Steam login at Steam release | Works in a desktop game without browser redirects |
| D20 | 2026-11-25 | Git + Git LFS with file locking | Solo dev + agents; binary assets need locks |
| D21 | 2026-12-14 | **Plain delegates**: view models are C++ `UObject`s with native multicast delegates; no UMG MVVM plugin (coordinator decision) | Testable in C++ without UMG assets, no extra plugin, works headless |
| D22 | 2026-11-25 | Server-side word filter and rate limits in Postgres (triggers), shared by direct REST writes and edge functions | Many user-text writes go directly through PostgREST; one server implementation |
| D23 | 2026-11-25 | Replacing a story entry creates a new entry; old likes/comments are dropped | Prevents gaming the leaderboard by swapping a well-liked entry |
| D24 | 2026-11-25 | Share codes: 8 random Crockford base32 chars, server-generated with collision retry | Short, readable, no dependency on the UUID layout |
| D25 | 2026-11-25 | Engine **UE 5.8** (instead of 5.7). Performance reference until M4 is the RTX 5080 dev machine; target hardware is tested before the closed beta, budgets (§7.3) are tracked from M0 | 5.8 is the current launcher version; only the dev machine is available now |
| D26 | 2026-11-25 | M0 uses MakeHuman's own head as placeholder; a VRoid character is only a separate look test | Joining an anime head at a neck seam is art work, not needed to answer the M0 questions |
| D27 | 2026-11-25 | Enable Epic's `EditorToolset` plugin (editor-only, Experimental) | Without it the MCP server only offers Skills and Fab tools; PIE, viewport screenshots and actor tools are needed to verify editor work (CLAUDE.md §6) |
| D28 | 2026-11-25 | **Click-to-edit** is the main way into the creator (FR-010): region picking via physics-asset traces, region data in `DT_BodyRegions`; direct drag manipulation later (FR-012, Could) | Product direction: direct, life-sim-style editing with more depth |
| D29 | 2026-11-25 | body_a = MakeHuman feminine young adult (gender 0, age 25 y, other macros 0.5); slider extremes at MakeHuman macro 0/1 except height (0.30/0.65) | Fits an anime fashion creator; the full height macro range (1.24-2.29 m) is unusable |
| D30 | 2026-11-25 | M0 underwear is a placeholder mesh section of the body selected by script; replaced by a texture region with the toon materials | No CC0 underwear asset installed; FR-125 needs it from the start |
| D31 | 2026-11-25 | Height slider = bone scale (Root ×s, head ×1/s) via `UBodyAnimInstance`, not morph targets; body exported in cm (bone scale 1); LOD1 50 % with remapped morphs below screen size 0.3 | Animation and skinned clothing follow bones, not morphs; MakeHuman keeps the head size when height changes; ×100 root scale breaks bone scaling and retargeting |
| D32 | 2026-11-25 | `CO_Character`'s graph is **generated from the item definitions** in C++ (`UCharacterObjectBuilder`, ADEditor) instead of edited by hand | Reviewable, reproducible, data-driven (NFR-061). Mutable's node classes are private, so nodes are created through the public UEdGraph API and configured by property reflection; the builder fails naming the node class/property if a Mutable update renames one. No engine or plugin changes |
| D33 | 2026-12-12 | **M0 go**: continue with M1 on the M0 stack (UE 5.8, MakeHuman body_a, Mutable D18, toon A + hull + TSR D16) | All M0 exit criteria met: 2.65 ms frame / 2.09 ms GPU at 1080p High on the RTX 5080 with §7.3 budgets met; slider drag instant (0.002 ms per change); no clothing clipping at combined slider extremes; the developer likes the look. Carried into M1: two-stage chest morph (§5.2), shadow method (§6.2), rig retargeting check (§5.2), LOD1 skin hiding, residual +0.47 MB per swap in perf.ps1 (stable, under the 64 MB limit) |
| D34 | 2026-12-14 | Item catalog (M1): the slot fallback is a flag on the item (`bSlotFallback`), `catalogVersion` is config (`[AttiresDesire.Catalog] Version`), released ids are kept in `Schema/item-ids.json`, per-item allotments of sections / bones / texture memory (§7.4), catalog error codes `unknown_item`, `wrong_slot`, `incompatible_base`, `wrong_color_count` | Data-driven without a separate config asset; the ledger is the only way to detect a deleted id (a deleted asset can't fail a validator); the allotments split the §7.3 character budgets so single items can be rejected; the codes extend §4.1 and are shared with the edge function in M2 |
| D35 | 2026-12-14 | CharacterData apply path and color regions (M1 task 3; decided by Claude, to be reviewed by the developer): (1) `ApplyCharacterData` = catalog fallbacks -> diff against the live read-back -> sliders and colors as parameters in the same call, items through the assembler; (2) materials say what they color with a scalar `ColorGroup` (skin, eyes, brows, hair, outfit slot, accessory slot) instead of the code knowing items; region colors are `Region0..2Color` with alpha = set, masks are `RegionMask` (R/G/B), default all red; the same parameters on the placeholder and the toon masters; (3) hair uses 2 regions (color, highlight) and the placeholder top 2 (main, trim), so the catalog version is 2026.12.14-2; (4) the placeholder eyes get an iris mask baked from the eyeball faces (left iris R, right iris G), the sclera keeps its own color; (5) a character file is dev-tool only (`ad.Char.Save/Load`, placeholder ids for the not yet existing eyes/brows/mouth/pose items) | Keeps the §5.3 rule (colors and sliders never rebuild, asserted by `GetUpdateCount()` in tests) and the data-driven rule (CLAUDE.md §7); a group id on the material needs no item list at runtime and works for Mutable's generated materials and the toon copies alike; an unset alpha keeps every existing material looking as before; masks baked from face rules exercise the real texture path without hand-painted art (CLAUDE.md §11). Not decided here: eye art, brows / mouth / make-up rendering (decals, §5.3), curated swatches and pickers (FR-033, UI task) |
| D36 | 2026-12-14 | Body sliders, two-stage chest and morph transfer (M1 task 3b; decided by Claude, to be reviewed by the developer): (1) the five M1 sliders are weight, chest, height, **muscle** (MakeHuman macro) and **hips** (MakeHuman `measure-hips-circ` targets), morphs `muscle_min/_max`, `hips_min/_max`; (2) `FBodySliderRow` gets optional `MinHalfMorph` / `MaxHalfMorph` and `BodySliders::StagedWeights` (piecewise linear neutral -> half -> full); only `chest_max_half` (macro cupsize 0.75) exists; naming `<slider>_<end>_half` added to the art style guide; (3) items get their morphs from `Scripts/Blender/transfer_body_morphs.py` (surface-follow transfer with smoothing, run by `import_item.py` for manifests with `morphSource`), the validator requires every body morph that moves the body within 1.5 cm of the item (>= 0.1 cm), computed instead of listed; (4) the placeholders' morphs now come from that step (`build_placeholder_items.py` writes `.src.fbx` drafts) and `import_placeholder_items.py` only imports the hide regions; (5) the [verify in M1] item on combined extremes is resolved (see §5.2) | FR-021 lists muscle and hips and they carry the silhouette; the `proportions` macro conflicts with the anime head. A half-way stage cut the body's in-between chest normal error from 50 to 9 deg at slider 0.75 (69 -> 33 deg worst) without a new mechanism (data table + morph weights, no rebuild). The transfer step makes new items follow all sliders without hand work (D17); smoothing was needed because the nearest-skin anchor jumps in creases. Open: a keep-outside pass that stops clipping of the top's hidden inner layer at extreme combinations folded the shell and was removed; the real fix is body hiding (already in place) and per-item hand work for real items |
| D37 | 2026-12-14 | Click-to-edit regions (M1 task 4; decided by Claude, to be reviewed by the developer): (1) regions face, hair, torso, arms, legs (incl. hips), feet, neck counts as torso; (2) categories: face -> face, hair -> hair, torso/arms/legs -> body (sub-sections torso / arms / legs), feet -> outfit / shoes; (3) hair and face share the head body, split by pick zones (hair = top and back of the head, only while hair is worn); (4) a click is press + release with the cursor path within 5 px, picked at press time; a click on the background goes back; (5) back = Escape / Backspace / gamepad B -> full view (not the exact previous camera); (6) cycling on `[` `]` / Tab and the shoulder buttons, confirm Enter / A (the D-pad keeps the presets); (7) highlight = capsule tint in the toon materials via `MPC_Toon` (no stencil, no pass, no preset entry), instant on/off without fade; (8) `DT_BodyRegions` default path is loaded asynchronously by the character, no map change | Spec leaves these open; the material tint needs no extra GPU pass and works with D16. Open: hair picking only covers the head body, long hair outside it is not clickable; the shapes don't scale with the height slider's bone scale |
| D38 | 2026-12-14 | **UI layout in C++** (coordinator decision): creator widgets are CommonUI classes that build their widget trees in C++; no UMG Blueprint layout assets; CommonUI plugin enabled (viewport client + input settings in config). CLAUDE.md §6 item 4 and §7 UI updated | Agents work headless; C++ layout is diffable and reviewable; Blueprints stay for animation graphs and visual tuning |
| D39 | 2026-12-14 | Creator screen shell and body panel (M1 task 5a; decided by Claude, to be reviewed by the developer): (1) all nine tabs are shown, those without catalog / data content are disabled and dimmed (enabled = content exists, not hard-coded per category); (2) a tab focuses the camera on a region only when exactly one region row has that category and no sub-section, otherwise the full view; (3) back / Escape clears the region selection and keeps the open tab; (4) tab keys PageUp / PageDown and gamepad X / Y as CommonUI actions, the open tab takes UI focus only with the gamepad; (5) `UCreatorViewModel` edits are steps with `BeginEdit` / `EndEdit` (a slider drag = one step, `OnEditCommitted` carries before / after data and a transaction id) for task 6; neutral slider values are stored as "missing"; the dirty flag compares canonical JSON with the saved state; (6) the creator screen shows in the perf run too (`-nocreatorui` skips it); the dev panel is hidden by default; (7) UI buttons draw their own palette background (the CommonUI style asset class only carries empty brushes) because the style-brush path needs Blueprint style assets to tune; (8) the character is centered in the full viewport, not in the left 65 % (open point) | Keeps M1 UI data-driven, reviewable and ready for undo / redo and the item grids (task 5b) |
