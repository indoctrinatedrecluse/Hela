# App-Canvas Backdrop Assets

Hela ships four **app-canvas** backdrop moods (the surface *behind* the whole IDE shell —
not the editor's own text canvas). Cycle them with the **Canvas** button in the status bar,
the **View ▸ Cycle App-Canvas Backdrop** menu item, the command palette, or the
`hela.cycle_background` script action.

| Mode | Name | What it needs |
|------|------|---------------|
| 0 | Obsidian Veil (particles) | nothing — sleek black canvas + frost/ember particles (classic) |
| 1 | Obsidian Veil (still) | nothing — sleek black canvas, no particles |
| 2 | Cinematic Helheim (video loop) | **`helheim-loop.mp4`** — a 10s seamless loop |
| 3 | Gilded Realm (still + embers) | **`helheim-still.png`** — a thematic still + gold/amber particles |

Modes 0 and 1 work out of the box. Modes 2 and 3 fall back gracefully to the obsidian base
(with a status note) until you drop the generated assets in place.

## Where to place the files

Put them exactly here (paths are relative to the working directory Hela launches from):

```
assets/backgrounds/helheim-loop.mp4     <- Cinematic (mode 2), 10s seamless loop, muted
assets/backgrounds/helheim-still.png    <- Gilded Realm (mode 3), thematic still
```

You can override either location in `hela.toml`:

```toml
[background]
mode = 0                 # 0..3, the startup mood
opacity = 0.35           # 0..1 strength of the video/still over the obsidian base
video_path = "assets/backgrounds/helheim-loop.mp4"
still_path = "assets/backgrounds/helheim-still.png"
```

## Format requirements

- **Video (mode 2):** MP4 / H.264 (+ AAC audio track is fine — Hela mutes it and never
  plays sound). Roughly **10 seconds**, and it should **loop seamlessly** (first frame ≈
  last frame). Playback uses Raven's built-in Media Foundation backend on Windows, so no
  extra codec install is needed. Recommended 1920×1080; it is stretched with COVER and
  shown at `opacity` behind a dark readability scrim, so keep it dim/moody rather than
  bright and busy.
- **Still (mode 3):** PNG (or JPEG/BMP/TGA). 1920×1080 or larger, dark and atmospheric —
  gold/amber accents read best because the Gilded Realm particles are gold/ember. It is
  shown with COVER stretch at `opacity` behind the same scrim.

## Google Flow prompts

Use these in **Google Flow** (Veo) for the cinematic loop, and any Flow/image model for the
still. Keep the palette locked to Hela's Helheim look: deep obsidian blues
(`#070B12`-ish), frost cyan, and gold/amber embers.

### Cinematic loop — `helheim-loop.mp4` (mode 2)

> **Prompt:** A seamless 10-second looping cinematic establishing shot of a vast Norse
> underworld cavern — Helheim. Slow, almost imperceptible camera drift forward through
> drifting mist and floating embers. Colossal ancient stone pillars and roots of a world
> tree fade into deep shadow. Faint cold cyan frost-glow and warm gold/amber ember motes
> suspended in the air. Very dark, moody, low-contrast obsidian-blue palette so overlaid
> text stays readable. Volumetric fog, subtle god rays, gentle particle motion. No
> characters, no text, no logos. Dark enough to sit behind a code editor. Loop-friendly:
> the ending matches the beginning with no visible cut. 16:9, slow ambient motion.
>
> **Negative prompt:** bright colors, high key lighting, fast motion, camera shake, people,
> faces, animals, text, watermark, logo, subtitles, harsh sunlight, white background,
> cartoon, oversaturation.

*Tips:* ask Flow for the shortest clip length it offers (≈8s) and treat it as ~10s; pick the
"dimmest / most atmospheric" variation; prefer a candidate whose first and last frames are
closest so the loop is seamless. If Flow can't guarantee a seamless loop, choose a clip with
very slow, low-detail motion (fog + embers) — the loop point becomes hard to see behind the
scrim and the editor.

### Thematic still — `helheim-still.png` (mode 3)

> **Prompt:** A dark, atmospheric Norse-mythology keyframe illustration for a code editor
> backdrop. The realm of Helheim: a misty underworld with silhouetted ancient stone
> arches, the faint roots of Yggdrasil, and a distant golden glow. Floating gold and amber
> embers and a few cold cyan frost motes in the foreground. Rich obsidian-blue and charcoal
> base with warm gold/amber highlights. Painterly, cinematic, low contrast in the shadows,
> plenty of empty dark space in the center for text. Ultra-wide 16:9 wallpaper. No
> characters, no text, no logos.
>
> **Negative prompt:** text, watermark, logo, UI, bright background, white, busy center,
> people, faces, oversaturated, high-key lighting, clutter, borders, frame.

*Tips:* choose the variation with the **darkest, emptiest center** (that is where the editor
sits) and the strongest gold/amber accents (they harmonize with the Gilded Realm particles).
Upscale to at least 1920×1080 before saving as `helheim-still.png`.

## After dropping the assets in

Restart Hela (or re-cycle the backdrop) and select **Cinematic Helheim** or **Gilded Realm**.
The status bar / notification will read `Cinematic loop` or `Thematic still` when the asset
loaded, or `... unavailable — obsidian fallback` if the file is missing, undecodable, or the
media backend is unavailable.
