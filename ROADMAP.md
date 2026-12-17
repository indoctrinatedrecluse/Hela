# Hela Roadmap

This document tracks the phased implementation plan for **Hela**, moving from a minimal Windows-first proof of concept to a full-featured native editor.

---

## Next Release (v0.3.0)
- **License gating (possibly):** optional license validation/gating for future distribution. *(deferred from v0.2.0)*

---

## Released (v0.2.0)
- **Integration expansion and bridge hardening:** ✅ *delivered* — Continuity's unused C ABI is now wired in: negotiated capability flags (UTF-16, callback, multi-cursor, branching-undo) surface in the panel/status, every Zep cursor is mirrored into the engine carets (`activeCursorByteOffsets()` + a vector `sync` overload), a `deltas_since` edit-activity feed and a branching undo/redo revision timeline (`undoNote`/`redoNote`/`redoAlternateNote`, reachable from the Command Palette and `hela.continuity_undo`/`_redo`) give Continuity roles beyond the notes journal, and the bridge is hardened with change-callback revision verification plus redo-branch invalidation. The Zep–Raven bridge now rejects invalid UTF-8 codepoints (surrogates / out-of-range) at the input edge. Continuity uses are deepened further: the optional `CAP_UTF16` ABI (`create_utf16`/`insert_utf16`/`snapshot_utf16`/`utf16_string_free`, resolved non-fatally so SDKs lacking them still load) drives a UTF-16 mirror-verification path that reads the engine snapshot back after each patch and confirms it decodes to the authoritative UTF-8 mirror, and a per-revision diff gutter maps recent engine deltas to their 1-based buffer lines (both surfaced in the Continuity panel). *Remaining:* continue adopting further unused Zep/Raven components — Zep's `ZepSyntaxAdorn_RainbowBrackets` adornment is now adopted (depth-colored matching brackets plus mismatched-bracket error highlighting in `HelaSyntax`); still to adopt are the Zep split/window model and Raven's node-graph/timeline/shader widgets.
- **Cinematic background:** ✅ *delivered* — four switchable app-canvas backdrop moods behind the whole IDE shell (`BackdropLayer`, `src/ui/backdrop_layer`): **Obsidian Veil** (classic black canvas + frost/ember particles), **Obsidian Veil (plain)** (black canvas, no particles), **Cinematic Helheim** (a looping, muted ~10s video played through Raven's built-in Media Foundation `VideoView` — no external codec, sound ignored, shown at a configurable opacity under a readability scrim) and **Gilded Realm** (a thematic still + flashier gold/amber particles via `ParticleOverlay::setGilded`). The backdrop is the bottom layer of the root overlay with every widget hit-test transparent, so it never disturbs UI or interactivity; the Zep editor surface alpha drops (`ZepRavenBridge::setEditorBackdropAlpha`) only when a video/still is actually showing so text stays legible, and a missing asset degrades gracefully to the obsidian base. Cycle from the status-bar **Canvas** button, View → Cycle App-Canvas Backdrop, the Command Palette, or the `hela.cycle_background` script action, persisted via new `[background]` config (`mode`, `opacity`, `video_path`, `still_path`). Google Flow prompts and asset placement live in `assets/backgrounds/README.md`.
- **Thematic installer:** ✅ *delivered* — an Inno Setup 6 installer (`installer/hela.iss`) with a Norse-mythos "Rite of Awakening" wizard (generated Helheim side/small artwork, tinted main panel, themed welcome/finish messages), a custom-directory prompt, desktop + Start Menu shortcuts and a Control Panel uninstall entry all carrying the Hela app icon, optional (default-unchecked) pin-to-Start-Menu / pin-to-taskbar via best-effort shell verbs, and an optional post-install launch. A fixed AppId GUID shared with `src/core/version.hpp` plus `UsePreviousAppDir` let it update in place.
- **Auto-updater:** ✅ *delivered* — `UpdateService` (`src/update`) queries the latest GitHub Release over WinHTTP, streams the `-setup.exe` asset to disk with progress, and launches it silently against the registry-discerned install dir; the themed "Rite of Renewal" `UpdateDialog` (`src/ui/update_dialog`) surfaces check/download/install with release notes and a progress bar, reachable from Help → Check for Updates…, the Command Palette, and the `hela.check_updates` script action, gated by new `[update]` config (`enabled`, `check_on_startup`, `auto_download`). The editor now builds as a Windows GUI subsystem app (`WIN32_EXECUTABLE` + `/ENTRY:mainCRTStartup`) and the installer runs with suppressed UI, so neither flashes a console window.
- **Notification center:** ✅ *delivered* — the bottom-bar error indicator is now a **bell icon** that tints by worst severity and opens a Raven popup flyout reusing the full `NotificationsPanel` (summary, filter, Clear / Clear Misses, per-entry dismiss, severity pill, source, `xN` repeats badge, timestamp), live-refreshed each frame; the journal auto-clears on every startup so each session logs anew. Also fixed `BackdropLayer` coverage (`Rslot_set_fill` on base/still/video/scrim) so the app canvas actually fills the window.

---

## Phase 1: Foundation & Zep–Raven Proof of Concept
- Set up unified **CMake + Ninja** build configuration with **vcpkg** / **FetchContent**.
- Integrate **Raven** (`oscar-soirey/Raven`) as the native Win32/Vulkan application shell and **Zep** (`Rezonality/zep`) as the headless C++20 editor core.
- Wire **spdlog** for multithreaded diagnostics and **toml++** / **nlohmann/json** for initial configuration.
- Implement the **Zep–Raven Bridge**:
  - Custom Raven widget (`R_WIDGET_CUSTOM` / `raven_draw.h`) or `Rviewport` callback for rendering Zep primitives.
  - Pixel-accurate font/text measurement mapping between Raven and Zep.
  - Keyboard, mouse, scroll, resize, UTF-8/IME, and clipboard event forwarding.
  - Thread-safe synchronization between Raven's multithreaded UI and Zep's buffer state.
- Add **Catch2** / **doctest** harness for headless bridge and buffer tests.

## Phase 2: Syntax & Structural Intelligence
- Embed **Tree-sitter** (C library) for incremental AST parsing.
- Feed Tree-sitter highlight queries, code folding ranges, smart indentation, and structural text objects into Zep.
- Surface AST breadcrumbs and symbol outlines in Raven UI panels.

## Phase 3: Language Server Protocol (LSP)
- Build an async **LSP Client** using **Asio** (or **libuv**) + **nlohmann/json** / **simdjson** over stdio/pipes.
- Support diagnostics (inline squiggles + Raven diagnostics panel), autocomplete popups, hover documentation, go-to-definition, and symbol rename.

## Phase 4: Workspace, Git & Search
- Integrate **libgit2** for gutter diff indicators, inline blame, staging, and branch/status sidebars.
- Add **ripgrep** (`rg --json`) / **PCRE2** / **RE2** for fast `.gitignore`-aware project-wide search.
- Implement an in-process **fuzzy finder** (`fzy`-style scoring) backed by **efsw** filesystem watching.

## Phase 5: Embedded Terminal & Scripting
- Integrate **libvterm** + **ConPTY** (Windows, with `forkpty` kept open for POSIX) rendered inside a Raven custom widget.
- Add an extensibility/plugin layer (**LuaJIT + sol2** or **Raven Script**) for custom commands, keymaps, and editor automation.

## Phase 6: Cross-Platform Hardening
- Validate and polish Linux (X11/Wayland) and macOS (Cocoa/Metal) builds using Raven's and Zep's cross-platform backends.
