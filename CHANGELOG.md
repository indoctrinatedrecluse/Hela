# Changelog

All notable changes to **Hela** will be documented in this file.

Release versions and their updates will be populated here once release workflows are configured.

## [Unreleased]
- Initial repository setup, architecture documentation, planned stack specification, roadmap, and MPL-2.0 license.
- Editor-first constrained pane layout (sidebar 20% / editor 80%, editor 76% / bottom pane 24%, ±30% baseline drag limits with pixel minimums), wrapping/clipping resize polish, hidden scrollbars, and a visible animated Helheim particle overlay.
- Extension manager with built-in language packs and JSON manifests, deterministic conflict resolution engine, asynchronous compiler detection/tool lookup, Extensions panel, Problems tab, and a notification manager fed by subsystem posts, the spdlog warn+ sink, Raven errors, and crash handlers.
- Real exit-code reporting for git CLI commands and `[extensions]` configuration.
- Unit tests covering notifications, conflict resolution, compiler detection, extension manifests/toggling/concurrency, pane clamping, and git exit codes.
