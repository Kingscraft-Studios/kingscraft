# Kingscraft Inventory — “The Field Satchel”

**Status:** Design contract + implementation checklist — nothing implemented yet
**Last updated:** 2026-12-06
**Owner:** gameplay/UI
**Scope:** Player inventory data, the satchel screen, item icons, and the
minimum item system needed to make blocks collectable and placeable.

This document is written so it can be handed to another developer without a
verbal briefing. It contains:

1. what the satchel is and why it looks this way,
2. the exact visual layout, colours, sizes and states,
3. the exact mechanics and edge cases,
4. what the engine already supports and what it does **not**,
5. the assets/decisions needed before implementation starts,
6. a phase-by-phase checklist with current status.

Read section 4 before estimating. Three engine gaps are real blockers for parts
of the visual design, and one of them (style pool size) can silently break the
whole UI if ignored.

---

## 1. Design intent

The inventory is **not** a floating grey chest and **not** a character
paper-doll. It is a piece of the world: a field kit a traveller would actually
carry.

**Concept name:** Field Satchel
**Material language:** dark leather, brass rims, gold stitching, parchment
labels, faint arcane accents reserved for magic items later.
**Shape language:** round pouches on a staggered pack, a separate belt row of
nine pouches. No rectangular slot grid.
**Production language:** no crafting grid inside the inventory. Kingscraft
crafting happens at physical workstations in the world. The satchel only stores
and moves things.

### Legal / originality guardrails

Game mechanics (slots, stacks, drag-and-drop, hotbars) are not protected by
copyright. What must not be copied is another game’s specific expression:

- do not copy Minecraft’s grey chest grid, slot textures, icons, fonts, sounds,
  labels, armour paper-doll, or crafting grid;
- do not use Minecraft asset files or names;
- keep the satchel’s layout, palette, typography and interaction feedback
  distinct (this document defines that distinct version).

The Field Satchel layout — staggered circular pouches, brass rims, belt row,
detail panel, no grid, no paper-doll — is intentionally different.

---

## 2. Current status at a glance

| Area | Status | Notes |
|---|---|---|
| Item system | **Missing** | No `Item`, `ItemStack`, item registry |
| Inventory data | **Missing** | No slots, no storage, no persistence |
| Block drops | **Missing** | Breaking a block only removes it |
| Block placement cost | **Missing** | Placement is infinite |
| Hotbar | **Temporary** | 9 slots, 7 hardcoded block icons, no counts, no data |
| Satchel screen | **Missing** | This document specifies it |
| Player data file | **Missing** | Only `world/world.kcw` metadata exists |
| UI engine | **Partially ready** | Rounded rects, borders, fonts, block icons, overlays |
| Fonts | **Partially ready** | `Cinzel.ttf` exists but is not loaded; see §4.1 |
| UI materials | **Limited** | Only block textures can be sampled; no UI image/9-slice |
| Audio feedback | **Missing** | No audio subsystem found |

Nothing in this document has been implemented. All checklist items start
unchecked except the engine capabilities listed as already present in §4.

---

## 3. Reference layout

Reference resolution: **900 × 650** (the current default window). The overlay
scales from this reference; see §3.8.

```text
┌───────────────────────────────────────────────────────────────────────────┐
│  FIELD SATCHEL                                                   [ESC]    │
│  ─────────────────────────────────────────────────────────────────────    │
│                                                                           │
│   PACK          ○ ○ ○ ○ ○          ┌───────────────────────────────┐      │
│                  ○ ○ ○ ○           │  ┌─────────┐                  │      │
│                 ○ ○ ○ ○ ○          │  │  ICON   │  STONE           │      │
│                  ○ ○ ○ ○           │  └─────────┘  kingscraft:stone │      │
│                 ○ ○ ○ ○ ○          │               x64             │      │
│                  ○ ○ ○ ○           │  ───────────────────────────  │      │
│                                    │  Stone chipped from the       │      │
│                                    │  Homelands.                   │      │
│                                    │                               │      │
│                                    │  BLOCK - PLACEABLE            │      │
│                                    └───────────────────────────────┘      │
│                                                                           │
│   BELT                                                                    │
│   (1) (2) (3) (4) (5) (6) (7) (8) (9)                                     │
│                                                                           │
└───────────────────────────────────────────────────────────────────────────┘
```

Pouches are **circular brass-rimmed pockets**, not squares. The ASCII above uses
circles to represent them; the implementation uses square UI elements with
`cornerRadius = 0.5` (see §4.3).

### 3.1 Panel geometry (reference pixels)

Panel is anchored to screen centre.

| Item | Value |
|---|---|
| Panel size | **700 × 560** |
| Panel anchor | `{0.5, 0.5}`, pixel offset `{-350, -280}` |
| Outer padding | 28 left/right, 24 top, 28 bottom |
| Header baseline area | y = 20 … 64 |
| Header divider | y = 66, x = 28 … 672, 1 px |
| Pack origin | x = 28, y = 84 |
| Detail panel | x = 405, y = 84, **267 × 366** |
| Belt label | x = 28, y = 458, size 120 × 14 |
| Belt origin | x = 28, y = 476 |
| Belt bottom | y = 524 |

All coordinates are relative to the panel’s top-left corner. The panel itself is
positioned with the normal anchor system.

### 3.2 Pack layout

27 pouches in **six staggered rows: 5 – 4 – 5 – 4 – 5 – 4**.

| Property | Value |
|---|---|
| Pouch diameter | **56 px** |
| Column step | **66 px** |
| Row step | **62 px** |
| Row 5 columns | 5 |
| Row 4 columns | 4 |
| Odd-row horizontal offset | **+33 px** |
| Pack footprint | 353 × 366 px |

