<div align="center">

# ❄️ HELA

**A Norse-mythos-themed, feature-heavy native text editor.**

[![Platform](https://img.shields.io/badge/Platform-Windows--first%20(Cross--Platform%20Ready)-0078D6?style=for-the-badge&logo=windows)](https://github.com/indoctrinatedrecluse/Hela)
[![Core](https://img.shields.io/badge/Editor%20Core-Zep%20(C%2B%2B20)-00599C?style=for-the-badge&logo=cplusplus)](https://github.com/Rezonality/zep)
[![UI](https://img.shields.io/badge/GUI%20%26%20Renderer-Raven%20(C11%20%2F%20GPU)-8A2BE2?style=for-the-badge&logo=c)](https://github.com/oscar-soirey/Raven)
[![Notes Journal](https://img.shields.io/badge/Notes%20Journal-Continuity%20(C%20ABI%20v1)-24292F?style=for-the-badge&logo=rust)](https://github.com/jatoran/continuity)
[![Build](https://img.shields.io/badge/Build-CMake%20%2B%20Ninja-064F8C?style=for-the-badge&logo=cmake)](https://cmake.org/)
[![Release](https://img.shields.io/badge/Release-v0.2.0-gold?style=for-the-badge)](https://github.com/indoctrinatedrecluse/Hela/releases/tag/v0.2.0)
[![License](https://img.shields.io/badge/License-MPL%202.0-orange?style=for-the-badge)](./LICENSE)

</div>

---

## Project Brief

**Hela** (named after the Norse ruler of Helheim) is an ambitious, feature-heavy native text editor built by uniting three complementary open-source foundations:

- **[Zep](https://github.com/Rezonality/zep)** — a lightweight, rendering-agnostic C++ text editor core providing buffer management, modal/Vim and standard keybindings, multi-cursor/selection logic, undo/redo history, search, and split-window state.
- **[Raven](https://github.com/oscar-soirey/Raven)** — a multithreaded, GPU-accelerated native C GUI framework providing OS windowing, Vulkan/Metal/WebGL rendering, layouts, sidebars, tables, node graphs, timelines, and custom draw/viewport hooks.
- **[Continuity](https://github.com/jatoran/continuity)** — a crash-safe, revision-tracked notes engine (Rust core, C ABI v1) that Hela embeds as a keystroke journal beside Zep: every accepted buffer edit is mirrored into Continuity revision tracking and persisted to a snapshot + journal owned by Hela, so notes survive crashes without manual saves.

Hela is **Windows-first** (targeting Win32, Vulkan, and ConPTY as primary targets), while keeping its architecture **cross-platform ready** for Linux and macOS through Zep's portable C++ core and Raven's multi-platform backends.

> **Hela v0.2.0** is the current release; Windows x64 archives are built by the GitHub Actions release workflow on `v*.*.*` tags. For upcoming milestones, see [ROADMAP.md](./ROADMAP.md). For release history, see [CHANGELOG.md](./CHANGELOG.md).

---

## Technology Stack

| Layer | Technology / Library | Purpose & Role in Hela |
| :--- | :--- | :--- |
| **Languages** | **C++20** & **C11** | C++20 for Zep, editor orchestration, LSP, and plugin bindings; C11 for Raven and native C dependencies. |
| **Build & Tooling** | **CMake** + **Ninja** + **GitHub Actions** | Unified mixed C/C++ build across Zep, Raven, and third-party modules (`scripts/build.ps1`, `windows-ninja` preset); the release workflow packages Windows x64 archives plus SHA-256 checksums on `v*.*.*` tags. |
| **Dependencies** | **CMake FetchContent** | Pinned, reproducible native dependencies: spdlog, nlohmann/json, toml++, Tree-sitter (+ C++ grammar), Asio, libgit2, efsw, libvterm, Lua/sol2, Catch2, and the SHA-256-verified Continuity SDK. |
| **Editor Core** | **[Rezonality/zep](https://github.com/Rezonality/zep)** | Headless text buffer, Vim/standard editing modes, cursors, selections, undo/redo, and split state, extended with `HelaSyntax` and the snippet engine. |
| **GUI & Rendering** | **[oscar-soirey/Raven](https://github.com/oscar-soirey/Raven)** | Native windowing, GPU-accelerated rendering, layouts, chrome, custom widgets (`R_WIDGET_CUSTOM` / `raven_draw.h`), and viewports (`Rviewport`). |
| **Notes Journal** | **[jatoran/continuity](https://github.com/jatoran/continuity)** (C ABI v1) | Crash-safe keystroke journal: mirrors the Zep buffer into revision-tracked engine edits with Hela-owned snapshot + journal persistence and recovery. |
| **Syntax & AST** | **Tree-sitter** + **Helheim syntax profiles/lexer** | Incremental C/C++ parsing for folds, breadcrumbs, and tokens, plus 60+ language lexer profiles registered through `HelaSyntax` for multi-language highlighting, decorators, markup, JSON/YAML/TOML/Prisma, CSS, and Markdown. |
| **LSP & Async I/O** | **Asio** + **nlohmann/json** | JSON-RPC over stdio/pipes on Asio worker threads; `LspManager` selects and runs language servers per language, syncs documents, collects diagnostics, and brokers snippet-aware completions. |
| **Git Integration** | **libgit2** + **git/gh CLI** | In-process repository status, line diffs, blame, staging, commits, and revwalk, plus `git` command output and GitHub Actions run inspection in Visual Git Studio. |
| **Search & Indexing** | **In-process C++ search** + **efsw** | Project-wide literal/ECMAScript-regex search skipping `.git`, `build`, `third_party`, and `node_modules`; fuzzy subsequence scoring and an `efsw`-watched workspace file index. |
| **Terminal** | **libvterm** + **ConPTY** (Win) / `forkpty` (POSIX) | Embedded VT100/xterm terminal emulation with scrollback and resize, rendered inside a Raven custom widget. |
| **Scripting / Plugins** | **Lua 5.4 + sol2** + **Raven Script** | Lua plugin host (`plugins/*.lua`) for commands and automation, plus Raven Script (`.rvs`) bindings for UI actions. |
| **Config & Diagnostics** | **toml++** + **nlohmann/json** + **spdlog** | `hela.toml` configuration, extension manifests/state, structured multithreaded logging, notification sink, and crash diagnostics. |
| **Testing** | **Catch2** | Headless `hela_tests` coverage for notifications, extensions, compiler/tool catalogs, syntax, LSP parsing, snippets, search, panes, Continuity, and Git exit codes. |

---

## Zep + Raven Fusion & Stack Nuances

### Why Fuse Zep and Raven?
- **No Competing Cores:** Rather than merging two full editors, Hela assigns each framework a strict responsibility—**Raven** owns the native windowing, GPU rendering, and UI chrome, while **Zep** owns the headless text buffer, editing state, and modal engine.
- **Why Zep Over Raven's Built-in Editor:** Raven includes a built-in text editor widget, but Hela intentionally replaces it with **Zep** to gain Zep's Vim/modal keybindings, split/window model, and extensible C++ buffer architecture inside Raven's richer UI shell (sidebars, tabs, command palettes, node graphs, timelines, and shaders).
- **Single-Binary Native Architecture:** Keeping the entire core in **C11 + C++20** eliminates cross-runtime FFI/IPC overhead and keeps cursor state, undo history, and syntax tokens synchronized in one process.

### Bridge (`ZepRavenBridge`) Technical Constraints
- **Custom Rendering Surface:** Zep emits abstract draw primitives that the bridge translates into Raven's `R_WIDGET_CUSTOM` (`raven_draw.h` for rectangles, lines, text, and clipping) or `Rviewport` draw callbacks (`Rviewport_set_draw_callback`).
- **Font Metrics & Pixel-Accurate Hit-Testing:** Zep relies on exact glyph/string width, line height, and ascent/descent queries for cursor placement, line wrapping, selection highlights, and mouse hit-testing. The bridge must query Raven's actual font/text-measurement APIs so Zep's layout matches what Raven renders pixel-for-pixel.
- **Threading & State Synchronization:** Raven is architected as a multithreaded GUI library, whereas Zep's buffer and window state are not inherently thread-safe across arbitrary UI threads. All Zep mutations and draw/input callbacks must be serialized on a single editor/UI thread or guarded by explicit synchronization/message queues.
- **Input, UTF-8/IME & Clipboard:** Raven's raw key events (including Vim `Esc` / `Ctrl+[` and modifier chords), UTF-8/IME character input, mouse/scroll/resize events, and OS clipboard hooks must map cleanly into Zep's input pipeline.

### Supporting Stack Decisions
- **Tree-sitter + Multi-Language Lexing:** Incremental C/C++ parsing feeds AST-backed tokens, fold ranges, and breadcrumbs into Zep, while the Helheim syntax profiles/lexer provide 60+ language grammars for languages without a bundled Tree-sitter grammar.
- **Non-Blocking LSP I/O:** A standalone **Asio** `io_context` with a work guard and dedicated worker threads manages language server child processes and stdio/pipes; **nlohmann/json** handles JSON-RPC payloads, and `LspManager` marshals diagnostics, completions, and server events back onto the UI thread via `poll()`.
- **Search & Git:** `libgit2` handles repository status, line diffs, blame, staging, commits, and history revwalk in-process, with the `git`/`gh` CLIs used for command output and GitHub Actions runs. Project search uses an in-process C++ scanner with literal/ECMAScript-regex matching plus a fuzzy subsequence scorer and an `efsw`-backed workspace file index.
- **Terminal & Scripting:** `libvterm` + Windows **ConPTY** (with `forkpty` on POSIX) renders inside a Raven custom widget. Extensibility ships both **Lua 5.4 + `sol2`** (plugins and custom commands) and **Raven Script** (`.rvs` UI actions), reloadable from the Plugins menu/command palette.
- **Diagnostics & Headless Testing:** `spdlog` provides thread-safe logging across Raven's render threads, async LSP, and watchers, feeding the notification manager and crash handlers; **Catch2** drives headless `hela_tests` for the bridge, LSP protocol parsing, extensions, syntax, snippets, search, and buffer logic without spinning up a GUI window.

### Continuity Notes Bridge (Zep ↔ Continuity ↔ Raven)
- **Tandem Roles:** **Zep** remains the editing source of truth, **Continuity** is the revision-tracked keystroke journal (`continuity_engine` C ABI v1, loaded at runtime from `continuity_engine.dll`), and **Raven** renders the `Continuity` tab, status-bar segment, and action surfaces.
- **Mirroring:** `ContinuityBridge` compares the active Zep buffer with the engine snapshot, computes a minimal single-region UTF-8 diff, and replays it through `continuity_engine_set_carets` + `continuity_engine_delete_backward` (one Unicode scalar per call) + `continuity_engine_insert_utf8`. The buffer text is extracted with Zep's internal C-string terminator stripped (`FileFlags::TerminatedWithZero`), so the journal matches the document byte-for-byte rather than what the gap buffer happens to store. Every patch is verified with `continuity_engine_snapshot_utf8`; a mismatch resyncs from the editor text. The Zep cursor byte offset is mirrored into the engine caret on keystrokes and on pure cursor moves (caret-only updates never touch the journal), and non-UTF-8 buffers are skipped with a visible status error. The Raven panel and the `continuity:rev N` status-bar segment refresh live as Zep's document generation or caret changes and whenever an interval checkpoint lands.
- **Crash Safety (Hela-owned storage):** Continuity's SDK is storage-neutral, so Hela writes an atomic `note.snapshot.json` plus an append-only `note.journal.jsonl` under `<workspace>/.hela/continuity/`. Startup replays the snapshot and journal and restores the recovered note straight into Zep: if the recovered note matches a file in the workspace, that buffer is reopened first so `Ctrl+S` writes back to the right file; otherwise the text is restored into the startup buffer so nothing is lost. If the recovered note is superseded by journaling another buffer, its bytes are archived to `recovered-<note>-rev<N>.md` and the note stays pending in the panel behind **Restore Last Note** for the rest of the session.
- **Expanded ABI use & hardening:** `ContinuityBridge` negotiates the engine capability flags (`CAP_UTF16`, `CAP_CALLBACK`, `CAP_MULTI_CURSOR`, `CAP_BRANCHING_UNDO`) and surfaces them in the panel. Every Zep cursor (main + multi-cursors) is mirrored into the engine carets via `ZepRavenBridge::activeCursorByteOffsets()` (collapsing to one caret without `CAP_MULTI_CURSOR`); a post-mutation change callback cross-checks the engine revision after each patch (anomalies are counted and shown); `continuity_engine_deltas_since` feeds an edit-activity readout (cumulative deltas plus a bounded ring of recent ones); and `continuity_engine_undo`/`redo`/`redo_alternate` drive a branching revision timeline (`Continuity: Undo/Redo Revision` in the Command Palette, `hela.continuity_undo` / `hela.continuity_redo` Raven Script actions) that time-travels the note and pushes the resulting text back into Zep. The Zep–Raven input edge rejects UTF-16 surrogate halves and out-of-range scalars so invalid UTF-8 never reaches the buffer or the journal.
- **Configuration (`hela.toml`):** `[continuity]` accepts `enabled`, `checkpoint_interval_ms` (default `2000`), and `directory` (default `.hela/continuity`). Commands: Command Palette / View menu entries, `hela.continuity_checkpoint` and `hela.continuity_restore` Raven Script actions.
- **SDK Acquisition:** CMake discovers `continuity_engine.dll` (or uses `HELA_CONTINUITY_DLL`) and otherwise downloads the pinned `sdk-v0.2.41` Windows C archive via `FetchContent` with SHA-256 verification, then copies the DLL beside `hela`. The DLL's `continuity_engine_capabilities` query reports SDK `0.1.0` / ABI `1.0` (which the panel displays as `Continuity 0.1.0`). Without the DLL the editor still builds and runs, reporting `Engine: unavailable` in the panel. See [`third_party/continuity/README.md`](./third_party/continuity/README.md) for the ABI contract.

### Extensions, Compiler Detection & Notifications
- **Extension Manager (`src/extensions/`):** 116 built-in extension packs — 57 language packs (C/C++, C#, F#, VB, Objective-C, Java, Kotlin, Scala, Groovy, JavaScript, TypeScript, Python, Rust, Go, Elixir, Erlang, Ruby, PHP, Swift, Dart, Lua, R, Julia, Haskell, Clojure, OCaml, Perl, Zig, Nim, Crystal, Pascal, Fortran, COBOL, Assembly, PowerShell, Batch, SQL, Shell, HTML, CSS/SCSS/Less, JSON, YAML, TOML, XML, Markdown, Docker, Make, CMake, Terraform/HCL, GraphQL, Protobuf, Solidity, Nix, GDScript, Bazel/Starlark, Prisma, Razor, QML) and 59 framework/technology packs — plus JSON manifests discovered from `<workspace>/extensions/` and `<workspace>/.hela/extensions/`. Manifests declare language rules (suffixes, exact file names, grammar id, LSP language id, compilers, tools, LSP servers), snippet packs and project detection markers (`detect` path + `contains` tokens). Cards show category, source and state pills (ACTIVE / MISSING COMPILER / MISSING TOOLS / NOT DETECTED / DISABLED), language/syntax/toolchain/LSP/snippet/detection tags, available/missing language servers and detected project files. The query API (`languageForPath`, `languageById`, `compilerForLanguage`, `lspServersForLanguage`, `snippetsForLanguage`, `syntaxMappings`, `extensionDetected`, `locateTool`) drives syntax highlighting, LSP startup, Mimir snippets, status-bar language info and notifications.
- **Conflict Resolution Engine:** Overlapping file patterns and conflicting language contracts resolve deterministically (priority desc, specificity desc, extension id asc) into a single winning rule per pattern/language; duplicate extension ids resolve by priority then semantic version. Every overlap is recorded as a `ConflictRecord`, surfaced in the Extensions panel and logged as a warning notification. Reload and compiler-scan requests are serialized through immutable snapshots and a UI-thread drain running inside Raven's frame callback, so concurrent queries never observe half-updated state.
- **Compiler / SDK / Tool Detection Engine:** The catalog (`src/extensions/tool_catalog.*`) covers 189 entries with kinds (`compiler`, `runtime`, `sdk`, `lsp`, `linter`, `formatter`, `build`, `tool`) and LSP launch arguments. It scans PATH (including `.cmd`/`.bat` shims on Windows), Visual Studio (`vswhere` + MSVC install trees), LLVM, MSYS2/MinGW, JDK/Adoptium/Zulu/Corretto, .NET, Go, Rust/Cargo, Node/nvm, Python, Dart/Flutter, Elixir/Erlang, Ruby, PHP, Swift, Android SDK and many install locations on a worker thread, probes version banners with timeouts, and feeds the extension manager, status bar, Extensions panel and LSP manager. Missing tools yield `MISS` notifications when they matter; opening a file whose language has no detected compiler reports the searched compiler ids.
- **Notification Manager (`src/core/notifications`):** Thread-safe editor journal with `Info`, `Warning`, `Missing`, `Error` and `Crash` severities, burst dedupe (`repeats`), unseen counter and severity colors. Supports per-entry dismissal (`dismiss`) and severity clearing (`clearBySeverity`, exposed as **Clear Misses**), plus a live case-insensitive filter over source/title/detail in the Notifications tab. Notifications arrive from explicit posts, the warn+ spdlog sink, Raven's error callback, and uncaught exceptions/`std::terminate` in `main`; the status bar shows live counts.
- **Problems Tab:** Lives in the bottom pane beside the terminal and is kept separate from Notifications — it renders live LSP `publishDiagnostics` for the active file (all languages, not just C/C++), shows the active server name and explains when a language server is unavailable.
- **Configuration (`hela.toml`):** `[extensions]` accepts `enabled`, `directory` (default `extensions`) and `scan_compilers`.

### Language, Framework & Editor Intelligence
- **Helheim Syntax Engine (`src/syntax/`):** `HelaSyntax` is a Zep syntax provider driven by a multi-language lexer (`syntax_profiles.cpp` + `syntax_lexer.cpp`) with 60+ grammar profiles covering line/block/nested comments, single/double/backtick/triple-quoted strings and escapes, numeric literals (hex/binary/floats/exponents/suffixes), keywords, types, builtins, function-call detection, decorators/annotations, Rust `#[attributes]`, C/C# preprocessors, markup tags/attributes, JSON keys, YAML/TOML/Prisma flat keys, CSS at-rules/hex colours and Markdown headings/code/links. Pattern → grammar mappings from enabled extensions are registered with Zep and re-applied whenever extensions change; opened files receive their syntax provider on load.
- **Framework & Technology Packs:** React, Angular, Vue, Svelte/SvelteKit, Astro, Next.js, Nuxt, Vite, Tailwind CSS, Bootstrap, Electron, React Native/Expo, Ionic, Node.js, Express, NestJS, Fastify, Koa, Hono, Django, Flask, FastAPI, Celery, SQLAlchemy, pytest, Gin, Echo, Fiber, Chi, gRPC, Axum, Actix Web, Rocket, Tauri, Tokio, .NET SDK, ASP.NET Core, Blazor, .NET MAUI, Unity, Spring Boot, Quarkus, Micronaut, Android, Ktor, Flutter, SwiftUI, Rails, Laravel, Symfony, Phoenix, Kubernetes/Helm, Ansible, GitHub Actions, Foundry, Hardhat, Qt/QML, Unreal Engine and PostgreSQL. Each pack carries detection markers (`package.json` dependency tokens, `go.mod` requires, `Cargo.toml` deps, `pom.xml`/Gradle tokens, `pubspec.yaml`, `mix.exs`, `Gemfile`, `composer.json`, `Chart.yaml`, `.github/workflows`, `*.csproj`, `*.razor`, `*.proto`, `foundry.toml`, `*.uproject`, compose files) and contributes framework snippets once detected.
- **Multi-Language LSP Manager (`src/lsp/lsp_manager.*`):** Starts the best available server per language from ordered extension candidates (clangd/ccls, pylsp/pyright-langserver, rust-analyzer, gopls, typescript-language-server, jdtls, omnisharp/csharp-ls, fsautocomplete, kotlin-language-server, dart `language-server --protocol=lsp`, elixir-ls, erlang_ls, solargraph/ruby-lsp, phpactor/intelephense, sourcekit-lsp, lua-language-server, zls, nimlsp, ocamllsp, perlnavigator, bash-language-server, JSON/CSS/HTML/YAML/Tailwind/Vue/Svelte/Astro/Angular/Prisma/GraphQL/Solidity/GDScript/Helm servers, taplo, terraform-ls, docker-langserver, cmake-language-server, marksman, sqls, nixd/nil). Launches `.cmd`/`.bat` shims through `cmd.exe` on Windows, advertises snippet completion support, synchronises documents with a debounced full-text `didChange`, stores `publishDiagnostics` for the Problems panel, requests completions, and queues server lifecycle events (started/missing) back onto the UI thread for notifications.
- **Mimir — Snippets & Completions (`Ctrl+Space` / Editor menu / Command Palette):** A themed modal listing language/framework snippets immediately and merging LSP completion items asynchronously, with fuzzy filtering, source pills, keyboard/mouse acceptance and snippet expansion. Typing an exact snippet prefix and pressing `Tab` expands it in place (`main` in C++, `def` in Python, `stless` in Dart, `rfc` in React, `controller` in NestJS/Spring). The snippet engine (`src/editor/snippet_engine.*`) handles `${1:default}`, `$1`, `$0`, `${1|a,b|}`, nested placeholders, `\$` escapes, `$$` literal-dollar prefixes and variables `${TM_FILENAME}`, `${TM_FILENAME_BASE}`, `${TM_FILEPATH}`, `${TM_DIRECTORY}`, `${CURRENT_YEAR}`, `${CURRENT_MONTH}`, `${CURRENT_DATE}` and `${CLIPBOARD}`, placing the cursor on the first tab stop or `$0` with selection.
- **Extension / Notification UI:** Extensions panel and modal (category pills, ACTIVE / MISSING COMPILER / MISSING TOOLS / NOT DETECTED / DISABLED states, syntax/LSP/snippet/detection tags, detected project files); Notifications tab with live filtering, per-entry dismissal and **Clear Misses**; status bar shows `language · compiler · snippets:N` plus `lsp:server diags:N` / `lsp: offline`; Problems reports the active server name.
- **Tests:** Unit coverage for the snippet engine, syntax lexers/profiles, LSP completion parsing and UTF-16 position mapping, notification dismissal/severity clearing, the 189-tool compiler/LSP catalog, and built-in language/framework catalogs, syntax mappings, LSP candidates, snippet packs and workspace detection (34 test cases total).

### Layout, Panes & Ambient Effects
- **Editor-First Layout:** Sidebar 20% / editor column 80% horizontally and editor 76% / bottom pane 24% vertically by default. Both splitters enforce that every pane stays within ±30% of its baseline share (plus pixel minimums), applied before layout every frame — including while the OS resizes the window — and window borders are never draggable pane edges. Tabs: `Files / Git / Continuity` on the left; `Terminal / Problems / Notifications / Extensions` in the bottom pane.
- **Resize Behaviour:** Labels wrap, button rows flow through Raven wrap boxes, containers clip to their bounds, scroll areas scroll via wheel with hidden scrollbars, Zep wraps long lines with its scrollbar hidden, and the terminal recomputes its PTY grid on resize.
- **Helheim Particles:** Area-scaled layered frost/ember field with parallax depth, twinkling glints, motion trails on rising embers, occasional ember gusts, drifting soft mist nebulas, a slow curl-like wind flow and a gentle pointer swirl/repulsion field. Animated from Raven's frame callback (so it keeps moving during resize loops), hit-test transparent and toggleable from View → Toggle Helheim Particles.
- **App-Canvas Backdrop (`src/ui/backdrop_layer.*`):** Four switchable moods painted on the bottom layer of the root overlay *behind* the entire IDE shell (not the editor's own text canvas) — **Obsidian Veil** (black canvas + particles), **Obsidian Veil (plain)** (black canvas, no particles), **Cinematic Helheim** (a looping, muted ~10s video played through Raven's built-in Media Foundation `VideoView`, COVER-stretched at a configurable opacity under a readability scrim, no external codec and no sound) and **Gilded Realm** (a thematic still + flashier gold/amber particles via `ParticleOverlay::setGilded`). Every backdrop widget is hit-test transparent so it never steals focus or clicks; the Zep editor surface alpha drops (`ZepRavenBridge::setEditorBackdropAlpha`) only while a video/still is showing so overlaid text stays legible, and a missing/undecodable asset or unsupported media backend degrades gracefully to the obsidian base with a status note. Cycle from the status-bar **Canvas** button, View → Cycle App-Canvas Backdrop, the Command Palette, or the `hela.cycle_background` Raven Script action. **Configuration (`hela.toml`):** `[background]` accepts `mode` (`0`–`3`, default `0`), `opacity` (default `0.35`), `video_path` (default `assets/backgrounds/helheim-loop.mp4`) and `still_path` (default `assets/backgrounds/helheim-still.png`). Google Flow generation prompts and exact asset placement are in [`assets/backgrounds/README.md`](./assets/backgrounds/README.md).

### Theme, UI Polish & Pantheon
- **Helheim Theme (`src/ui/theme.*`):** Embedded Raven theme (`Look="RavenDark"`) with obsidian panels, frost-tinted text, gold accent, status colors, syntax palette, button/checkbox styles and per-class label typography (`hero`, `title`, `section`, `eyebrow`, `muted`, etc.). Zep's editor theme mirrors the same palette (background, line numbers, cursor, syntax, search highlight colors).
- **Styled UI Primitives (`src/ui/ui_utils.hpp`):** Markdown-aware labels with escaping for dynamic text, bounded rounded cards, raised hero cards, tinted pills/tags, Lucide icon buttons and section headers. Panels and modals (Extensions, Notifications, Problems, Git Studio, Continuity, Command Palette, About, Find & Replace, Go to Line, Extensions modal, Mimir completions, Pantheon) render structured cards, chips and colored Markdown instead of plain white text.
- **Help → Pantheon...:** A five-tab repository of Norse cosmology centered on **Hela** and **Helheim**: a procedurally painted half-living/half-corpse Hela medallion, all Nine Realms with rulers/elements/runes and deity face sprites, an Aesir–Vanir genealogy chart, a custom-painted cosmological timeline, a deity gallery with face medallions and lore, and cosmology/rune tables with Edda sources. Portrait sprites are drawn entirely with Raven primitives (`src/ui/deity_portrait.*`, dataset in `src/ui/pantheon_data.*`).

### Editor QoL
- **Find & Replace (`Ctrl+F` / `Ctrl+H` / Editor menu):** Modal with literal or ECMAScript regex search, case sensitivity, whole-word matching, wrap-around, live buffer match highlights (current match emphasized), Find Next/Previous, Replace and Replace All in one undo group, regex capture expansion (`$1`..`$9`, `$&`) and invalid-pattern feedback. Engine: `src/editor/search_engine.*`; UI: `src/ui/editor_dialogs.*`.
- **Go to Line (`Ctrl+G`):** Accepts `line` or `line:column` (1-based) with validation and clamping.
- **Multi-Cursor Editing:** `Ctrl+Alt+Down/Up` adds cursors below/above, `Ctrl+Alt+D` (or `Ctrl+D` in Standard mode) adds the next occurrence of the word, `Esc` clears extra cursors. Extra cursors are shown as highlighted block markers; typing, Backspace/Delete, Enter, Tab and arrow movement apply to every cursor.
- **Line & Text Commands:** Duplicate line (`Ctrl+Shift+D`), delete line (`Ctrl+Shift+K`), move line up/down (`Alt+Up/Down`), toggle line comment (`Ctrl+/`, extension-aware prefix), trim trailing whitespace; all undoable.
- **Editor Status & Zoom:** Status bar shows 1-based `Ln/Col`, language/compiler, git state, LSP diagnostics, files, continuity revision and zoom (`Ctrl+=` / `Ctrl+-` / `Ctrl+0`).
- **Global Shortcuts:** Because Zep consumes key events before Raven's menu accelerators, the bridge dispatches essential editor shortcuts before Zep; focus returns to the editor automatically when any modal closes.

---

## Architecture (UML)

The architecture separates **Raven** (UI shell & GPU rendering), **Zep** (editing core & buffer state), the **Hela Bridge** (display adapter, font metrics, and input routing), and the editor services around them (`HelaSyntax`, `LspManager`, snippets/extensions, Continuity, Git, Search, Terminal, and scripting).

```mermaid
classDiagram
    direction TB

    class HelaApp {
        +init()
        +run()
        +frameTick()
        +shutdown()
    }

    class RavenShell {
        <<GUI & GPU Renderer>>
        +createWindow()
        +renderLayout()
        +drawCustomWidget()
        +measureText()
        +dispatchOSInput()
    }

    class ZepRavenBridge {
        <<Display & Input Adapter>>
        +drawRect()
        +drawText()
        +getFontMetrics()
        +onKeyEvent()
        +onMouseEvent()
        +syncClipboard()
    }

    class ZepCore {
        <<Editor Engine>>
        +ZepBuffer buffers
        +ZepWindow splits
        +ModalKeymaps vimAndStandard
        +UndoRedoHistory history
        +processInput()
        +renderToDisplay()
    }

    class HelaSyntax {
        <<Syntax Provider>>
        +SelectSyntaxProvider()
        +UpdateSyntax()
    }

    class ExtensionManager {
        +drainUi()
        +languageForPath()
        +snippetsForLanguage()
        +lspServersForLanguage()
        +syntaxMappings()
        +extensionDetected()
    }

    class SnippetEngine {
        <<Editor Utility>>
        +expandSnippet()
    }

    class LspManager {
        <<Async LSP Orchestrator>>
        +openDocument()
        +updateDocument()
        +requestCompletion()
        +poll()
        +diagnosticsForPath()
    }

    class LspTransport {
        <<Asio JSON-RPC>>
        +start()
        +send()
        +post()
    }

    class ContinuityBridge {
        <<Crash-safe Journal>>
        +sync()
        +checkpoint()
        +tick()
        +status()
    }

    class GitService {
        <<libgit2 + git/gh CLI>>
        +status()
        +changedFiles()
        +blameLine()
        +lineDiff()
        +fetchWorkflowRuns()
    }

    class WorkspaceSearch {
        <<efsw + in-process search>>
        +setRoot()
        +query()
        +searchProject()
    }

    class TerminalWidget {
        <<libvterm + ConPTY/forkpty>>
        +start()
        +feedBytes()
        +widget()
    }

    class ScriptHosts {
        <<Lua 5.4 + Raven Script>>
        +runString()
        +loadDirectory()
        +loadFile()
    }

    HelaApp --> RavenShell : hosts
    HelaApp --> ZepCore : owns
    HelaApp --> ExtensionManager : queries packs/snippets
    HelaApp --> LspManager : manages
    HelaApp --> ContinuityBridge : mirrors buffer
    HelaApp --> GitService : uses
    HelaApp --> WorkspaceSearch : uses
    HelaApp --> TerminalWidget : embeds
    HelaApp --> ScriptHosts : loads plugins
    HelaApp --> SnippetEngine : expands snippets
    RavenShell --> ZepRavenBridge : custom widget & input callbacks
    ZepRavenBridge --> ZepCore : translates input & metrics
    ZepCore ..> ZepRavenBridge : emits draw primitives
    ExtensionManager --> HelaSyntax : pattern → grammar mappings
    HelaSyntax --> ZepCore : syntax providers
    LspManager --> LspTransport : JSON-RPC I/O
    LspManager --> SnippetEngine : completion insertion
    ExtensionManager --> LspManager : ordered server candidates
```

---

## Credits

Hela stands on three open-source projects and would not exist without them:

- **[Zep](https://github.com/Rezonality/zep)** — C++20 editor core: buffers, modal/Vim and standard keymaps, selections, undo/redo, and display abstraction. Licensed under the MIT License.
- **[Raven](https://github.com/oscar-soirey/Raven)** — C11 native GUI framework and GPU renderer: OS windowing, layouts, widgets, and custom draw/viewport hooks. Licensed under the Apache License 2.0.
- **[Continuity](https://github.com/jatoran/continuity)** — Rust notes engine exposed over a C ABI v1, embedded by Hela as its crash-safe, revision-tracked keystroke journal. Licensed under the MIT License.

Vendored headers, binaries, and license texts live under [`third_party/`](./third_party), and the same credits are recorded in [`LICENSE`](./LICENSE).

---

## License

Licensed under the **Mozilla Public License 2.0 (MPL-2.0)** — see [LICENSE](./LICENSE) for details.
