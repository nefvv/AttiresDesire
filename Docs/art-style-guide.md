# Art Style Guide — Attire's Desire

| | |
|---|---|
| Status | Draft v0.2 (M0, 2026-12-12). Toon approach decided (D16): shading A + inverted hull + TSR. Final ramp values stay tunable. |
| Implements | spec §6 (look), §7.4 (budgets), §10 (pipeline); NFR-010 |

Rules for everyone who makes or imports character content (artists, agents, scripts). The validators
(spec §10.4) enforce what can be checked; the rest is reviewed by eye. Agents don't author final art
(CLAUDE.md §11): placeholders follow these conventions so the real code path is used.

## 1. Look

"Realistic anime": anime proportions and faces, clean flat color with one hard-ish shade band, soft rim
light, dark outlines; materials read as cloth / skin / hair, not as plastic. Lighting on the creator
stage is a key light from front-right above, a cool fill, a rim light from behind (spec §6.2).

### 1.1 Toon shading (D16: variant A)

The default look is variant A (toon material functions). The other variants (`ad.Look.Shading lit|b`) are development tools, spec §6.1:

| Parameter (MPC_Toon) | Start value | Meaning |
|---|---|---|
| LightDirection / LightColor | from the stage key light | copied at play start (`ad.Look.Light`) |
| ShadeThreshold | 0.05 | N·L where light turns to shade (variant A) |
| ShadeSoftness | 0.04 | half width of the ramp edge (A) |
| ShadeTint | (0.78, 0.70, 0.84) | shade color = base color × tint (cool, slightly purple) |
| AmbientColor | (0.32, 0.34, 0.42) | lifts the shade band (A) |
| RimStrength / RimPower | 0.25 / 4 | rim light (A) |
| CelThreshold / CelShadeLevel | 0.35 / 0.55 | lighting luminance where shade starts, shade brightness (variant B) |

Start values above are kept for M0. Final ramp values, whether skin gets its own ramp, SDF face shadows and hair highlights are tuned in M1 with real items (variant A is fixed).

### 1.2 Outlines (D16: inverted hull)

- Width is given in **pixels at 1080p** (MPC_Toon `OutlineWidth`, start 1.5 px), scaled per quality
  preset (`ad.Look.OutlineScale`: Low 0.7, Medium 0.85, High 1.0; Config/DefaultScalability.ini).
- Color: near-black, slightly warm (0.10, 0.07, 0.09); per-material outline tinting is tuned in M1.
- Method: inverted hull (overlay material, D16). Meshes need smooth
  (averaged) normals at hard edges or the hull tears; keep it in mind when splitting normals.

### 1.3 Anti-aliasing (D16: TSR)

TSR is the default; TAA / FXAA / forward + MSAA were compared and stay available as development commands (`ad.Look.AA`). Thin outlines must not shimmer while
the camera orbits; check every new outline or ramp setting with a slow orbit.

## 2. Colors and textures

- **Tinting:** textures are neutral (grayscale or light, desaturated) with an **RGB region mask**; the
  material multiplies each region with a player color (spec §6.1). An item has 1–3 color regions
  (`UItemDefinition::ColorRegions`, FR-026): mask R = region 0, G = region 1, B = region 2; A unused.
  Black (0, 0, 0) means "no region": the material's own `Color` shows there. Hair: region 0 = hair color, region 1 =
  highlight; eyes: region 0 = left iris, region 1 = right iris. How the parameters work: spec §6.1 Tinting.
- No baked lighting, no ambient occlusion baked into the base color (the toon ramp does the shading);
  a light crease AO in a separate channel is fine once materials use it.
- **Texel density:** 512 px per meter for clothing and body (2K for a full outfit item on High, 1K on
  Low, spec §6.3), 1024 px/m for the face, hair 512 px/m with strand detail in the mask.
- Color space: base color / mask textures sRGB except masks (linear, no sRGB); normal maps are not used
  for the toon look.
