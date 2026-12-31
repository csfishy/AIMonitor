# AI Monitor

## v0.10.4 · Weekly and five-hour quota rings

- Show weekly quota in the center of the token bar ring and five-hour quota on the glowing outer arc. The arc shifts toward red below 35%. Hover over either ring for its reset time.
- Give weekly-only readings a thin, soft white rim distinct from a full five-hour glow.
- Keep recent Codex and Claude readings dimmed during temporary outages. Show the original update time and retry after 15, 45 and 120 seconds. Expire cached readings at reset or after 30 minutes.

## v0.10.3 · Reliable Codex pin sync

- Keep syncing available conversations when one sidebar entry lacks local metadata. Retry missing entries and preserve their live order across restarts.
- Show synced and pending counts in Settings → Token bar → Pinned conversations.
- Keep the last good list if every entry is unresolved or a read fails. Confirm a genuinely empty list twice before clearing cards.

## v0.10.2 · Codex sidebar sync and live card order

- Follow new pins, removals and moves from the Codex Desktop sidebar cache. It contains up to 10 local conversations, including custom sections when space allows. Keep the previous list on incomplete reads or ambiguous snapshots.
- Optionally move new tasks to the top of the token bar. Completed cards keep their position across restarts. Turning the setting off restores the original pin order.
- Render tray icons during startup tests without adding Windows notification area entries.

## v0.10.1 · Browse history during live work

- Use Ctrl+J or the page arrows to read earlier turns while a task or AI review runs. Return to live progress when ready. An incoming result keeps your reading position.
- Use the glass scrollbar in long AI review previews, handoffs, decisions and companion creator text fields.

- See when Claude Code waits for a permission decision. A companion also stops when its terminal closes, instead of working on forever.
- Follow Claude Code turns more reliably after an interruption, a canceled prompt, a reply that reached the output limit, or guidance sent while it works. Shell commands started with `!` and slash commands appear the way they were typed.
- Keep a turn open while its background agents or workflow are still running, and include the tokens of workflow agents.
- Branching a Claude Code conversation no longer replays earlier notifications or counts the shared turns twice.
- Recognize more kinds of credentials before an AI review. When one is found, automatic sending stops and the preview opens.
- Read Claude limits from the Claude Code status line instead of the saved sign-in. This is off by default. Choose **Claude quota source** from the tray menu.
- Fixed updates that kept failing after the app was closed between a download and its installation.

The local history index is rebuilt once after this update.

## v0.10.0 · Task companions and Work navigator

- Assign an installed companion to a pinned conversation from the token bar. Change a visible companion in place or return to provider settings.
- Open task results with one click. Browse earlier prompts with Ctrl+J, return to the original turn and open local work suggestions with F6.
- Use optional OpenAI reviews for chapters, decisions and handoffs. Configure a personal key, preview excerpts and check estimated spending in the reader.
- Estimate Claude Code context pressure from local usage and recover replies continued after background notifications. Keep the latest health signal visible while browsing earlier turns.
- Allow overlapping companion notes at the screen edge and bring hovered notes forward.

