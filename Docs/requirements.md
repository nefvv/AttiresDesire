# Requirements — Attire's Desire

> A story-driven anime character creator with a community gallery, voting, comments and leaderboards.

| | |
|---|---|
| Status | Draft v0.4 (Unreal Engine version, reviewed 2026-11-25) |
| Scope | Prototype → MVP (closed beta) |
| Owner | Nefv |
| Related | [`spec.md`](./spec.md), [`../CLAUDE.md`](../CLAUDE.md) |

---

## 1. Vision

Players get a short **story prompt** about a character (e.g. *"A famous film star who was bullied growing up"*) and design how they imagine that person in a **3D character creator** with a realistic-anime look. They publish the result, browse what the community made for the same story, like and comment on the ones they like, and compete on a leaderboard.

The **character creator is the core of the product**. Everything else (stories, gallery, voting) exists to give creating a purpose and an audience.

## 2. Goals and non-goals

### Goals
- G1: A character creator that feels good to use: instant feedback, no lag, attractive anime look. Editing is **direct**: the player clicks the part of the character they want to change, the camera moves to it and the matching options open (genre reference: life-sim character creators), with far more options and finer control than typical creators.
- G2: A story prompt turns creating into a creative challenge ("how would *this* person look?").
- G3: Seeing and rating other people's interpretations of the same story is fun.
- G4: A PC game (Windows) with all community features (gallery, voting, comments, leaderboard, story submissions) inside the game. A web gallery with share links follows after MVP.
- G5: Can be built by one developer with AI coding agents within a few months.