Slot origin for pack row `r`, column `c`:

```text
x = 28 + c * 66 + (row_is_short(r) ? 33 : 0)
y = 84 + r * 62
```

where `row_is_short` is true for rows 1, 3, 5.

### 3.3 Pack slot index mapping

Indices are row-major, left-to-right, rows of 5/4/5/4/5/4. This mapping is the
authority for persistence and click routing.

| Row | Slots | Count |
|---|---|---|
| 0 | 0, 1, 2, 3, 4 | 5 |
| 1 | 5, 6, 7, 8 | 4 |
| 2 | 9, 10, 11, 12, 13 | 5 |
| 3 | 14, 15, 16, 17 | 4 |
| 4 | 18, 19, 20, 21, 22 | 5 |
| 5 | 23, 24, 25, 26 | 4 |

Belt slots are **0 … 8**, left-to-right, and are the same nine slots the hotbar
shows in the world.

### 3.4 Pouch visual construction

Each pouch is built from layered elements, not one flat circle:

| Layer | Element | Size | Notes |
|---|---|---|---|
| 1 | Outer pouch | 56 × 56 | Rounded rect, radius 0.5, dark fill + brass border |
| 2 | Inner recess | 46 × 46, inset 5 | Rounded rect, radius 0.5, near-black fill |
| 3 | Item icon | 30 × 30, centred | Block side texture; square “specimen tag” |
| 4 | Count badge | 18 × 13, bottom-right | Rounded dark badge + gold numeral |
| 5 | Selection glow | 76 × 76, centred behind pouch | Radial gold → transparent; belt only |

The icon is deliberately **not clipped to a circle**. A square specimen tile
inside a round pouch reads as “a sample in a pocket” and avoids cropping block
textures. Do not scale icons to fill the pouch.

Belt slots also display their number (`1`–`9`) at 9 px, muted, top-left inside
the pouch. Pack slots do not display numbers.

### 3.5 Detail panel

| Property | Value |
|---|---|
| Panel | 267 × 366 |
| Padding | 16 |
| Icon well | 72 × 72 at (16, 16) |
| Name | x = 96, y = 16, 160 × 22, 16 px |
| Identifier | x = 96, y = 40, 160 × 14, 9 px, muted |
| Count | x = 96, y = 58, 160 × 16, 12 px, gold |
| Divider | y = 100, x = 16 … 251, 1 px |
| Description | x = 16, y = 112, 235 × 120, 11 px, 15 px line height |
| Footer tag | x = 16, y = 330, 235 × 14, 9 px, uppercase |

Empty state:

- icon well shows a faint dashed/rounded outline, no icon;
- name shows `Empty pouch`;
- count and footer hidden;
- description shows `Hover a pouch to inspect it.`

Hovering an empty pouch is valid and must not clear the panel to stale data.

### 3.6 Palette

Hex values are sRGB; convert to normalized `glm::vec4` in code.

| Role | Hex | Usage |
|---|---|---|
| Panel top | `#14100D` | Satchel background top |
| Panel bottom | `#241B12` | Satchel background bottom |
| Panel edge | `#C9A24A` | 1.5 px outer border |
| Leather mid | `#1B140E` | Pouch outer fill |
| Pouch recess | `#0A0806` | Inner circle |
| Brass dark | `#6B4F2A` | Unhovered ring shadow |
| Brass | `#C9A24A` | Unhovered ring |
| Brass hover | `#E8C56B` | Hover ring |
| Brass selected | `#F2D47A` | Selected belt ring |
| Parchment | `#EADFC8` | Primary text |
| Muted | `#A8987E` | Secondary text, identifiers |
| Gold | `#D4AF37` | Counts, header, accents |
| Empty | `#6E6252` | Empty-state text/outline |
| Scrim | `#000000` at 55% | Full-screen backdrop behind panel |
| Arcane violet | `#7A5CFF` | **Reserved** for magic items, not used in v1 |

Do not introduce extra colours in v1. Hover/selected are brightness changes of
the same brass, not new hues.

### 3.7 Typography

| Role | Font | Size | Colour |
|---|---|---|---|
| Header “FIELD SATCHEL” | Cinzel | 26 | Gold |
| Header close hint | Arial | 11 | Muted |
| Section labels “PACK”, “BELT” | Arial | 11 | Muted, uppercase |
| Item name | Arial | 16 | Parchment |
| Item identifier | Arial | 9 | Muted |
| Count | Arial | 11–12 | Gold |
| Description | Arial | 11 | Parchment at 85% |
| Footer tag | Arial | 9 | Muted |
| Belt number | Arial | 9 | Muted |

**ASCII only for v1.** The font rasterizer covers codepoints 32–126. Use `x64`,
not `×64`; use `-` or `|`, not `•`. If `×`/`·` are wanted, add Latin-1 glyph
coverage first (§4.1).

### 3.8 Scaling and resize

The reference layout is 900 × 650. On resize:

```text
scale = clamp(min(width / 900, height / 650), 0.80, 1.60)
```

Recompute all pixel metrics from the reference values multiplied by `scale`, then
reposition elements and call `updateLayout(screenW, screenH)`. Do not simply
stretch via normalized sizes; the pouch diameter must stay circular.

If the window is smaller than the scaled panel, the panel may overflow. v1 does
not add scrolling; clamp the scale at 0.80 and accept overflow below 720 × 520.
Document this as a known limit rather than adding scrollbars.

