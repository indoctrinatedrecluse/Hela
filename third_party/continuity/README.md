# Continuity (vendored C ABI header)

[Continuity](https://github.com/jatoran/continuity) is a Markdown notes editor whose
storage-neutral Rust engine ships as an embeddable SDK. Hela consumes the
**C ABI v1** surface (`continuity_engine.h` + `continuity_engine.dll`) as a
keystroke journal that runs in tandem with Zep (editing core) and Raven (UI).

## Provenance

| Item | Value |
| :--- | :--- |
| Upstream | https://github.com/jatoran/continuity |
| SDK release | `sdk-v0.2.41` |
| ABI | major `1`, minor `0` (`CONTINUITY_ENGINE_ABI_MAJOR`) |
| Header | `crates/c_api/include/continuity_engine.h` (verbatim copy) |
| License | MIT (see `LICENSE`, copyright Continuity contributors) |

> Note: the `sdk-v0.2.41` DLL reports `sdk_major=0, sdk_minor=1, sdk_patch=0` from
> `continuity_engine_capabilities` (matching upstream's own packed consumer fixture),
> while the header's `CONTINUITY_ENGINE_SDK_VERSION` string is `"0.2.41"`. Hela
> displays the negotiated capabilities as `0.1.0 (ABI 1.0)` and gates on ABI major 1.
| Windows archive | `continuity-engine-c-0.2.41-windows-x86_64.zip` |
| Archive SHA-256 | `311448bc1be133198e4741f02ab4190c8fb3f8601aed9b2da8da53cdd62b1708` |
| Archive contents | `continuity_engine.dll`, `continuity_engine.h`, `continuity_engine.dll.lib`, `LICENSE` |

The header is vendored so Hela always compiles; the DLL is resolved at runtime
(see below), so the editor still builds and runs when the SDK is absent
(the Continuity panel then reports `Engine: unavailable`).

## How Hela loads the engine

`hela::continuity::ContinuityEngine` uses `LoadLibraryA`/`GetProcAddress` on
Windows (and `dlopen`/`dlsym` elsewhere). Candidate paths, in order:

1. `HELA_CONTINUITY_DLL` environment variable (full path or file name)
2. `continuity_engine.dll` next to the `hela` / `hela_tests` executable
3. `HELA_CONTINUITY_DLL_PATH` compile-time fallback set by CMake when it found
   or fetched the DLL
4. System search path (`continuity_engine.dll`)

## Where the DLL comes from

CMake looks for `continuity_engine.dll` in `third_party/continuity/sdk`,
`third_party/continuity/bin`, and `build/continuity-sdk`. If none is present
and `HELA_FETCH_CONTINUITY_SDK` is `ON` (default), configure downloads the
pinned release archive with `FetchContent` (URL + SHA-256 above) and copies the
DLL next to the built executables.

Manual alternative (any platform):

```powershell
gh release download sdk-v0.2.41 --repo jatoran/continuity --dir continuity-sdk
# then place continuity-sdk/continuity_engine.dll in third_party/continuity/bin
# or point HELA_CONTINUITY_DLL at it
```

## Ownership contract (from EMBEDDING.md / native-sdk.md)

- The creating thread owns the opaque engine handle; `continuity_engine_destroy`
  runs exactly once on that thread (Hela keeps it on the UI thread).
- Callbacks fire after engine mutation with the accepted revision and must not
  call back into the engine (`CONTINUITY_ENGINE_REENTRANT_CALL`).
- The SDK creates no database, files, or background workers. **Hela** owns
  persistence: `note.snapshot.json` (atomic base) and `note.journal.jsonl`
  (append-only patches) under `<workspace>/.hela/continuity/`.
- Text input must be valid UTF-8; Hela skips mirroring and reports an error for
  non-UTF-8 buffers.

## How Hela uses the ABI

- `continuity_engine_create_utf8` seeds the engine with the last recovered
  snapshot and its host revision.
- `continuity_engine_set_carets` + `continuity_engine_delete_backward`
  (one Unicode scalar per call) + `continuity_engine_insert_utf8` replay each
  single-region diff between the Zep buffer and the engine snapshot.
- `continuity_engine_snapshot_utf8` verifies every mirrored patch; a mismatch
  recreates the handle from the authoritative Zep text.
- `continuity_engine_revision` labels the journal; `continuity_engine_carets`
  / `set_carets` keep the engine caret in tandem with the Zep cursor.