### Non-goals (for prototype and MVP)
- NG1: No AAA asset volume. A small, curated item set comes first.
- NG2: No custom game engine and no engine source changes. We use Unreal Engine 5.8 (launcher build).
- NG3: No animation editor, posing tool or scene builder (one idle pose and a few preset poses only).
- NG4: No mobile, console or macOS/Linux versions in MVP. Windows PC only (Steam Deck is checked in M5).
- NG5: No monetization in MVP.
- NG6: No AI generation *inside* the product (players can't generate characters or items with AI). AI-generated assets in the item catalog are allowed, see FR-133–FR-135.
- NG7: No second base body in MVP. Feminine and masculine bases come after MVP (FR-020).
- NG8: No web version of the creator. Only the gallery gets a web version later (M5).

## 3. Users

| Persona | Description | Primary needs |
|---|---|---|
| **Creator** | Enjoys dress-up / character creators (VRoid, Picrew, game creators) | Many options, good looks, fast and fun to use |
| **Browser / voter** | Likes looking at other people's creations | Fast gallery, easy liking, interesting stories |
| **Moderator / admin** (Nefv) | Runs the platform | Create stories, handle reports, remove content |

## 4. Priorities

- **Must**: required for the stated milestone
- **Should**: important, can slip one milestone
- **Could**: nice to have
- **Won't (now)**: explicitly out of scope for MVP

Milestones are defined in `spec.md` §13 (M0 tech spike → M4 closed beta → M5 post-MVP). Every requirement lists the milestone where it first becomes due.

---

## 5. Functional requirements

### 5.1 Character creator — general

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-001 | The creator shows the character in a real-time 3D viewport with orbit (rotate), zoom and pan. | Must | M0 |
| FR-002 | Camera presets: full body, upper body, face. Switching is animated (≤ 400 ms). | Must | M1 |
| FR-003 | Every change in the creator updates the viewport visibly within one frame for colors and sliders, and within 300 ms for swapping a cached item. | Must | M1 |
| FR-004 | Undo / redo for all creator changes (at least 50 steps). | Should | M1 |
| FR-005 | "Randomize" button that creates a valid random character; can be limited to one category (e.g. only hair). | Should | M1 |
| FR-006 | "Reset category" and "Reset all". | Must | M1 |
| FR-007 | The character can be shown in a few preset poses / idle animations (at least 1 idle in M1, 3 poses in MVP). | Should | M1 (1 idle) / M3 (3 poses) |
| FR-008 | Background and lighting presets for viewing (at least 3). | Could | M4 |
| FR-009 | The creator works fully offline with local save (no account needed to create). | Must | M1 |
| FR-010 | **Click-to-edit**: hovering over the character highlights the body region under the cursor (at least head/face, hair, torso, arms/hands, hips/legs, feet). Clicking it moves the camera to frame that region (animated, ≤ 400 ms) and opens the matching category in the panel (e.g. face → face options). Escape / clicking the background returns to the full-body view. The category tabs remain as an alternative way in. | Must | M1 |
| FR-011 | Keyboard / gamepad equivalent for FR-010: cycle through body regions and confirm, with the same camera move and panel change. | Should | M1 |
| FR-012 | **Direct manipulation**: dragging on a selected region changes its main shape sliders (e.g. drag the waist sideways → waist width, drag the nose up/down → nose height), with the matching slider moving along. | Could | M3 |

### 5.2 Character creator — customization categories

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-020 | **Body type**: prototype and MVP use **one base body**; body type is shaped with sliders (FR-021). After MVP, a feminine and a masculine base are added and the player chooses one. The system must support multiple bases from the start (data model, item catalog, item compatibility). | Must (1 base) / Should (2 bases) | M1 (1) / M5 (2) |
| FR-021 | **Body shape sliders**: at least height, head size, shoulder width, chest, waist, hips, arm length, leg length, weight/softness, muscle. | Must | M1 (5 sliders) / M3 (all) |
| FR-022 | **Skin**: free color picker plus curated skin-tone palette. | Must | M1 |
| FR-023 | **Eyes**: eye shape (at least 4), iris color (picker), optional heterochromia (left/right separate). | Must (shape, color) / Could (heterochromia) | M1 |
| FR-024 | **Face**: eyebrow style and color, mouth style, optional face sliders (eye size, eye spacing, jaw). | Should | M2 |
| FR-025 | **Hair**: style (prototype ≥ 5, MVP ≥ 12), base color, optional secondary/highlight color. | Must | M1 |
| FR-026 | **Clothing slots**: top, bottom, full-body (e.g. dress, suit), outerwear, shoes, socks/legwear. Each item has 1–3 colorable regions. | Must | M1 (top, bottom, shoes) / M3 (all) |
| FR-027 | **Accessories**: glasses, earrings, hats, necklaces, bags, etc. Several can be combined; conflicting items (two hats) are prevented. | Must | M2 |
| FR-028 | **Make-up**: lipstick, blush, eyeshadow, eyeliner, each with style, color and opacity. | Must | M2 |
| FR-029 | **Face details**: freckles, moles, scars, beauty marks (decals with opacity). | Should | M3 |
| FR-030 | Clothing and accessories must follow body-shape sliders without obvious clipping at the slider extremes. | Must | M1 |
| FR-031 | Items that do not fit the selected base body are hidden or clearly marked. | Must | M5 (with 2nd base) |
| FR-032 | Each item shows a thumbnail in the item picker. | Must | M1 |
| FR-033 | Color pickers offer curated swatches plus a free HSV picker plus recently used colors. | Must (swatches + free) / Should (recent) | M1 |

### 5.3 Modes

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-040 | **Story mode**: the player picks an active story, the prompt stays visible while creating, and the result is published to that story's gallery. | Must | M2 |
| FR-041 | **Free mode**: create without a story. Results can be saved privately or published to the "Free" gallery. | Must | M1 (local) / M2 (publish) |
| FR-042 | A free-mode character can be "entered" into an active story later (creates a copy linked to the story). | Could | M4 |
| FR-043 | A **Story of the Week** is featured on the home screen. | Should | M3 |

### 5.4 Stories

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-050 | Stories have a title, a prompt text (≤ 500 chars), optional tags, a status (draft / active / archived) and optional start/end dates. | Must | M2 |
| FR-051 | Admins can create, edit, schedule and archive stories. Prototype and MVP: via database seed / Supabase Studio; later an in-game admin screen. | Must (Studio) / Could (in-game) | M2 (Studio) / M5 (in-game) |
| FR-052 | Archived stories stay browsable read-only (no new entries, no new likes). | Should | M3 |
| FR-053 | Players see a list of active stories with entry count and preview thumbnails. | Must | M2 |
| FR-054 | One published entry per user per story (the user can replace it until the story ends). Replacing creates a new entry: the old one is removed together with its likes and comments, so the leaderboard can't be gamed by swapping a well-liked entry. The player is warned before replacing. | Should | M3 |
| FR-055 | Entries are **not anonymous**: the creator's username is always shown, also during an active story. | Must | M2 |

### 5.4a Community story submissions

Players decide which stories come next.

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-056 | Logged-in users can submit a story prompt (title ≤ 80 chars, prompt ≤ 500 chars, optional tags). | Must | M4 |
| FR-057 | Submissions go through moderation first (pending → approved / rejected). Only approved submissions are visible to others. | Must | M4 |
| FR-058 | Users can upvote approved submissions (one vote per user per submission, not on their own). | Must | M4 |
| FR-059 | A "Suggested stories" page lists approved submissions sorted by votes and by new. | Must | M4 |
| FR-059a | The admin sees the top-voted submissions and can turn one into a story (scheduled as the next Story of the Week). The original submitter is credited on the story. | Must | M4 |
| FR-059b | Submitters are notified when their submission is approved, rejected or selected. | Should | M4 |
| FR-059c | Automatic selection: the top-voted approved submission becomes the next weekly story without admin action (admin can still veto). | Could | M5 |

### 5.5 Publishing and saving

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-060 | Local save: unlimited drafts as local files, plus export/import as a `.json` file. | Must | M1 |
| FR-061 | Publishing requires an account. The player adds a title (≤ 60 chars) and an optional description (≤ 300 chars). | Must | M2 |
| FR-062 | Publishing uploads the **character data (JSON)** and an automatically rendered **thumbnail**, never a 3D mesh. | Must | M2 |
| FR-063 | The server validates character data against the schema and the item catalog (no unknown item IDs, values in range). | Must | M2 |
| FR-064 | The owner can unpublish or delete a published character. Unpublishing never undoes a moderator action (a character hidden by a moderator can't be republished by its owner). | Must | M2 |
| FR-065 | "Remix": open any published character in the creator as a starting point (credit to the original creator is shown). | Could | M4 |

### 5.6 Community gallery

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-070 | Each story has a gallery grid of thumbnails, sortable by **New** and **Top** (most likes). | Must | M2 (New) / M3 (Top) |
| FR-071 | The gallery uses infinite scroll / pagination (page size 24–48). | Must | M2 |
| FR-072 | Opening a character shows a detail view: live 3D viewer (rebuilt from JSON), title, creator, description, like button, comments. | Must | M2 |
| FR-073 | Every published character has a short **share code** (e.g. `AD-7K3Q-M2XA`); entering it in-game opens the character. Web share links with link previews come with the web gallery. | Should (code) / Could (web link) | M3 (code) / M5 (web link) |
| FR-074 | A simple profile page shows a user's published characters and total likes. | Should | M3 |

### 5.7 Voting

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-080 | Logged-in users can like a character (one like per user per character; tap again to remove). | Must | M3 |
| FR-081 | Users cannot like their own characters. | Must | M3 |
| FR-082 | The like count updates immediately in the UI (optimistic) and is correct after reload. | Must | M3 |
| FR-083 | Only verified accounts can like (verified email; OAuth and Steam accounts count as verified through their provider). | Must | M3 |

### 5.8 Comments

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-090 | Logged-in users can write comments (1–500 chars, plain text, no links in MVP). | Must | M3 |
| FR-091 | Comments are shown newest first with author and relative time. | Must | M3 |
| FR-092 | Authors can delete their own comments; the character owner can hide comments on their character. | Must | M3 |
| FR-093 | One level of replies. | Could | M4+ |

### 5.9 Leaderboard

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-100 | A per-story leaderboard ranks characters by like count (ties: earlier publish wins). | Must | M3 |
| FR-101 | Leaderboard views: **this week** (likes received in the last 7 days) and **all time**. | Must (all time) / Should (week) | M3 |
| FR-102 | A global "Top creators" leaderboard (sum of likes). | Could | M4 |
| FR-103 | When a story ends, its top 3 are frozen as "winners" and shown with a badge. | Should | M4 |

### 5.10 Accounts

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-110 | Sign up / log in inside the game: **email + one-time code** first; OAuth (Discord or Google) via the system browser later; Steam login with the Steam release. | Must (email) / Should (OAuth) / Should (Steam) | M2 (email) / M3 (OAuth) / M5 (Steam) |
| FR-111 | Unique username (3–20 chars, `[a-zA-Z0-9_]`, uniqueness is case-insensitive so `Nefv` and `nefv` can't both exist), changeable at most every 30 days. | Must | M2 |
| FR-112 | Users can delete their account; all their content is deleted or anonymized within 30 days. | Must | M4 |
| FR-113 | Users can export their data (characters as JSON, comments). | Should | M4 |
| FR-114 | Minimum age 16 (confirmed at sign-up). | Must | M4 |

### 5.11 Moderation and safety

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-120 | Users can report characters, comments and profiles, with a reason (spam, harassment, sexual content, hate, other). | Must | M4 |
| FR-121 | Moderators have an in-game moderator panel (visible only to moderators/admins) with the report queue and the story submission queue, and can hide or remove content and suspend users. | Must | M4 |
| FR-122 | Basic word filter for comments, usernames and titles (EN + DE). | Must | M3 |
| FR-123 | Rate limits for publishing, commenting and liking (values in `spec.md` §9.4). | Must | M3 |
| FR-124 | Users can block other users (hides their comments and characters for the blocking user). | Should | M4 |
| FR-125 | The item set itself must not allow explicit sexual content (no nudity items; the base body always has default underwear). | Must | M1 |

### 5.12 Legal (Germany / EU)

| ID | Requirement | Priority | Due |
|---|---|---|---|
| FR-130 | Impressum (legal notice), privacy policy and terms of use, reachable in the game (settings) and on a simple public web page (also needed for the store page). | Must | M4 |
| FR-131 | Notice-and-action process for illegal content and a contact point for authorities and users (EU Digital Services Act). | Must | M4 |
| FR-132 | GDPR: data minimization, EU data hosting, privacy policy accepted at sign-up, consent prompt only if optional telemetry or crash data with personal data is collected. | Must | M2 |
| FR-133 | Every asset has a recorded source and license that permit use in this product (see FR-134, FR-135). | Must | M1 |
| FR-134 | A **Credits** screen lists every asset that requires attribution (e.g. CC-BY), generated automatically from the item catalog, plus the license notices of third-party code and fonts (MIT/BSD/Apache/OFL require them). | Must | M2 |
| FR-135 | Allowed asset sources: **MakeHuman / MPFB2 assets** (CC0; assets only, never their GPL/AGPL code), **open-source** assets with a compatible license (CC0, CC-BY; fonts also SIL OFL 1.1), **AI-generated** assets (e.g. Meshy) from tools whose terms allow commercial use, own work (e.g. VRoid), and (later) **commissioned** artists with a written contract that grants usage rights. Non-commercial (NC) and no-derivatives (ND) licenses are not allowed. | Must | M1 |

> These are product requirements, not legal advice. Have the legal pages checked before the public launch.

---

## 6. Non-functional requirements

### 6.1 Performance

| ID | Requirement | Priority |
|---|---|---|
| NFR-001 | Creator runs at **60 fps at 1080p on High** on recommended hardware (GTX 1660 Super / RTX 2060 class, 6-core CPU, 16 GB RAM, SSD) and **≥ 30 fps on Low** on minimum hardware (GTX 1060 6 GB, 4-core CPU, 8 GB RAM). Verified on such hardware before the closed beta (M4); until then the dev machine (RTX 5080) is the reference and the budgets in `spec.md` §7.3 are tracked from the start (D25). | Must |
| NFR-002 | Cold start to main menu **≤ 10 s**, main menu to usable creator **≤ 5 s** (SSD). | Must |
| NFR-003 | Install size ≤ 6 GB for MVP. Items load asynchronously on demand; the UI never freezes while loading. | Must |
| NFR-004 | Gallery screens show thumbnails only; at most 2 live 3D characters at once (detail view). Gallery scrolls at 60 fps. | Must |
| NFR-005 | A complete character stays within the render budget in `spec.md` §7.3 (triangles, draw calls, texture memory). | Must |
| NFR-006 | No memory growth after 100 item swaps (all GPU resources are disposed or cached with a limit). | Must |
| NFR-007 | API responses for gallery pages p95 < 300 ms (EU). | Should |

### 6.2 Visual quality

| ID | Requirement | Priority |
|---|---|---|
| NFR-010 | "Realistic-anime" look: cel/toon shading with soft shadow ramps, rim light, outlines, detailed eyes and hair highlights (reference direction: Genshin Impact, Blue Protocol, VRoid). | Must |
| NFR-011 | Consistent art style across all items (shared style guide and shader setup). | Must |
| NFR-012 | Quality presets: Low / Medium / High (Unreal scalability), auto-detected on first start; resolution and fps cap adjustable. | Should |

### 6.3 Compatibility

| ID | Requirement | Priority |
|---|---|---|
| NFR-020 | Windows 10 / 11, 64-bit, DirectX 12. | Must |
| NFR-021 | Mouse + keyboard fully supported. | Must |
| NFR-022 | Gamepad navigation for all screens. | Should |
| NFR-023 | Steam Deck playable. | Could (M5) |
| NFR-024 | Clear error message if the GPU or driver doesn't meet the minimum (DX12 feature level). | Must |

### 6.4 Data and reliability

| ID | Requirement | Priority |
|---|---|---|
| NFR-030 | Character data is versioned (`schemaVersion`); old versions are migrated automatically when loaded. A published character must never become unloadable. | Must |
| NFR-031 | Removing an item from the catalog must not break characters using it (fallback item per slot). | Must |
| NFR-032 | Daily database backups, 7 days retention. | Must (beta) |
| NFR-033 | All data hosted in the EU. | Must |

### 6.5 Security

| ID | Requirement | Priority |
|---|---|---|
| NFR-040 | Row-level security on every database table; the client never holds privileged keys. | Must |
| NFR-041 | All user text is rendered as plain text (no HTML injection). | Must |
| NFR-042 | Uploaded thumbnails are checked server-side for type (PNG/JPEG by magic bytes), dimensions (512×768) and size (≤ 400 KB). | Must |

### 6.6 Usability and accessibility

| ID | Requirement | Priority |
|---|---|---|
| NFR-050 | All controls work with the keyboard and have accessible labels. | Should |
| NFR-051 | UI text meets WCAG AA contrast. | Should |
| NFR-052 | UI strings localized through Unreal's localization system; English first, German second. | Must (localizable) / Should (DE) |

### 6.7 Maintainability

| ID | Requirement | Priority |
|---|---|---|
| NFR-060 | Character data and assembly logic live in C++ modules that don't depend on UI code; Blueprints contain no business logic. | Must |
| NFR-061 | Adding a new item needs only its assets plus an item definition (data asset), with no code change. | Must |
| NFR-062 | CI (self-hosted Windows runner) builds the project, runs automation tests, data validation and backend tests on every push. | Must |
| NFR-063 | The game client is untrusted: every rule (validation, counters, permissions, rate limits) is enforced on the server. | Must |

---

## 7. Success criteria

**Prototype (M1)**
- A tester can create a character they like in under 10 minutes without help.
- 60 fps at 1080p High on the dev machine (RTX 5080) and the per-character budgets in `spec.md` §7.3 are met (NFR-001 on target hardware follows in M4).

**Closed beta (M4)**
- 30+ testers, 3+ stories, 100+ published characters.
- ≥ 40 % of testers who publish once come back and publish for a second story.
- No crash or broken character reported for 2 consecutive weeks.

## 8. Assumptions and risks

| Risk | Impact | Mitigation |
|---|---|---|
| **Asset production** is slow or expensive (AI agents can't make production-quality 3D art). | High | First draft: open-source (CC0 / CC-BY) and AI-generated assets, based on VRoid Studio exports. Later: commissioned artists for key items (budget to be decided). Keep the item set small. |
| AI-generated and open-source assets look inconsistent or need heavy cleanup | High | Every asset goes through the same pipeline: retopology, rig to the base skeleton, neutral textures + region masks, shared MToon setup, art style guide check. Budget cleanup time for each item. |
| License problems with open-source or AI-generated assets | Medium | License + source recorded per item, build fails without it (FR-133); no NC/ND licenses; keep the generator's terms of service on file at the time of generation. |
| Clothing clipping with body sliders | High | Limit slider ranges; Mutable reshape or per-item morph targets (decided in M0, spec §5.2); clipping screenshots at slider extremes. |
| Mutable doesn't behave as needed (latency, morph handling, plugin maturity) | High | Tested in M0; fallback: skeletal mesh merge + morph targets (spec §2). |
| Unreal learning curve; AI agents are less effective in the editor than with text code | Medium | Logic in C++, asset work through Python editor scripts, Unreal MCP for editor actions, thin Blueprints (CLAUDE.md §6). |
| MakeHuman body looks realistic, not anime | Medium | Own stylized anime head on the MakeHuman body; toon shading; art style guide. |
| Anime look doesn't reach the target quality | Medium | M0 spike compares two toon approaches and decides go/no-go before any further work. |
| Vote manipulation (alt accounts) | Medium | Verified email, rate limits, anomaly check (many likes from new accounts). |
| Inappropriate content via titles, comments or item combinations | Medium | Word filter, reports, curated items only, no free-text on the character itself. |
| Low engagement after novelty | Medium | Weekly stories, winners, remix feature. |
| Modified client uploads an inappropriate image as thumbnail (the server can't re-render the character) | Medium | Thumbnails are covered by reports and the moderator panel; moderators compare the thumbnail with the live 3D view built from the JSON. Automated image moderation can be added later (EU-hosted only). |
| Hosting free tiers don't fit the beta (Supabase free projects pause when idle and have no daily backups; Supabase's built-in email sender is only for testing; Git LFS storage/bandwidth quotas fill fast with Unreal assets) | Medium | Plan a paid Supabase plan for the closed beta (NFR-032), an EU SMTP provider for login codes, and check the Git host's LFS quota early (see O1). |

## 9. Decisions

| # | Question | Decision (date) |
|---|---|---|
| Q1 | Name | **Attire's Desire** (2026-11-24) |
| Q2 | Base bodies | One base body for prototype and MVP. A feminine and a masculine base are added after MVP (FR-020, M5) (2026-11-24). |
| Q3 | Anonymous entries during a story? | **No.** Creators are always shown (FR-055) (2026-11-24). |
| Q4 | Community-submitted story prompts? | **Yes** (§5.4a, FR-056–FR-059c) (2026-11-24). |
| Q5 | Asset sources | First draft: open-source and AI-generated assets. Later also commissioned artists (FR-135) (2026-11-24). |
| Q6 | Story frequency | **One new story per week** for now (Story of the Week, FR-043). Can be changed later (2026-11-24). |
| Q7 | Platform / engine | **Unreal Engine 5.8 PC game (Windows)** instead of a browser app (2026-11-25). |
| Q8 | Where the community features live | **Inside the game first** (2026-11-25); web gallery after MVP (M5). |
| Q9 | Base body | **MakeHuman / MPFB2 assets (CC0)** as base body and shape sliders, with an own anime head. Their code is not used (2026-11-25). |
| Q10 | AI asset tool | **Meshy** (Unreal plugin) for accessories, shoes, props and drafts (2026-11-25). |

## 10. Open questions

| # | Question | Status (2026-11-24) | Blocks |
|---|---|---|---|
| O1 | Budget (commissioned artists, hosting, domain) | Not defined yet | Commissioned art (M5). Prototype and MVP work with open-source + AI-generated assets and free/low-cost hosting tiers. The closed beta (M4) needs at least: a paid Supabase plan (daily backups, no idle pausing), an EU SMTP provider for login emails, and enough Git LFS storage. |
| O2 | Logo and visual identity | Not defined yet | Nothing until the closed beta (M4). Use a text logo placeholder until then. |
| O3 | Domain | Not defined yet | The legal web page, email sender (login codes) and store page need a final domain before the closed beta (M4). Until then: default URLs of the hosting provider and Supabase. |