### 3.9 States

| State | Trigger | Visual |
|---|---|---|
| Closed | default | No satchel elements visible; hotbar visible |
| Open, no held stack | `E` | Panel + scrim, cursor visible, player control paused |
| Pouch hover | cursor over pouch | Ring `#E8C56B`; detail panel updates |
| Pouch hover, empty | cursor over empty pouch | Ring hover + empty detail state |
| Belt selected | scroll/1–9 | Ring `#F2D47A`, pouch lifted 3 px, radial glow behind |
| Held stack | click a non-empty pouch | Stack icon + count follows cursor; origin pouch drawn empty |
| Valid drop target | holding stack and hovering pouch | Target ring `#E8C56B`; merge/swap preview is not shown in v1 |
| Invalid drop (outside panel) | click scrim/world | Stack returns to origin |
| Full inventory | drop/break with no room | Short muted message `Pack is full` near belt; no item loss |
| Death | player dies while open | Satchel force-closes, held stack returned, then death screen |

No animations in v1 beyond the selected-pouch lift and hover colour. Open/close
is instant. Do not add tweening until the loop is proven.

---

## 4. Engine reality: what exists vs. what is missing

This section is the honest prerequisite list. If a task below is skipped, the
matching visual/mechanical feature cannot work.

### 4.1 Multi-font atlas — **required for Cinzel**

**Exists**

- `UiFontAtlas` loads TTF via stb_truetype (`src/engine/UI/Engine/UiFontAtlas.cpp`).
- `UiEngine::loadFont(path, name)` supports named fonts in its API.
- `resources/fonts/Cinzel.ttf` is already in the repository.
- `UiWrapper` loads `resources/fonts/Arial.ttf` as `"default"`.

**Missing**

- The atlas rasterizes one font into a fresh pixel buffer and uploads it,
  replacing the previous atlas texture. Loading Cinzel after Arial would make
  Arial glyphs point at empty UVs (or vice versa).
- Only ASCII 32–126 is rasterized.

**Why it matters**

The header font is a core part of the visual identity. Without this change the
header falls back to Arial and the satchel loses its “field ledger” character.

**Required work**

1. Keep each `FontFace`’s `fontData` alive.
2. Rasterize all loaded faces into one shared atlas buffer before a single
   `createAtlasTexture` upload (packing cursor shared across faces).
3. Reload the atlas texture after each `loadFont`, or defer uploads until all
   fonts are loaded.
4. Optionally extend the codepoint range to Latin-1 so `×`, `·`, `é` render.
5. Load `"display" = Cinzel.ttf` and `"default" = Arial.ttf`.

**Risk:** low–medium; touches text rendering for every screen. Test main menu,
debug overlay, death screen and hotbar after the change.

### 4.2 Style-pool headroom — **required before adding item icons**

**Exists**

- 64-style pool and 1024-element table (`UiRenderer::MAX_STYLES`,
  `MAX_ELEMENTS`).
- Existing screens already consume a significant share of the 64 slots. A static
  audit shows 20 registration call sites, several inside loops (the hotbar alone
  registers 12 styles).
- An item icon needs one `RenderMode::Texture` style per distinct texture layer,
  because the layer is stored in the style, not per element.

**Missing**

- Enough free style slots for 36 pouches plus every item type’s icon.
- There is no per-element texture-layer override; `UiImage` renders vertices but
  the fragment shader reads the layer from the element’s style.

**Why it matters**

When the pool is exhausted, `registerStyle` returns an invalid slot and elements
silently draw nothing (one warning is logged). Adding a 27-slot pack on top of
the existing UI is likely to hit 64 as soon as more block/item types appear.

**Required work (choose one)**

- **Recommended:** raise `MAX_STYLES` to 256 and keep sharing non-icon styles.
  The pool is a tiny SSBO; this is a constant change, not an architecture change.
- Or add a per-element texture-layer path (new vertex attribute or a second
  per-element SSBO) and use one shared texture style. Larger change, better long
  term.

**Budget rule for v1:** 36 pouches must **share** outer/inner/hover/selected
styles. Never allocate a style per slot. Only item icons are per-item-type.

### 4.3 Rounded rect / circle support — **exists, with a caveat**

**Exists**

- `RenderMode::RoundedRect` with SDF anti-aliasing and a border (`color2`)
  in `resources/shaders/ui.frag`.
- `UiStyle::cornerRadius` and `borderWidth`.

**Caveat**

- Radius and border width are in **normalized quad UV**, not pixels. A square
  element with `cornerRadius = 0.5` is a circle; a wide element with the same
  value gets elliptical corners. Borders are fractions of the quad.
- A rounded rect cannot also use a linear gradient: `GradientLinear` ignores the
  SDF, so applying it to the panel would produce square corners and bleed
  outside the rounded edge.

**Consequence for this design**

- Pouches must be square elements.
- The panel background is either solid `#1A140F`, or the engine gains a
  `RoundedGradient` mode. See §4.7.
- Pouch ring is a single solid brass border. A two-tone metal ring needs a second
  nested pouch element; treat it as polish, not v1.

### 4.4 Hover events — **partially missing**

**Exists**

- `UiWrapper::onMouseMove` updates `UiButton::setHovered` and marks the style
  dirty (Renderer thread, under `uiMutex_`).
- `UiButton` has normal/hover style indices.

**Missing**

- No hover callback and no hovered-slot state exposed to game code. The detail
  panel cannot know which pouch the cursor is over.
- `UiWrapper::onKey` is currently a no-op, so no shift state is available to UI
  click handlers.

**Required work**

