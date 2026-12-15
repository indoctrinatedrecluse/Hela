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
