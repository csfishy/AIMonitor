# AI Monitor

## [v0.5.1](https://github.com/csfishy/AIMonitor/releases/tag/v0.5.1) · 2026-12-20

- Drag the top or bottom edge of the token bar to set a persistent height. Double-click either edge to restore automatic sizing.
- Turn on **Auto-hide token bar** to collapse the bar to a glass tab. Hover to restore the bar and locked details.
- [Download Luna](https://github.com/csfishy/AIMonitor/releases/download/v0.5.1/Luna.aimon-pet) as an optional companion for Codex and Claude Code. The pack includes 38 actions and 22 original sounds. [Installation guide](README.md#install-luna)

## [v0.5.0](https://github.com/csfishy/AIMonitor/releases/tag/v0.5.0) · 2026-12-20

- Pin local conversations in a right-edge token bar. Follow Codex pins or optionally import starred Claude Code conversations. Arrange Claude pins locally.
- Hover to switch tasks and inspect per-turn totals, input, output, linked helpers and trends. Optional quota rings stay above the scrolling list and show reset times on hover.
- Double-click a pin to recall its companion. Idle companions sleep until work resumes. Dismissals return to a visible pin or the tray.
- Use a compact quota panel, collapsible tasks and history, and a shared glass settings window. Distinguish missing, idle and cached Claude quota readings.
- Reuse unchanged local history on startup. Cached Codex trends appear while the index refreshes.

## [v0.4.2](https://github.com/csfishy/AIMonitor/releases/tag/v0.4.2) · 2026-12-18

- Import, preview, favorite and export local companion packs. Choose a fixed character or a random selection for each provider.
- Turn text or an image into a draft for Codex or Claude. Review token estimates and send the draft yourself. Local files persist after handoff. Review usage and validate the result in Creations.
- Help and invalid commands no longer start monitoring. Stronger single-instance checks prevent duplicate companions. Tests cover linked mini companions and their independent exit.

## [v0.3.3](https://github.com/csfishy/AIMonitor/releases/tag/v0.3.3) · 2026-12-15

- Press a main companion to hear a pop. After a drag or long press, a second pop plays on the first landing frame.
- Five pitches rotate. A quick click plays only the first pop and still opens the conversation when enabled. Moving the pointer during a drag adds no extra sounds.
- Use **Companion sounds** to mute the effects without stopping the animations.

## [v0.3.2](https://github.com/csfishy/AIMonitor/releases/tag/v0.3.2) · 2026-12-15

- Click a companion or result card to open the associated conversation. Finished companions fly back to the tray after the app accepts the request or the original window comes forward. Failed attempts keep the result card available.
- Click **×** to dismiss without opening a chat. Turn off **Open conversation on click** in Settings to restore the previous behavior.
- Hold or drag Moku and Poka to see them wiggle and swing. Release to bounce back to work.
- General chat can only restore its original window. An accepted request does not guarantee that the desktop app selected the intended conversation.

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