1. Add `UiButton::setOnHover(std::function<void(bool)>)` or expose an atomic
   `hoveredSlot` in the inventory overlay, updated from the hovered button.
2. Have the game-side overlay read that atomic in `tick()` and update the detail
   panel under `UiGuard`.
3. Add shift tracking (`UiWrapper` or `InputSystem`) so shift-click can be
   distinguished. Click callbacks run on the Renderer; the modifier must be a
   POD/atomic value, not a captured game pointer.

**Threading rule:** hover writes happen on the Renderer; the detail panel is
mutated on GameLogic under `UiGuard`. Use atomics for the slot index, never a
raw shared struct.

### 4.5 Cursor-held stack — **missing**

**Exists**

- Scroll/selection and UI hit testing.
- `UiWrapper::onMouseMove` receives cursor coordinates.
- Elements are drawn in registration order, so a held-stack element can be
  registered last and painted on top.

**Missing**

- No “element follows cursor” concept, and no exposed last-mouse position.
- `WorldScreen::onMouseButton` receives clicks on GameLogic but does not receive
  cursor coordinates on that thread; UI buttons get them on the Renderer.

**Required work (choose one)**

- Add `UiWrapper::getLastMouse()` (atomic float pair) and update the held-stack
  element position in the overlay’s `tick()` under `UiGuard`. Accept one frame of
  lag.
- Or add a dedicated `UiCursorFollower` updated inside `onMouseMove`, which is
  smoother but introduces a UI-engine concept.

**v1 fallback if time-boxed:** “tap-to-move” — click a stack to select it
(highlighted origin), click a destination to move/swap. This avoids cursor
following entirely and is still usable. The design in §3.9 prefers the
cursor-held stack; treat tap-to-move as an explicitly approved fallback, not a
silent substitution.

### 4.6 Overlay, clicks, threading — **exists**

**Exists**

- `UiOverlay` lifecycle: `init`, `cleanup`, `tick`, `resize`.
- `UiGroup::setVisible` and add/remove from wrapper.
- `UiGuard` locks the shared UI for GameLogic-side mutation.
- `UiWrapper::registerButtonHandler` runs on the Renderer, and the existing
  `Kingscraft::registerUICallbacks` pattern posts `MessageBus` work to
  GameLogic.
- `ActionRouter` + `BindingRegistry` contexts with priority-based suppression.
- `InputSystem::setCaptured(false)` stops `PlayerController::tick` (movement,
  gravity, look), matching the debug-capture approach.
- `UiHotbarOverlay` already demonstrates texture icons, atomic selection and
  `refresh()` after registry reload.
- Block textures expose `getTextureBaseOffset()` and model quads for icons.

**Use these patterns; do not invent new ones.**

### 4.7 Rounded panel gradient — **optional engine addition**

**Exists**

- `GradientLinear` (no radius).
- `RoundedRect` (solid fill + border).

**Missing**

- A style that combines SDF rounding with a linear gradient.

**Why it matters**

The intended panel is a subtle top-to-bottom leather gradient. Without the new
mode, use a solid `#1A140F` panel; it still reads correctly but is flatter.

**Required work (if approved)**

- Add `RenderMode::RoundedGradient` in `UiStyle.hpp`.
- In `ui.frag`, compute the SDF exactly as `RoundedRect`, mix `color1 → color2`
  by `inUv.y`, then apply border handling.
- Bump/clear the pipeline cache if the shader hash changes (the cache validator
  will invalidate stale entries automatically).
- Keep `color2` semantics distinct from border colour; use an explicit mode so
  existing rounded rects are unaffected.

**Recommendation:** do this after the layout is proven. It is polish, not a
blocker.

### 4.8 Audio feedback — **missing**

No audio subsystem exists. Do not promise pickup/place sounds in v1. Add a
placeholder in the design backlog only.

### 4.9 UI materials / painted leather — **missing**

**Exists**

- Procedural solid, linear gradient, radial gradient, rounded rect, font.
- Block texture array sampling.

**Missing**

- Sampling an arbitrary UI texture or a 9-slice frame. `RenderMode::Texture`
  indexes the **block** texture array only.

**Consequence**

v1 is **procedural**: flat/gradient leather, brass borders, no painted
stitching, no leather grain, no illustrated buckles. That is acceptable and
distinct, but it is not concept-art quality.

If a painted frame is wanted later, add a UI texture/atlas path (separate
sampler + texture array or atlas) and author a 9-slice satchel frame. Do not
block v1 on art.

---

## 5. Asset and decision checklist (before coding)

These are the inputs that cannot be inferred from code.

### 5.1 Required decisions

- [ ] **Art direction for v1:** procedural (recommended) or wait for painted
      textures.
- [ ] **Stack size:** recommend 64 for all block items in v1; per-item limits
      later.
- [ ] **Full inventory on block break:** recommend “do not break, show Pack is
      full” to avoid item loss. Alternative: break and drop later. Pick one.
- [ ] **Held stack on close:** recommend “return to origin, else first free, else
      refuse to close with a Pack is full message”. Pick one.
- [ ] **Does opening the satchel pause simulation?** Recommend no in v1, but
      player control is disabled and the cursor is freed. Single-player only.
- [ ] **Player data location:** recommend a separate `world/players/player.kcp`
      rather than growing `world.kcw`. See §7.
- [ ] **Persistence identity:** store canonical item names such as
      `kingscraft:stone` in a file-local palette and refer to them by compact
      slot indices; include a format version.
- [ ] **Cinzel licence:** confirm the bundled font may ship in your distribution
      (Cinzel is generally OFL; verify the exact file/licence before release).

