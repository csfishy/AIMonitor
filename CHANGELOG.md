# AI Monitor

## [v0.3.1](https://github.com/csfishy/AIMonitor/releases/tag/v0.3.1) · 2026-12-15

- Fixed false Codex stops and duplicate result cards caused by copied parent events in subagent transcripts.
- Kept genuine stop events and prevented empty companion windows from appearing before the first successful draw.
- Withdrew v0.3.0 due to these regressions. Users of v0.2.8 can upgrade directly to v0.3.1.
- Moved the Windows x64 application to native C++20 with a single portable executable, original artwork and 16 sound effects.
- Anchored the tray panel to the bottom-right of the monitor work area with a DPI-aware margin.
- Added an offline demo and a tray preview for companions, helpers and result cards.
- Added optional GitHub update checks, explicit installation and checksum verification.
- Retained the previous settings and quota data by copying missing files into the native profile. See [upgrade instructions](README.md#upgrading-from-v028-or-earlier).

[Earlier releases](https://github.com/csfishy/AIMonitor/releases/tag/v0.2.8)
