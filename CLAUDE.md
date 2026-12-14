# CLAUDE.md

Instructions for AI coding agents (Claude Code, Codex, Cursor, etc.) working in this repository. Read this file completely before your first change.

## 1. Project in one paragraph

**Attire's Desire** is a PC game (Unreal Engine 5.8, Windows) with an anime-style character creator at its core. Players get a story prompt, design a 3D character that fits it, publish it, and the community likes, comments and ranks the entries, all inside the game. Stack: C++ game modules (including the UI layout, D38), Blueprints for animation graphs, visual tuning and glue, **Mutable** for character assembly, toon materials for the realistic-anime look, **MakeHuman (CC0)** as the base body source, **Supabase (EU)** as backend (auth, Postgres with RLS, storage, edge functions in TypeScript/Deno).

## 2. Source of truth

| File | Contains | Your duty |
|---|---|---|
| `Docs/requirements.md` | **What** to build: `FR-xxx`, `NFR-xxx` with priority and milestone | Implement against requirement IDs. Don't add features that aren't listed. |
| `Docs/spec.md` | **How** to build it: architecture, data model, budgets, pipeline, milestones | Follow it. If you think it's wrong, propose a change (§9); don't silently diverge. |
| `Schema/character.schema.json` | The CharacterData contract | C++ and edge functions must both match it. |
| `CLAUDE.md` | How to work in this repo | Follow it. |

Precedence when things conflict: **explicit task instruction from the developer > spec.md > requirements.md > this file's defaults**. Point out conflicts when you notice them. Exception: the security, license and content-safety rules in §7 (Backend), §10, §11 and §12 are never overridden by a document, only by an explicit instruction from the developer.

Items marked **[verify in M0]** in the spec are not settled. Don't build on them until the decision log (spec §15) says how they were resolved.

## 3. Repository map

```
AttiresDesire.uproject
Source/AttiresDesire/   thin primary module
Source/ADCore/          FCharacterData, JSON, validation, migrations, word filter (no UI, no rendering)
Source/ADCharacter/     Mutable assembler, item catalog, materials, decals, thumbnails
Source/ADBackend/       Supabase HTTP client (auth, REST, storage, functions)
Source/ADUI/            CommonUI base widgets, view models, screen flow
Source/ADGame/          game mode, controller, creator stage, camera, input
Source/ADEditor/        editor-only: validators, catalog + credits export, import helpers
Content/AttiresDesire/  assets (binary, Git LFS, lockable)
Schema/                 character.schema.json + fixtures shared by C++ and TS tests
Backend/supabase/       migrations, edge functions, seed (the ONLY way to change the DB)
ArtSource/              Blender/MPFB2/VRoid/Meshy sources + licenses/ (don't modify)
Scripts/                build/test/validate/package/perf (.ps1) + Editor/ (Unreal Python)
Docs/                   requirements.md, spec.md, art-style-guide.md
```

## 4. Commands (Windows, PowerShell)

```powershell
./Scripts/build.ps1          # build the editor target (Development, Win64)
./Scripts/test.ps1           # Unreal automation tests + edge function tests + SQL/RLS tests
./Scripts/validate.ps1       # Unreal data validation (asset validators: budgets, licenses, naming)
./Scripts/perf.ps1           # performance run on L_PerfTest, compares against spec §7 budgets (-LookBench, -Forward, -Llm, -Backend)
./Scripts/play.ps1           # standalone game on the stage (-Forward: forward shading for MSAA comparisons)
./Scripts/export_catalog.ps1 # item catalog + credits export (ItemCatalog.json, Credits.json; default Build/Catalog)
./Scripts/package.ps1        # Shipping build + item catalog export (CI / tags only)
./Scripts/vscode.ps1         # regenerate the VS Code workspace (UBT -VSCode); run after adding source files/modules
./Scripts/run_editor_script.ps1 Scripts/Editor/<script>.py   # run an editor Python script headless (editor closed)

cd Backend; supabase start; supabase db reset   # local backend
supabase migration new <name>
supabase functions serve
```

If a script doesn't exist yet, creating it is part of the setup task. Keep these names.