### 5.2 Optional visual references (needed only for painted style)

If you want the painted version later, provide:

- [ ] 2–3 reference images of an open leather field satchel / map case, at least
      1024 px on the long edge (leather grain, stitching, brass buckles).
- [ ] 1–2 references for aged brass hardware (colour and highlight behaviour).
- [ ] A one-paragraph mood note: rugged explorer vs. aristocratic occult vs.
      military surveyor.
- [ ] (Optional) a rough sketch of panel proportions; not required, the layout in
      §3 is already authoritative.
- [ ] One-line flavour text for each item, ASCII-only, max ~90 characters.
- [ ] Approval of the palette in §3.6, or replacement hex values.

### 5.3 Item content requirements

- [ ] Every placeable block that should be collectable has an item entry.
- [ ] Decide which blocks are **not** collectable in v1 (candidate: water).
- [ ] Confirm the display name for each item (e.g. `Stone`, `Forest Grass`).
- [ ] Confirm the one-line description for each item.
- [ ] Confirm icon face: use the block model’s `PosX` side, matching the current
      hotbar. Top-face icons would need a separate decision.

### 5.4 Engine work that must be approved

- [ ] Multi-font atlas (§4.1) — required for the Cinzel header.
- [ ] Style pool increase to 256 (§4.2) — strongly recommended; treat as
      required before item icons scale.
- [ ] Hover callback + shift state (§4.4) — required for detail panel and
      shift-click.
- [ ] Cursor follower or approved tap-to-move fallback (§4.5).
- [ ] Optional `RoundedGradient` (§4.7) — polish only.

---

## 6. Mechanics specification

### 6.1 Data model

```text
Item
  identifier : string      canonical name, e.g. "kingscraft:stone"
  displayName : string
  description : string     one ASCII line
  maxStack : u16           v1: 64 for all block items
  iconTextureLayer : int   resolved from the block model at registry load
  placeBlock : optional block key
  collectable : bool

ItemStack
  itemIdentifier : string  empty = no item; canonical registered name otherwise
  count : u16              0 = empty, 1..maxStack otherwise

Inventory
  belt[9] : ItemStack       indices 0..8
  pack[27] : ItemStack      indices 0..26
  selectedBelt : u8         0..8
  heldStack : ItemStack     UI/modal state, not persisted while held
```

Rules:

- An empty slot is `itemIdentifier.empty()` or `count == 0`; normalize both to
  empty.
- Never store a count above `maxStack`; overflow must go to another slot or be
  rejected with a visible message.
- Item registry is derived from the block registry in v1. Items that are not
  blocks (tools, food) are out of scope.
- Do not store pointers to registry entries in saved data. Persist distinct
  canonical item identifiers in a file-local palette, refer to those names by
  compact slot indices, and resolve names through the registry when needed.
- The block registry may reload (F10). Item icons and names must refresh without
  losing inventory contents. Rebuild icon styles in the same place
  `UiHotbarOverlay::refresh` is triggered.

### 6.2 Slots and hotbar

- Belt is the hotbar. There is exactly one 9-slot belt, not a separate hotbar
  array plus an inventory array.
- Pack is 27 slots. Total 36.
- When the satchel is closed, the belt row remains visible at the bottom of the
  world screen (existing hotbar position or the new pouch style — see §8,
  decision D1).
- `1`–`9` and mouse wheel select belt slots while closed, preserving current
  behaviour.
- Selection is atomic because the Renderer reads it; follow the existing
  `std::atomic<int> selectedSlot_` pattern.
- Empty selected belt slot: placement does nothing. Do not fall back to another
  slot.

### 6.3 Pick up / place / swap

Held-stack model (preferred):

1. Click a non-empty pouch → the whole stack becomes `heldStack`; the origin
   pouch becomes empty.
2. Click an empty pouch → place the whole held stack there; clear held.
3. Click a non-empty pouch of the **same item** → merge up to `maxStack`; keep
   the remainder held.
4. Click a non-empty pouch of a **different item** → swap held with the slot.
5. Click the origin pouch again → return held there.
6. Click outside the panel (scrim or world) → return held to origin; if origin is
   occupied, first free belt slot, then first free pack slot; if none, keep held
   and show `Pack is full`.
7. Close with a held stack → same return policy as (6). Do not destroy items.

Tap-to-move fallback (only if approved):

1. Click a stack → it becomes the selected source; origin is highlighted.
2. Click a destination → move/merge/swap using the same rules.
3. Click the source again or press Esc → cancel.

Not in v1:

- right-click split / place-one;
- drag previews, ghost stacks, or merge-count tooltips;
- sorting buttons, auto-stack buttons, search;
- dropping items into the world.

### 6.4 Shift-click

- Shift-click a belt stack → move to the first pack slot that can accept it
  (top up a partial same-item stack first, then first empty).
- Shift-click a pack stack → move to the first belt slot with the same rules.
- If nothing can accept it, leave the stack in place and show `Pack is full`.
- Shift state must come from a thread-safe source (§4.4); never read
  `InputSystem` from the Renderer or UI callback.

### 6.5 Opening, closing, input capture

- New action `Action::OpenInventory`, bound to `Keys::E` in the world context.
- Opening:
  - creates a high-priority UI context (`world-inventory`, priority 100) with
    `Escape` and `E` bound to close;
  - `enableRawKeyChar(ui)` on the overlay if a focused text field needs typing
    (raw key/char is UI-owned, not a binding-context toggle);
  - `Kingscraft::setCursorType(CursorType::Arrow)` (or another visible shape),
    which updates GLFW and fires `CursorTypeChangeEvent` so `WorldScreen` syncs
    Player/Camera via `Player::onCursorTypeChanged`;
  - shows the overlay, sets `wasOpen`.