- Texture budget: spec §7.3 (≤ 400 MB per character on High).

## 3. Meshes

- **Units:** centimeters, +Z up, character faces **-Y in Blender** (+Y in Unreal, the stage rotates
  the body to +X). Export with unit scale 0.01 and applied transforms (no scale on any bone).
- **Skeleton:** body_a's MPFB `game_engine` rig, 53 bones, root `Root` at the feet (spec §5.2). Items are
  skinned to it; never add or rename bones (the validator fails on bones not in the base skeleton).
  Hair/cloth physics chains (M3+) get their own bones under `head` / `spine_03`, named
  `<item>_<chain>_<nn>`.
- **Morph targets:** every item carries the body slider morphs that move it, with the **same names**
  as the body: `weight_min`, `weight_max`, `chest_min`, `chest_max`, `chest_max_half` (the half-way stage of a two-stage
  slider, `<slider>_<end>_half`), `muscle_min`, `muscle_max`, `hips_min`, `hips_max` (spec §5.2, D17, D36). Height is a bone
  scale: items follow it through their skin weights. Items don't author these by hand: the morph transfer step
  (`Scripts/Blender/transfer_body_morphs.py`, `"morphSource"` in item.json) derives them from the body's shape keys.
- **Item edges** seal against the body: the inner surface of an edge goes slightly (≈ 0.3 cm) into
  the skin, so nobody can look under a raised edge (M0 armpit fix).
- **Hidden body regions:** each item lists `HidesBodyRegions`; region meshes keep a ≥ 3 cm margin to the
  item's edge in every morph shape. The underwear is never hidden (FR-125).
- **Triangle budgets** per slot: spec §7.4 (hair ≤ 20 k, top ≤ 15 k, …); LOD1 at 50 % with morphs.
- **Normals:** smooth across fabric; check every morph at 0, 0.5 and 1 for normals that flip
  (test `AttiresDesire.Editor.MorphNormals`); a normal that ends up facing away renders black in the toon ramp.

## 4. Naming

| Asset | Pattern | Example |
|---|---|---|
| Item id | `<slot>_<name>_<nn>` lower case | `top_tank_01`, `hair_ponytail_01` |
| Skeletal mesh | `SK_<Slot>_<Name><nn>` | `SK_Top_Tank01` |
| Material instance | `MI_<Slot>_<Name><nn>[_<part>]` | `MI_Hair_Short01` |
| Texture | `T_<Slot>_<Name><nn>_<Use>` with Use = `BC` base color, `M` region mask, `N` normal | `T_Top_Tank01_M` |
| Item definition | `DA_<ItemId>` | `DA_top_tank_01` |
| Hide region | `SK_BodyA_Hide_<region>` | `SK_BodyA_Hide_torso` |
| Folder | `Content/AttiresDesire/Items/<Slot>/<ItemId>/` | |

## 5. MakeHuman / MPFB2 export (base bodies)

`Scripts/Blender/build_base_body.py` (spec §5.2): MPFB `create_human` with body_a's macros, MakeHuman's
own head (placeholder until the anime head), `game_engine` rig with weights, slider extremes baked as
shape keys, helper geometry removed except eyes, exported in centimeters. MPFB is used as a tool only;
never copy its (GPL) code.

## 6. Head and neck seam (after M0)

The anime head is joined at a neck seam: identical vertex positions and normals on both sides, same
skin material, seam hidden under the jaw shadow; face bones under `head`; check that the height
slider's inverse head scale doesn't distort face bones (open point from M0).

## 7. AI-generated items (Meshy)

Prompts describe the garment only ("sleeveless top, anime style, clean topology, no character"),
neutral light gray, no logos or text, front view reference from our own sketches. Every generated
item goes through the same Blender cleanup (retopology to budget, weights to the base skeleton, morph
transfer, region mask) and gets `Generator` + `TermsRef` in its license record (spec §10.3).
