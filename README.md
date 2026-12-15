<div align="center">

# ❄️ HELA

**A Norse-mythos-themed, feature-heavy native text editor.**

[![Platform](https://img.shields.io/badge/Platform-Windows--first%20(Cross--Platform%20Ready)-0078D6?style=for-the-badge&logo=windows)](https://github.com/indoctrinatedrecluse/Hela)
[![Core](https://img.shields.io/badge/Editor%20Core-Zep%20(C%2B%2B20)-00599C?style=for-the-badge&logo=cplusplus)](https://github.com/Rezonality/zep)
[![UI](https://img.shields.io/badge/GUI%20%26%20Renderer-Raven%20(C11%20%2F%20GPU)-8A2BE2?style=for-the-badge&logo=c)](https://github.com/oscar-soirey/Raven)
[![Build](https://img.shields.io/badge/Build-CMake%20%2B%20Ninja-064F8C?style=for-the-badge&logo=cmake)](https://cmake.org/)
[![License](https://img.shields.io/badge/License-MPL%202.0-orange?style=for-the-badge)](./LICENSE)

</div>

---

## Project Brief

**Hela** (named after the Norse ruler of Helheim) is an ambitious, feature-heavy native text editor built by uniting two complementary open-source foundations:

- **[Zep](https://github.com/Rezonality/zep)** — a lightweight, rendering-agnostic C++ text editor core providing buffer management, modal/Vim and standard keybindings, multi-cursor/selection logic, undo/redo history, search, and split-window state.
- **[Raven](https://github.com/oscar-soirey/Raven)** — a multithreaded, GPU-accelerated native C GUI framework providing OS windowing, Vulkan/Metal/WebGL rendering, layouts, sidebars, tables, node graphs, timelines, and custom draw/viewport hooks.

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

## License

Licensed under the **Mozilla Public License 2.0 (MPL-2.0)** — see [LICENSE](./LICENSE) for details.