The [Christmas companions](https://github.com/csfishy/AIMonitor-Gallery) are available separately for v0.9.2 and later.

## v0.9.2 · Dual quota levels in the system tray

- Read Codex on the left and Claude on the right. The fill shows weekly quota remaining. A white tick shows five-hour quota remaining when available.
- When less than 20% remains for the week, the fill turns red. An exhausted week replaces the entire affected gauge with a red stop sign, even if the five-hour window still has quota.
- Right-click **Tray icon** to show both providers or give one the full width. The selection persists across restarts and leaves monitoring unchanged.
- The icon adapts to the taskbar display scale. Missing readings keep their position and show gray dots.

## v0.9.1 · Task results from the token bar

- Choose **Open chat** in a pinned conversation to read progress, questions and the final reply without enabling desktop companions. Double-clicking a row keeps its existing companion behavior.
- Right-click the token bar for a glass menu with pin management, recent conversations, tint and quota controls. Navigate with the keyboard or mouse.
- Fixed historical replies showing 0 seconds after a unit conversion error. The reader, companion cards and token bar now agree on elapsed time. Existing history needs no reindexing.

## v0.9.0 · Task results and live progress

- Double-click a Codex or Claude Code companion to follow progress. Click its finished card for a resizable, pinnable reader with task history, tables, code, local file links and zoomable images.
- Search replies and progress with **Ctrl+F**. Copy selections or code, export a finished reply with **Ctrl+S** and resume reading where you left off.
- Right-click a companion to put it away. Finished companions can rest in place and wake for the next turn. The token bar distinguishes Live, Done and Idle.
- The tray and token bar prioritize five-hour quota readings and fall back to weekly readings. Claude Desktop pin following uses one workspace at a time.
- Improve Claude background task tracking, recovery after sleep, long conversation loading and card placement across displays. Retry temporary connection failures with bounded delays.
- Shorten temporary pack installation paths so an update can finish in deeply nested Windows libraries. Installed snapshots retain their full SHA-256 keys.
- Extract the portable ZIP and run **Try-Task-Results.cmd** to explore sample tasks offline. Users of a v0.9.0 preview or RC should replace the executable manually.

## v0.8.2 · Creator feedback and publication notifications

- Track submission progress and wait times, read private reviewer feedback and resubmit a corrected pack with fresh validation and consent.
- Receive Windows notifications and an unread indicator. Celebrate publication with a desktop companion and a new chime, then copy the public release link.
- Choose **Remember this PC for 30 days** on a private Windows account. The default session still lasts up to four hours.
- Check upload size, available slots and the next daily slot. Separate messages explain storage capacity, pending submissions and request limits.
- Reviewers can check queue totals, capacity warnings and time remaining before approved archives expire. Self-hosters upgrading from v0.8.1 should apply [the database migration](cloud/migrate-082.sql) once before updating the Worker.

## v0.8.1 · Cloud submissions and gallery publishing

- Sign in with Google or GitHub to submit a companion for private review and track its status in **My submissions**. Cloud access is optional and in preview.
- Practice submission, review, publication and delisting offline with **Try-Cloud.cmd** in the portable ZIP.
- Maintainers can preview and confirm publication or delisting from the desktop with GitHub CLI. The desktop no longer needs PowerShell. The optional manual script now reads UTF-8 correctly in hidden windows.
- Refresh the community catalog in the background when opened and apply verified changes after publication. Delisted packs remain accessible in **My packs**.

## v0.7.3 · Companion Gallery and community review

This release brings the v0.6 and v0.7 previews together. Explore official and community companions, try them on your desktop for a minute and submit your own work for private review.

- Inspect whole sprite sheets, closed-eye variants, individual frames and every sound before approval. Review practice, the private desk and ordinary demos can run side by side.
- Check the public file inventory before submission. Both ends now enforce nested manifest rules and the same UTF-8 license checks. Reviewers can cancel scans and get a clear warning about oversized inboxes.
- Cancel superseded approvals without publishing them. Verify assets in a draft and resume interrupted releases. Record the public creator and highest released version for each ID, including delisted companions.
- Refuse community updates when the installed creator credit differs, including verified installations from earlier previews.

## v0.7.2 · Preview

- Open the private review center with **Review-Community.cmd**, or practice offline with **Try-Review.cmd**. Review actual animation, thumbnail, audio, descriptions and license information.
- Require both review checks and a separate confirmation for approvals. Recheck ZIP contents at decision time and record private reasons for rejections and delistings.
- Preserve ownership and version history after delisting. Stage only the approved files and an incremented community catalog. Existing downloads and installations remain available.
- Validate a staged revision with `--validate-revision`. The maintainer's PowerShell publishing tool defaults to an offline preview. Explicit publication checks the live catalog before updating GitHub.

## v0.7.1 · Preview

- Prepare a private review ZIP for an original companion from **Companions → Submit** or **Create & share → Advanced**. Check the generated cover, public credit, distribution license, minimum version and listing before confirming rights.
- Validate the pack and its assets again when saving. Keep reference images, creator notes and unused assets out of the review copy. Existing local imports keep their original requirements.
- Practice with **Try-Submission.cmd**. Reviewers can check a ZIP offline with `--validate-submission`. A pending submission never appears in a public feed automatically.

## v0.7.0 · Preview

- Switch between **Official** and **Community** in Explore. Filter community packs by provider and review the author, license and ID before installing.
- Keep catalogs, version checks and installation records separate. Withdrawing a listing leaves installed copies available. A local import with a matching ID cannot be replaced by a gallery update.
- Try Momo, Sora and Kinako with **Try-Community.cmd** or `--demo-community`. These offline examples live only in the temporary session.

## v0.6.3 · Preview

- Prevent a double-click on **Update** from confirming a replacement. The second click now lands on **Cancel**. Choose **Confirm update** on the left to install.
- If a pack leaves the catalog, keep its name and a shortcut to the installed copy on screen. Reject older catalogs that would bring withdrawn entries back.
- Clean up files created by an unsuccessful update. Protect existing files and working fallback versions. Move modified packs aside and limit retries for locked files.
- Follow the Windows display language in both gallery demos.

## v0.6.2 · Preview

- Check installed gallery companions for updates, compare versions and try a new release before confirming the change. Use **Try-Update.cmd** in the preview ZIP to test the flow with a temporary older Luna.
- Preserve favorites, random lists and provider assignments. Keep active companions on their existing artwork. Protect custom packs with matching IDs and reject incompatible updates.
- Remove replaced pack versions after a successful save. After a successful app restart, remove the verified previous executable when unlocked.

## v0.6.1 · Preview

- Watch real pack animations in **Explore**. Pause playback, step through scenes or listen to a sound on demand.
- Bring one companion onto the desktop for a silent, interactive 60-second trial from **Explore** or **My packs**. Try a lift, a wave or a hover without attaching the companion to a task.
- Keep previews in memory for the current gallery visit. Installing the previewed pack reuses the verified download. Switching tabs releases the preview and ends the trial.

## v0.6.0 · Preview

- Browse Luna, Moku and Poka under **Settings → Companions → Explore**. The [official companion catalog](https://github.com/csfishy/AIMonitor-Gallery) is maintained independently of the Windows executable.
- Download a compatible pack, cancel a transfer or open an existing local copy. AI Monitor verifies the archive and leaves provider assignments up to you.
- Revisit the saved catalog and previews offline. Use **Refresh** to check for changes before the six-hour cache expires.
- Run `AIMonitor-win-x64.exe --demo-gallery` to try the gallery in a temporary session alongside your regular monitor.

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