- Closing reverses all of the above via `refreshCursor()`, which restores
  `CursorType::Disabled` unless the debug overlay or death screen still needs
  a visible cursor.
- Esc while open must **close the satchel**, not destroy the world. The existing
  `world` context binds Esc to `OpenPauseMenu` at priority 10; the higher-priority
  inventory context shadows it (verified suppression rule in
  `InputSystem::isSuppressed`).
- Clicking world/place/break while open must be ignored. `WorldScreen::
  onMouseButton` checks `inventoryOpen_` before raycasting.
- Death while open: return held stack, close satchel, release UI context, then let
  the death screen take the cursor.
- Do not open while dead. If `E` is pressed while dead, ignore it.

### 6.6 Block break → item

- `PlayerBlockInteractionListener::onBlockBreak` currently sets air and remeshes.
- New flow:
  1. resolve the block’s item mapping;
  2. if not collectable, just break;
  3. if collectable, attempt to add one item to the inventory;
  4. if the inventory cannot accept it, **do not break** and show `Pack is
     full` (recommended). If the alternative decision is chosen, break and record
     an overflow/drop for a later item-entity system.
- Adding an item: top up a partial stack of the same item (belt first, then pack),
  then first empty slot (belt first, then pack).
- No item entities in v1.

### 6.7 Block place → consume item

- Placement requires a non-empty selected belt slot whose item maps to the block
  being placed.
- Consume exactly one after a successful placement, not before. If placement is
  rejected (inside player, out of bounds, no adjacent support if that rule
  exists), do not consume.
- After consumption, update the hotbar icon/count immediately (same tick).
- Existing placement currently uses the hardcoded block from the hotbar; replace
  that source with the selected stack’s item mapping.

### 6.8 Hotbar UI changes

- Replace `slotBlocks_[9]` hardcoded block list with items from the inventory
  belt.
- Each slot shows: pouch background, optional icon, optional count (hide count
  when 1), number 1–9.
- Empty slot: empty pouch, muted number, no icon/count.
- Selected slot: current selection style or the new selected pouch style.
- `refresh()` after registry reload rebuilds item names/icons and re-resolves
  `iconTextureLayer`; it must not change inventory contents.
- Remove the hardcoded grass/dirt/stone/sand/sandstone/gravel/water list. Starter
  items, if desired, are granted explicitly at new-world creation, not baked into
  the UI.

### 6.9 Persistence

Recommended: `world/players/player.kcp`, separate from `world.kcw`.

Why separate:

- inventory changes frequently; `world.kcw` is world identity/metadata;
- future multiplayer has one file per player;
- corruption of player data must not invalidate the world;
- `docs/world-format.md` already reserves `world/players/` as future scope.

Proposed v1 layout (little-endian, explicit fields, magic + version):

```text
magic          4 bytes   "KCP\x01"
formatVersion  u16       from common/Versions.hpp
headerSize     u16
selectedBelt   u8
reserved       u8[3]
slotCount      u16       36
itemNameCount  u16
for each distinct item name:
  nameLength   u16
  name         bytes     canonical registered identifier, e.g. "kingscraft:stone"
for 36 slots:
  itemNameIndex u16      0xffff = empty; otherwise index into item-name palette
  count        u16       0 = empty
```

- Slot order: belt 0–8, then pack 0–26.
- Write atomically (temp file + rename) like other serializers; see
  `WorldMetadataTemplate` for the existing pattern.
- Load on world load; on missing/corrupt file, start with an empty inventory and
  log a warning. Do not delete the world.
- Save on world save/shutdown and when the satchel closes (cheap, 36 slots).
- No legacy migration and no reuse of `world.kcw`.
- Add the format version to `common/Versions.hpp` and document it in
  `docs/world-format.md` once implemented.
- Held stack is **not** persisted; resolve it before saving.

Alternative (not recommended): extend `world.kcw`. It couples player state to
world metadata and makes future multiplayer harder.

### 6.10 Corrupt/edge cases

| Case | Behaviour |
|---|---|
| `player.kcp` missing | Empty inventory, no error spam |
| Bad magic/version/size | Empty inventory + warning |
| Count > maxStack | Clamp and log |
| Unknown item name | Drop that slot to empty + log (registry changed) |
| Duplicate/over-cap stack | Normalize on load |
| Inventory full on break | Do not break; `Pack is full` |
| Inventory full on close with held stack | Keep satchel open; `Pack is full` |
| Registry reload changes icon layers | Refresh icons, keep canonical item names |
| Window resize | Rescale all metrics; clamp scale |
| Death while open | Return held, close, then death screen |
| Debug mode + inventory | Inventory closes first on Esc; do not fight over cursor |
| Alt-tab / focus loss | No special handling in v1; leave inventory open |

### 6.11 Threading contract

- Inventory data lives on GameLogic (owned by `World` or the player).
- UI elements live in the shared `UiWrapper`; mutate from GameLogic only under
  `UiGuard`.
- Mouse hover and clicks arrive on the Renderer. Click handlers must only post
  `MessageBus` messages to GameLogic; they must not touch inventory data.
- Selection/hover values shared with the Renderer are atomics.
- Never store a `World*`, `Inventory*`, or registry pointer inside a UI callback.
  Resolve through `Runtime::get()` on the target thread, matching
  `Kingscraft::registerUICallbacks`.

---

