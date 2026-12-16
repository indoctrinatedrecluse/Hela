# Hela Roadmap

This document tracks the phased implementation plan for **Hela**, moving from a minimal Windows-first proof of concept to a full-featured native editor.

---

## Next Release (v0.2.0)
- **Integration expansion and bridge hardening:** ✅ *delivered* — Continuity's unused C ABI is now wired in: negotiated capability flags (UTF-16, callback, multi-cursor, branching-undo) surface in the panel/status, every Zep cursor is mirrored into the engine carets (`activeCursorByteOffsets()` + a vector `sync` overload), a `deltas_since` edit-activity feed and a branching undo/redo revision timeline (`undoNote`/`redoNote`/`redoAlternateNote`, reachable from the Command Palette and `hela.continuity_undo`/`_redo`) give Continuity roles beyond the notes journal, and the bridge is hardened with change-callback revision verification plus redo-branch invalidation. The Zep–Raven bridge now rejects invalid UTF-8 codepoints (surrogates / out-of-range) at the input edge. *Remaining:* continue adopting further unused Zep/Raven components (e.g. Zep split/window model, Raven node-graph/timeline/shader widgets) and deepen Continuity uses (UTF-16 mirroring path, per-revision diff gutter).
- **Cinematic background:** an animated, atmospheric Helheim backdrop behind the editor workspace.
- **Thematic installer:** a styled installer experience matching Hela's Norse-mythos identity.
- **Auto-updater:** built-in update checks and in-app release downloads.
- **License gating (possibly):** optional license validation/gating for future distribution.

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