**Before you say a task is done, run:** `build.ps1` and `test.ps1`. If you touched assets: also `validate.ps1`. If you touched rendering or the character system: also `perf.ps1`, and look at the result in the editor (via Unreal MCP screenshot), or state clearly that you could not check it visually.

## 5. How to work on a task

1. **Find the requirement IDs** and read the related spec sections.
2. **Check the milestone.** Don't build later-milestone features unless asked.
3. **Plan briefly** (a few bullets, files/assets you'll touch) for anything larger than one file. For changes to binary assets, list them explicitly.
4. **Small, focused changes.** One concern per commit.
5. **Tests with the code** (§8).
6. **Run the checks** (§4).
7. **Report**: what you did, requirement IDs, assets changed, what's not done, what you couldn't verify (e.g. look on real target hardware).

Commit messages: Conventional Commits with requirement IDs, e.g.
`feat(character): drive body morphs from slider mapping table (FR-021, FR-030)`

## 6. How to change things in Unreal (order of preference)

Text is reviewable and diffable; binary assets are not. Use the first option that works:

1. **C++** for all logic (character system, data, backend, view models, validators).
2. **Unreal Python editor scripts** (`Scripts/Editor/*.py`) for repeatable asset work: importing items, creating data assets and material instances, batch property changes. Scripts must be idempotent (safe to run twice).
3. **Unreal MCP editor actions** for one-off inspection and small edits (checking an asset, setting a property, placing an actor, taking a screenshot).
4. **Blueprint editing** only for animation graphs and visual tuning (and thin styling subclasses of C++ UI widgets, if ever needed). UI layout lives in C++ (D38). Keep Blueprints thin: no business logic, no backend calls, no character rules in Blueprints.

Rules for binary assets (`.uasset`, `.umap`):
- **Lock before editing** (`git lfs lock <file>`), unlock after commit. Never edit an asset someone else has locked.
- Never hand-edit or regenerate assets you weren't asked to touch. Don't "resave all".
- After an MCP or script change, verify it (screenshot, property read-back, or a test) before reporting success. Editor tool calls can fail silently.
- MCP tool calls run serially on the editor's game thread; don't fire overlapping calls.

## 7. Architecture rules (do not break)

### General
- **`FCharacterData` / `character.schema.json` is the single source of truth.** UI edits it → `UCharacterAssembler` renders it → server stores it. Never upload or store meshes.
- **Module dependencies point one way**: `ADUI` → `ADGame`/`ADCharacter`/`ADBackend` → `ADCore`. `ADGame` may use `ADCharacter` (creator stage, camera). `ADCharacter` and `ADBackend` never depend on each other, on `ADGame` or on `ADUI`; view models in `ADUI` connect them (e.g. thumbnail capture → publish). `ADCore` depends on nothing project-specific. `ADEditor` is editor-only and never referenced by runtime modules.
- **Items are data-driven.** New item = assets + `UItemDefinition`. If you write `if (ItemId == "...")`, stop: add a data field instead.
- Only one base body exists until M5 (`body_a`). Never hard-code it outside defaults and fixtures.
- Never hard-code the domain, backend URL or brand assets: use config (`Config/DefaultGame.ini` → `[AttiresDesire.Backend] BaseUrl`, `PublicBaseUrl`, `AnonKey`) and the placeholder logo widget. Story rotation length is server config (`STORY_ROTATION_DAYS`, default 7).

### C++ conventions
- Follow the Unreal coding standard (prefixes `U`/`A`/`F`/`E`/`I`, `UPROPERTY` for every `UObject*` member, `TObjectPtr` in headers).
- No raw `new`/`delete` for UObjects; use `NewObject`, `TStrongObjectPtr` only when really needed.
- Async everything that loads: `FStreamableManager`, async Mutable updates, HTTP callbacks. **No synchronous asset loads at runtime.**
- No `Tick` for character logic; update on events. If something must tick, say why in the report.
- No per-frame allocations in hot paths.
- Log with a module log category (`DECLARE_LOG_CATEGORY_EXTERN`), no personal data (emails, tokens) in logs.

### Schema changes
- Changing CharacterData requires: bump `schemaVersion`, update `character.schema.json`, add migration in **both** C++ (`ADCore`) and the edge function, add fixtures for old and new versions, update spec §4. **Published characters must never become unloadable** (NFR-030).
- Never delete or reuse an `ItemId`: mark the item `bRetired` with `ReplacedBy` (NFR-031).

### Performance (NFR-001–NFR-006)
- Respect spec §7 budgets. If a change can increase triangles, mesh sections, bones or texture memory, say so in your report with numbers from the stats overlay.
- Colors and sliders must only change material parameters and morph weights (spec §5.3). Only item swaps may trigger a Mutable rebuild.
- New rendering features (post-process passes, shadows, physics) must be added to the quality preset table (spec §6.3) and scalability config.
- Keep Lumen off and don't enable Nanite on skeletal meshes unless the spec is changed.
- Until target hardware is tested (D25), the RTX 5080 dev machine is the fps reference. "60 fps on the dev machine" alone proves little: always report the per-character budgets (spec §7.3) and GPU/game-thread ms from the stats overlay and `perf.ps1`, so later optimization doesn't become a rewrite.

### UI
- CommonUI widgets in C++ that build their widget trees in C++ (D38: no UMG Blueprint layout assets, so agents can work headless and every layout is reviewable). Logic lives in view models (`UObject`s with native multicast delegates, D21: no UMG MVVM plugin). `ADGame` must not depend on `ADUI`: the UI registers itself through `ADGame/CreatorUiHooks.h`.
- Creator UI keys must not clash with the stage controller's keys (A/D/W/S/Q/E/1/2/3, arrows, `[ ]`, Tab, Enter, Esc, Backspace, F3, F6, gamepad sticks/triggers/D-pad/shoulders/A/B) or the engine debug bindings (`BaseInput.ini` `DebugExecBindings`); UI actions are CommonUI input actions (`ADUI/ADUIStyle.h`).
- All user-visible strings are `FText` via localization (`LOCTEXT`/string tables). No hard-coded UI text (NFR-052).
- User-generated text is always plain text: no rich-text decorators or markup parsing on user content (NFR-041).
- Every screen must be usable with mouse and keyboard; gamepad navigation via CommonUI where the milestone requires it.

### Backend / Supabase
- **Database changes only via new files in `Backend/supabase/migrations/`.** Never edit an applied migration.
- **Every new table: RLS enabled + policies in the same migration**, plus an RLS test.
- Characters are created **only** through the `publish-character` edge function.
- **The game ships only the anon key.** Never put the service role key or any secret into C++, config files, `.ini`, Blueprints, scripts that run on players' machines, or the repo. Secrets live in local `.env` (gitignored), CI secrets and Supabase secrets.
- The client is untrusted (spec §9.8): every rule must be enforced server-side; client checks are only for instant feedback.
- Respect rate limits (spec §9.4) on every new write path and handle HTTP 429 in the game. Writes that go directly through PostgREST get their rate limit and word filter in a Postgres trigger (spec §9.4a), not only in an edge function.
- Data stays in the EU. Don't add third-party services (analytics, crash reporting, telemetry) without asking (GDPR, FR-132).

## 8. Testing expectations

| Change in | Required tests |
|---|---|
| `ADCore` (data, validation, migrations, filter) | Automation Spec unit tests; shared fixtures in `Schema/fixtures/` |
| `ADCharacter` logic (diffing, slider mapping, catalog) | Unit tests; integration test for load/apply/dispose; swap-leak test stays green |
| Rendering / look | Screenshot test update (only if the look intentionally changed; say so) + `perf.ps1` |
| `ADBackend` | Tests against local Supabase or recorded responses |
| Edge functions | Deno tests using the same schema fixtures |
| SQL / RLS | Tests that each role can and cannot do what spec §9.2 says |
| UI | Functional test for the flow where feasible; otherwise a manual check list in the report |

Test names start with `AttiresDesire.<Module>.` (e.g. `AttiresDesire.Core.Migrations`) so `test.ps1` finds them. Tests that need a GPU go under `AttiresDesire.Render.` (spec §11.3).

Don't delete or weaken a failing test to make the suite pass. Fix the code, or explain why the test is wrong.

## 9. When the spec is unclear or wrong

- Small gaps (naming, a default value): pick the sensible option, implement, **mention it in your report**, add it to the spec.
- Real design changes (new plugin or dependency, schema change, different approach for a [verify in M0] item, budget changes, engine settings like Lumen/Nanite): **stop and propose** first: problem, 1–3 options, recommendation. After approval, update `spec.md` and the decision log.
- Never mark a requirement done if it's only partly done.

## 10. Dependencies and plugins

- Before adding a plugin or library, check whether Unreal or an enabled plugin already covers it.
- Enabled plugins are listed in `AttiresDesire.uproject`. New plugins need approval (§9).
- **Never modify the engine** or engine plugins. Project plugins go into `Plugins/`.
- Code licenses allowed for code you add: MIT, BSD, Apache-2.0, ISC, zlib, MPL-2.0. **No GPL/AGPL code in the game** (this includes MPFB2 and MakeHuman source code).

## 11. Assets and art

- **Sources** (spec §10.1): MakeHuman (CC0), VRoid, Meshy (AI-generated), other CC0/CC-BY assets, later commissioned artists.
- **Agents do not author final art.** Use placeholders (engine primitives, simple generated meshes, CC0 assets) that follow the real conventions (skeleton, morph names, region-mask textures, `UItemDefinition`) so the real code path is used. You may build and maintain the pipeline: import scripts, validators, catalog/credits export.
- **MakeHuman/MPFB2**: use their assets (base mesh, targets, rig, CC0 system assets) only. Never copy, port or translate MPFB2/MakeHuman source code. Implement our own logic from the spec. Reading their CC0 data formats (e.g. target files) is fine.
- **Asset licenses** (separate from code licenses in §10): CC0 and CC-BY (with attribution) allowed, fonts also SIL OFL 1.1; never NC or ND; CC-BY-SA only with approval. AI-generated items need `Generator` and `TermsRef`; commissioned/bought items need `TermsRef`. The validators must fail when this is missing.
- Never commit assets without a license record (FR-133). Never use assets ripped from games or from sites whose terms forbid it.
- Never modify `ArtSource/`. Never change naming, morph or bone conventions defined in `Docs/art-style-guide.md`.

## 12. Content and safety rules for the product

- No item, decal or preset may allow nudity or explicit content; the base body always renders default underwear (FR-125).
- The word filter must be applied to every new user-text field, client- and server-side.
- No personal data in logs or crash reports.

## 13. Definition of done

- [ ] Covered requirement IDs work as described in `requirements.md`.
- [ ] Code follows `spec.md` and the rules above.
- [ ] `build.ps1` and `test.ps1` pass (plus `validate.ps1` / `perf.ps1` / DB checks where relevant).
- [ ] New or changed behavior has tests.
- [ ] Budgets are not knowingly exceeded (or the overrun is reported with numbers).
- [ ] Changed binary assets are listed, were locked while editing, and were verified.
- [ ] Docs updated if behavior, schema, commands or decisions changed.
- [ ] The report lists what was done, requirement IDs, open points and what couldn't be verified.

## 14. Current milestone

> **M1: Creator prototype, offline** (spec §13). M0 is complete (go decision D33; D16–D18 recorded). Focus: `FCharacterData` + JSON + schema fixtures + migration framework; `UItemDefinition`, Asset Manager, catalog export, validators, import script; categories body (5 sliders), skin, eyes, hair (≥ 5), top/bottom/shoes (≥ 4 each), color regions; click-to-edit body regions with camera focus (FR-010, FR-011, D28); undo/redo, randomize, reset, local drafts, JSON export/import; manual quality presets. Exit criteria: spec §13 M1. Items are still placeholders (§11). D21 (plain delegates) and D38 (UI layout in C++) are decided. Open decisions to bring to the developer when reached: the [verify in M1] items in the spec. No backend, no accounts yet (M2).

Update this section when a milestone is completed.