## 7. Persistence decision record

**Decision:** separate player file, `world/players/player.kcp`.
**Status:** proposed, not implemented.
**Consequences:**

- new serializer and format version;
- world load must load player data after metadata/chunks are ready;
- world save must save player data before shutdown;
- `docs/world-format.md` gets a player-data section when the format is final.

If the project instead wants a single save file, change this section first, then
the code. Do not implement both.

---

## 8. Open decisions (resolve before Phase 2)

| ID | Question | Recommended |
|---|---|---|
| D1 | Does the closed hotbar adopt pouch visuals or stay as the current square bar? | Adopt pouch visuals in Phase 4; keep the existing bar until then |
| D2 | Where does `Pack is full` appear? | Small muted line above the belt, fades after 1.5 s (no toast system needed) |
| D3 | Show count for `1`? | No; only `> 1` |
| D4 | Can the satchel open during debug overlay? | Yes, but inventory Esc closes inventory first |
| D5 | Is `water` collectable? | No in v1 |
| D6 | Starter items on a new world? | Grant 9 stone or nothing; decide explicitly |
| D7 | Pause simulation while open? | No; disable player control only |
| D8 | Add `RoundedGradient` engine mode? | After layout is approved |
| D9 | Painted leather assets now or later? | Later; procedural v1 |

---

## 9. Planned file map

New files:

```text
src/engine/Core/Items/Item.hpp
src/engine/Core/Items/ItemStack.hpp
src/engine/Core/Items/ItemRegistry.hpp
src/engine/Core/Items/ItemRegistry.cpp
src/engine/Core/Items/Inventory.hpp
src/engine/Core/Items/Inventory.cpp
src/engine/Serializer/PlayerDataSerializer.hpp
src/engine/Serializer/PlayerDataSerializer.cpp
src/engine/UI/Overlay/UiInventoryOverlay.hpp
src/engine/UI/Overlay/UiInventoryOverlay.cpp
```

Likely modified files:

```text
src/engine/Input/Action.hpp                 OpenInventory
src/engine/Core/World/WorldScreen.hpp/.cpp  overlay lifecycle, key binding, capture, click gating
src/engine/Core/World/World.hpp/.cpp        own inventory, load/save hooks
src/engine/Listener/PlayerBlockInteractionListener.cpp  drops/consume
src/engine/UI/Overlay/UiHotbarOverlay.hpp/.cpp          data-backed slots
src/engine/UI/Engine/UiFontAtlas.cpp        multi-font packing
src/engine/UI/Engine/UiRenderer.hpp         MAX_STYLES (256)
src/engine/UI/Engine/UiStyle.hpp            optional RoundedGradient
resources/shaders/ui.frag                   optional RoundedGradient
src/common/Versions.hpp                     player data version
docs/world-format.md                        player data section (after format is final)
```

Do not create a separate hotbar inventory array. The belt **is** the inventory’s
first nine slots.

---

## 10. Implementation phases and checklist

Status legend: `[ ]` not done, `[~]` partially present in the engine, `[x]` done
and verified.

### Phase 0 — Engine prerequisites

- [ ] Multi-font atlas packs Cinzel + Arial into one texture (§4.1)
- [ ] Load `"display"` = Cinzel, `"default"` = Arial
- [ ] Verify menu, debug overlay, death screen, hotbar text after font change
- [ ] Raise `UiRenderer::MAX_STYLES` to 256; verify no style exhaustion warnings
- [ ] Add hover callback or atomic hovered-slot state (§4.4)
- [ ] Add shift modifier access for UI click routing (§4.4)
- [ ] Add cursor-follow support or approve tap-to-move fallback (§4.5)
- [ ] Decide D1–D9 (§8)
- [ ] (Optional) `RoundedGradient` mode (§4.7)

### Phase 1 — Visual shell with sample data

Goal: see the real screen and iterate on look **before** data exists.

- [ ] `UiInventoryOverlay` skeleton: init/cleanup/tick/resize, `UiGroup`, scrim
- [ ] Panel background, border, header, divider, section labels
- [ ] 27 pack pouches at the exact §3.2 geometry
- [ ] 9 belt pouches at the exact §3.3 geometry
- [ ] Pouch layers: outer, inner, icon, count badge, belt number
- [ ] Selected belt glow + 3 px lift via scroll/1–9
- [ ] Hover ring change
- [ ] Detail panel static layout with sample `Stone x64`
- [ ] Empty state
- [ ] Held-stack element (sample) following cursor, painted above panel
- [ ] Open/close visibility via `E`; scrim; cursor capture; Esc closes satchel
- [ ] Resize scaling at 900×650, 1280×720, 1920×1080, 800×600
- [ ] Screenshot and review visual acceptance (§12)
- [ ] No engine style-exhaustion warnings in the log

**No inventory data is required for this phase.** Use a fixed sample array.

### Phase 2 — Item and inventory data

- [ ] `ItemStack` with normalization and max-stack rules
- [ ] `Item` metadata and item registry derived from blocks
- [ ] Block → item mapping for all collectable blocks
- [ ] `Inventory` with belt[9] + pack[27] + selectedBelt
- [ ] Add/remove/merge/swap/first-free helpers
- [ ] Unit-style tests (or a debug assertion pass) for stack edge cases
- [ ] Inventory owned by `World`, with a stable accessor
- [ ] Starter-item policy implemented per D6

### Phase 3 — Wire world gameplay

