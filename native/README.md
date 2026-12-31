# AI Monitor for Windows

[Download the latest executable](https://github.com/csfishy/AIMonitor/releases/latest/download/AIMonitor-win-x64.exe) · [Traditional Chinese guide](README.zh-TW.md) · [Build and test](../README.md#build-and-test)

Run `AIMonitor-win-x64.exe` from a writable folder. Click the notification area icon to open the usage panel. Codex is on the left and Claude is on the right. The fill shows weekly quota remaining and the white tick shows five-hour quota remaining when reported. Right-click and choose **Tray icon** to show a single provider at full width.

**Follow the newest task.** Open Settings → Token bar → Pinned conversations and enable Move live cards to the top. Completed cards keep their position. The Codex sidebar cache holds up to 10 local conversations and can include custom sections. Use + to add missing pins locally.

**Check sync.** See [synced and pending Codex conversations](../README.md#check-codex-pin-sync) in the token bar settings. Missing local records are retried automatically.

## First run

1. Sign in to Codex Desktop or Codex CLI using your ChatGPT account. For Claude, sign in to Claude Code on Windows.
2. Click a provider to see its remaining quota. Expand **Tasks** to inspect completed turns or **History** to compare weekly samples.
3. Open **Settings** to change appearance, enable the token bar or mute companion sounds. Changes save automatically.

![Quota panel with both providers](../docs/screenshots/v050-usage-compact.png)

## Customize your desktop

Enable **Show remaining quota** in the token bar settings. The colored arc and center number show the percentage left this week. When a five-hour quota is available, an outer arc glows white and shifts toward red below 35%. Hover over either arc to highlight its reset time. Weekly-only readings have a dim white rim and a weekly-only tooltip. A full five-hour balance has a much brighter glow. A dash in the center means the weekly figure is unavailable.

During a temporary outage, Codex and Claude keep the last known values dimmed. Hover to check when they were read. Each reading expires at its reset time or after 30 minutes. Retry delays are 15, 45 and 120 seconds. Sign-in and rate-limit errors skip these retries.

Drag either horizontal edge of the token bar to resize it. Double-click that edge to reset the height. Enable **Settings → Token bar → Auto-hide token bar** to tuck it away. Hover over the glass tab to restore it.

[Install Luna](../README.md#install-luna) to add the moon fox and her sounds to either coding assistant.

## Troubleshooting

| Symptom | What to try |
| --- | --- |
| Missing quota | Open **Setup help** on the provider card. Follow the sign-in instructions, then select **Retry**. |
| Claude access expired | Open Claude Code in PowerShell and sign in again if prompted. [See fallback behavior](../README.md#recover-claude-quota-readings) or [read the limits from the status line](../README.md#read-claude-limits-from-the-status-line) instead. |
| A task is missing | Check that the coding client saved a local transcript. General desktop chats show elapsed time only. |
| No token bar | Turn on **Settings → Token bar → Show token bar**, then use **+** to choose a conversation. |
| A new character has not appeared | Apply it to the correct provider, dismiss the old companion and start another task. |

## Explore the native app

- [Pin conversations and inspect token trends](../README.md#pin-a-conversation)
- [Create a companion from text or a reference image](../README.md#create-a-companion)
- [Review local data and privacy](../README.md#data-sources-and-privacy)
- [Update an existing installation](../README.md#updates)

Run `AIMonitor-win-x64.exe --help` for command-line options or `AIMonitor-win-x64.exe --demo` for an offline preview.
