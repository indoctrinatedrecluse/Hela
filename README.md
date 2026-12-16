<div align="center">

# ❄️ HELA

**A Norse-mythos-themed, feature-heavy native text editor.**

[![Platform](https://img.shields.io/badge/Platform-Windows--first%20(Cross--Platform%20Ready)-0078D6?style=for-the-badge&logo=windows)](https://github.com/indoctrinatedrecluse/Hela)
[![Core](https://img.shields.io/badge/Editor%20Core-Zep%20(C%2B%2B20)-00599C?style=for-the-badge&logo=cplusplus)](https://github.com/Rezonality/zep)
[![UI](https://img.shields.io/badge/GUI%20%26%20Renderer-Raven%20(C11%20%2F%20GPU)-8A2BE2?style=for-the-badge&logo=c)](https://github.com/oscar-soirey/Raven)
[![Notes Journal](https://img.shields.io/badge/Notes%20Journal-Continuity%20(C%20ABI%20v1)-24292F?style=for-the-badge&logo=rust)](https://github.com/jatoran/continuity)
[![Build](https://img.shields.io/badge/Build-CMake%20%2B%20Ninja-064F8C?style=for-the-badge&logo=cmake)](https://cmake.org/)
[![License](https://img.shields.io/badge/License-MPL%202.0-orange?style=for-the-badge)](./LICENSE)

</div>

---

## Project Brief

**Hela** (named after the Norse ruler of Helheim) is an ambitious, feature-heavy native text editor built by uniting three complementary open-source foundations:

- **[Zep](https://github.com/Rezonality/zep)** — a lightweight, rendering-agnostic C++ text editor core providing buffer management, modal/Vim and standard keybindings, multi-cursor/selection logic, undo/redo history, search, and split-window state.
- **[Raven](https://github.com/oscar-soirey/Raven)** — a multithreaded, GPU-accelerated native C GUI framework providing OS windowing, Vulkan/Metal/WebGL rendering, layouts, sidebars, tables, node graphs, timelines, and custom draw/viewport hooks.
- **[Continuity](https://github.com/jatoran/continuity)** — a crash-safe, revision-tracked notes engine (Rust core, C ABI v1) that Hela embeds as a keystroke journal beside Zep: every accepted buffer edit is mirrored into Continuity revision tracking and persisted to a snapshot + journal owned by Hela, so notes survive crashes without manual saves.

Hela is **Windows-first** (targeting Win32, Vulkan, and ConPTY as primary targets), while keeping its architecture **cross-platform ready** for Linux and macOS through Zep's portable C++ core and Raven's multi-platform backends.

> For planned milestones and feature rollout details, see [ROADMAP.md](./ROADMAP.md). For release history, see [CHANGELOG.md](./CHANGELOG.md).

---

## Planned Technology Stack

| Layer | Technology / Library | Purpose & Role in Hela |
| :--- | :--- | :--- |
| **Languages** | **C++20** & **C11** | C++20 for Zep, editor orchestration, LSP, and plugin bindings; C11 for Raven and native C dependencies. |
| **Build & Tooling** | **CMake** + **Ninja** | Unified mixed C/C++ build system across Zep, Raven, and third-party modules. |
| **Dependencies** | **vcpkg** / **CMake FetchContent** | Reproducible native dependency management across Windows (primary), Linux, and macOS. |
| **Editor Core** | **[Rezonality/zep](https://github.com/Rezonality/zep)** | Headless text buffer, Vim/standard editing modes, cursors, selections, undo/redo, and split state. |
| **GUI & Rendering** | **[oscar-soirey/Raven](https://github.com/oscar-soirey/Raven)** | Native windowing, GPU-accelerated rendering, layouts, chrome, custom widgets (`R_WIDGET_CUSTOM` / `raven_draw.h`), and viewports (`Rviewport`). |
| **Notes Journal** | **[jatoran/continuity](https://github.com/jatoran/continuity)** (C ABI v1) | Crash-safe keystroke journal: mirrors the Zep buffer into revision-tracked engine edits with Hela-owned snapshot + journal persistence and recovery. |
| **Syntax & AST** | **Tree-sitter** | Fast, incremental C parsing for syntax highlighting, code folding, smart indentation, breadcrumbs, and structural text objects. |
| **LSP & Async I/O** | **Asio** (or **libuv**) + **nlohmann/json** / **simdjson** | Asynchronous JSON-RPC communication over stdio/pipes with language servers for diagnostics, completions, hover, and go-to-definition. |
| **Git Integration** | **libgit2** | In-process Git status, gutter diff markers, inline blame, staging, and branch inspection. |
| **Search & Indexing** | **ripgrep** (`rg --json`) / **PCRE2** / **RE2** + **efsw** | `.gitignore`-aware project-wide regex search, fuzzy file finding, and background filesystem watching. |
| **Terminal** | **libvterm** + **ConPTY** (Win) / `forkpty` (POSIX) | Embedded terminal emulation rendered inside a Raven custom widget. |
| **Scripting / Plugins** | **LuaJIT + sol2** *or* **Raven Script** | Extensibility layer for user commands, keymaps, and editor automation. |
| **Config & Telemetry** | **toml++** (or **nlohmann/json**) + **spdlog** | Human-friendly configuration/theming and structured multithreaded logging. |
| **Testing** | **Catch2** (or **doctest**) | Headless unit and integration testing for the Zep–Raven bridge, LSP client, and buffer logic. |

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
- **Tree-sitter Over Regex-Only Highlighting:** Incremental C parsing feeds AST-backed syntax tokens, code folding, smart indentation, breadcrumbs, and structural text objects directly into Zep.
- **Non-Blocking LSP I/O:** `asio` or `libuv` manages language server child processes, stdio pipes, and timers off the UI thread, paired with `nlohmann/json` (ergonomics) or `simdjson` (high-throughput parsing for large payloads).
- **Search & Git:** `libgit2` runs in-process for gutter diffs, blame, and branch state; project-wide search pairs `efsw` (or OS-native watchers) and an in-process `fzy`-style fuzzy scorer with either `ripgrep` (`rg --json`) or worker-thread `PCRE2`/`RE2`.
- **Terminal & Scripting Trade-offs:** `libvterm` + Windows **ConPTY** (keeping `forkpty` open for POSIX) renders inside a Raven custom widget. For extensibility, **Raven Script** (built into Raven) will be evaluated before introducing **LuaJIT + `sol2`** so we avoid redundant scripting runtimes unless needed.
- **Diagnostics & Headless Testing:** `spdlog` provides thread-safe logging across Raven's render threads, async LSP, and watchers; `Catch2` / `doctest` enables headless testing of the bridge, LSP protocol, and buffer logic without spinning up a GUI window.

### Continuity Notes Bridge (Zep ↔ Continuity ↔ Raven)
- **Tandem Roles:** **Zep** remains the editing source of truth, **Continuity** is the revision-tracked keystroke journal (`continuity_engine` C ABI v1, loaded at runtime from `continuity_engine.dll`), and **Raven** renders the `Continuity` tab, status-bar segment, and action surfaces.
- **Mirroring:** `ContinuityBridge` compares the active Zep buffer with the engine snapshot, computes a minimal single-region UTF-8 diff, and replays it through `continuity_engine_set_carets` + `continuity_engine_delete_backward` (one Unicode scalar per call) + `continuity_engine_insert_utf8`. The buffer text is extracted with Zep's internal C-string terminator stripped (`FileFlags::TerminatedWithZero`), so the journal matches the document byte-for-byte rather than what the gap buffer happens to store. Every patch is verified with `continuity_engine_snapshot_utf8`; a mismatch resyncs from the editor text. The Zep cursor byte offset is mirrored into the engine caret on keystrokes and on pure cursor moves (caret-only updates never touch the journal), and non-UTF-8 buffers are skipped with a visible status error. The Raven panel and the `continuity:rev N` status-bar segment refresh live as Zep's document generation or caret changes and whenever an interval checkpoint lands.
- **Crash Safety (Hela-owned storage):** Continuity's SDK is storage-neutral, so Hela writes an atomic `note.snapshot.json` plus an append-only `note.journal.jsonl` under `<workspace>/.hela/continuity/`. Startup replays the snapshot and journal and restores the recovered note straight into Zep: if the recovered note matches a file in the workspace, that buffer is reopened first so `Ctrl+S` writes back to the right file; otherwise the text is restored into the startup buffer so nothing is lost. If the recovered note is superseded by journaling another buffer, its bytes are archived to `recovered-<note>-rev<N>.md` and the note stays pending in the panel behind **Restore Last Note** for the rest of the session.
- **Configuration (`hela.toml`):** `[continuity]` accepts `enabled`, `checkpoint_interval_ms` (default `2000`), and `directory` (default `.hela/continuity`). Commands: Command Palette / View menu entries, `hela.continuity_checkpoint` and `hela.continuity_restore` Raven Script actions.
- **SDK Acquisition:** CMake discovers `continuity_engine.dll` (or uses `HELA_CONTINUITY_DLL`) and otherwise downloads the pinned `sdk-v0.2.41` Windows C archive via `FetchContent` with SHA-256 verification, then copies the DLL beside `hela`. The DLL's `continuity_engine_capabilities` query reports SDK `0.1.0` / ABI `1.0` (which the panel displays as `Continuity 0.1.0`). Without the DLL the editor still builds and runs, reporting `Engine: unavailable` in the panel. See [`third_party/continuity/README.md`](./third_party/continuity/README.md) for the ABI contract.

### Extensions, Compiler Detection & Notifications
- **Extension Manager (`src/extensions/`):** Built-in language packs (C/C++, Python, Rust, Go, C#, Java, JavaScript/TypeScript, Zig) plus JSON manifests discovered from `<workspace>/extensions/` and `<workspace>/.hela/extensions/` (`<dir>/extension.json` or a loose `*.json`). Each manifest declares language rules — file suffixes, exact file names, tree-sitter grammar id, LSP language id, compiler ids and optional tools — and can be toggled from the Extensions panel. The query API (`languageForPath`, `languageById`, `compilerForLanguage`, `locateTool`) drives Zep/Tree-sitter parsing, LSP `didOpen`, status-bar language info and missing-toolchain notifications.
- **Conflict Resolution Engine:** Overlapping file patterns and conflicting language contracts resolve deterministically (priority desc, specificity desc, extension id asc) into a single winning rule per pattern/language; duplicate extension ids resolve by priority then semantic version. Every overlap is recorded as a `ConflictRecord`, surfaced in the Extensions panel and logged as a warning notification. Reload and compiler-scan requests are serialized through immutable snapshots and a UI-thread drain running inside Raven's frame callback, so concurrent queries never observe half-updated state.
- **Compiler Detection Engine:** Scans PATH, Visual Studio (vswhere + MSVC install tree), LLVM, MSYS2/MinGW, JDK, Go, Rust, Node, Python and WinGet locations on a worker thread, probes version banners with timeouts, and publishes executable paths/versions to the extension manager, status bar and Extensions panel. Missing tools yield `MISS` notifications when they matter (clangd missing disables the C/C++ LSP; opening a file whose language has no detected compiler reports the searched compiler ids).
- **Notification Manager (`src/core/notifications`):** Thread-safe editor journal with `Info`, `Warning`, `Missing`, `Error` and `Crash` severities, burst dedupe (`repeats`), unseen counter and severity colors. Notifications arrive from explicit posts, the warn+ spdlog sink, Raven's error callback, and uncaught exceptions/`std::terminate` in `main`. The bottom-pane **Notifications** tab lists entries; the status bar shows live counts.
- **Problems Tab:** Lives in the bottom pane beside the terminal and is kept separate from Notifications — it renders live LSP `publishDiagnostics` for the active file and explains when the language server is unavailable.
- **Configuration (`hela.toml`):** `[extensions]` accepts `enabled`, `directory` (default `extensions`) and `scan_compilers`.

### Layout, Panes & Ambient Effects
- **Editor-First Layout:** Sidebar 20% / editor column 80% horizontally and editor 76% / bottom pane 24% vertically by default. Both splitters enforce that every pane stays within ±30% of its baseline share (plus pixel minimums), applied before layout every frame — including while the OS resizes the window — and window borders are never draggable pane edges. Tabs: `Files / Git / Continuity` on the left; `Terminal / Problems / Notifications / Extensions` in the bottom pane.
- **Resize Behaviour:** Labels wrap, button rows flow through Raven wrap boxes, containers clip to their bounds, scroll areas scroll via wheel with hidden scrollbars, Zep wraps long lines with its scrollbar hidden, and the terminal recomputes its PTY grid on resize.
- **Helheim Particles:** Area-scaled frost/ember field with parallax depth, twinkle and soft halos, animated from Raven's frame callback (so it keeps moving during resize loops), hit-test transparent and toggleable from View → Toggle Helheim Particles.

---

## Planned Architecture (UML)

The architecture strictly separates **Raven** (UI shell & GPU rendering), **Zep** (editing core & buffer state), the **Hela Bridge** (display adapter, font metrics, and input routing), and **Async Background Services** (Tree-sitter, LSP, Git, Search, Terminal).

```mermaid
classDiagram
    direction TB

    class HelaApp {
        +init()
        +runEventLoop()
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

    class ServiceBus {
        <<Async Worker Pool>>
        +Asio / libuv Event Loop
        +dispatchToUIThread()
    }

    class TreeSitterService {
        +parseIncremental()
        +queryHighlights()
        +getFolds()
    }

    class LspClient {
        +startServer()
        +sendJsonRpc()
        +handleDiagnostics()
        +requestCompletion()
    }

    class GitAndSearchService {
        +libgit2StatusAndDiff()
        +ripgrepSearch()
        +fuzzyIndex()
        +efswWatch()
    }

    class TerminalAndScript {
        +libvtermConPTY()
        +luaOrRavenScript()
    }

    HelaApp --> RavenShell : hosts
    HelaApp --> ZepCore : owns
    HelaApp --> ServiceBus : manages
    RavenShell --> ZepRavenBridge : custom widget & input callbacks
    ZepRavenBridge --> ZepCore : translates input & metrics
    ZepCore ..> ZepRavenBridge : emits draw primitives
    ZepCore <--> ServiceBus : async requests & buffer updates
    ServiceBus --> TreeSitterService
    ServiceBus --> LspClient
    ServiceBus --> GitAndSearchService
    ServiceBus --> TerminalAndScript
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