- [ ] Break block → add item, or refuse when full (§6.6)
- [ ] Place block → require and consume selected item (§6.7)
- [ ] Selected belt slot governs placement block
- [ ] Hotbar reads real inventory; empty slots render correctly
- [ ] Counts update on break/place
- [ ] Registry reload refreshes icons without losing items
- [ ] No hardcoded hotbar block list remains

### Phase 4 — Full interaction

- [ ] Pick up stack from pouch
- [ ] Place whole stack
- [ ] Merge same-item stacks up to max
- [ ] Swap different-item stacks
- [ ] Return held stack on origin click
- [ ] Return held stack on outside click / scrim click
- [ ] Return held stack on close
- [ ] Shift-click belt ⇄ pack with top-up
- [ ] `Pack is full` feedback
- [ ] Block world break/place input while open
- [ ] Death closes satchel and returns held stack
- [ ] Debug overlay cursor coexistence per D4
- [ ] Belt hotbar adopts pouch visuals per D1

### Phase 5 — Persistence

- [ ] `player.kcp` serializer with magic/version/header size
- [ ] Version added to `common/Versions.hpp`
- [ ] Load on world load; missing file → empty inventory
- [ ] Corrupt file → empty inventory + warning, world untouched
- [ ] Save on satchel close and world save/shutdown
- [ ] Unknown item names dropped safely on load
- [ ] Quit/reload round-trip verified
- [ ] `docs/world-format.md` updated with the player data format

### Phase 6 — Polish and QA

- [ ] Final typography/spacing pass against §3
- [ ] Hover/selected transition timing (only if approved; no motion in v1 base)
- [ ] Icon selection for every item (side face)
- [ ] Empty/one/max stack rendering
- [ ] 36-slot stress test (all full, all empty, mixed)
- [ ] Full-inventory break/place/close paths
- [ ] Alt-tab, resize, death, debug-mode combinations
- [ ] Check style pool headroom with all items registered
- [ ] Check element count < 1024 (expected ~170)
- [ ] Update this document’s checklist to match reality
- [ ] Remove the temporary sample-data path

---

## 11. Acceptance criteria

The satchel is “done” for v1 when all of the following are true:

1. Pressing `E` opens a centred Field Satchel with 27 staggered circular pouches
   and a 9-pouch belt, matching §3.
2. Cinzel renders the header; text is readable at 900×650 and scales cleanly to
   1920×1080.
3. Hovering a pouch updates the detail panel with icon, name, id, count and
   description; hovering empty shows the empty state.
4. Breaking a block adds its item to the inventory, preferring partial stacks and
   the belt before the pack.
5. Placing a block requires and consumes one item from the selected belt slot;
   an empty slot places nothing.
6. Breaking with a full inventory does not silently destroy the block; the
   player sees `Pack is full`.
7. Pick up, place, merge, swap, return and shift-click all behave per §6.3–6.4.
8. Closing the satchel never destroys a held stack.
9. Quitting and reloading restores belt and pack exactly, including selected
   belt slot.
10. Corrupt or missing `player.kcp` starts an empty inventory without damaging
    the world or crashing.
11. Esc closes the satchel instead of tearing down the world.
12. No UI style exhaustion or missing-glyph warnings appear during a normal
    session.
13. Death, debug mode and resize do not leave the cursor or player control in a
    broken state.

---

## 12. Visual acceptance checklist (for review)

Use this when reviewing the Phase 1 screenshot:

- [ ] Panel reads as leather + brass, not as a grey menu.
- [ ] Pouches are clearly circular and evenly spaced; short rows are centred by
      the +33 offset.
- [ ] The belt is visually separate from the pack and clearly the hotbar.
- [ ] The detail panel does not look like a second grid or a chest sidebar.
- [ ] Gold is an accent, not the dominant fill.
- [ ] Text is parchment, not pure white.
- [ ] Header is visually distinct from body text.
- [ ] Counts are legible but not louder than the item icon.
- [ ] Empty pouches look intentional, not broken.
- [ ] Hover and selected states are distinguishable at a glance.
- [ ] No square corners bleed through the “circular” pouches.
- [ ] No Minecraft-like grey slot grid, chest frame, or crafting grid.

---

## 13. Handoff notes (read this last)

If you are picking this up cold:

1. Read §4 first. Do not start the UI before the font and style-pool issues are
   resolved, or you will fight invisible failures.
2. The overlay pattern to copy is `UiHotbarOverlay` + `WorldScreen` lifecycle.
   The click pattern to copy is `Kingscraft::registerUICallbacks` (post to
   GameLogic, never mutate game data on the Renderer).
3. The safety pattern to copy is `UiGuard` + atomics for values the Renderer
   reads.
4. The belt is the inventory. Do not add a second hotbar array.
5. Icons are block-texture layers from `Block::getTextureBaseOffset()` plus the
   model’s `PosX` quad tile. Non-block items need a separate item texture path
   later.
6. All v1 text must be ASCII 32–126.
7. Pouches must be square elements with `cornerRadius = 0.5`; radius is in
   normalized UV, not pixels.
8. Share pouch styles across all 36 slots. Per-slot styles will exhaust the
   pool.
9. Keep inventory changes on GameLogic. Renderer callbacks only post messages.
10. Update the checklists in this file as work lands. If a decision in §8
    changes, change this document first, then the code.

### Definition of “handoff-ready”

A new developer can start from this document and needs no verbal explanation if:

- [ ] every §10 phase has clear entry/exit criteria (it does),
- [ ] the visual spec has exact numbers and colours (it does),
- [ ] engine blockers are listed with existence/absence (it does),
- [ ] open decisions are listed with recommendations (it does),
- [ ] the checklist reflects current reality (update it as you go).
