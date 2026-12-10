# AI Monitor

AI Monitor is a Windows notification-area app for Codex and Claude subscription quota and recorded token usage from completed Codex Desktop and Claude Code tasks.

- The top teal bar shows Codex remaining quota. The bottom orange bar shows Claude remaining quota. Each uses the weekly window when available and the five-hour window otherwise. A gray dashed bar means the reading is unavailable.
- Hover over the tray icon for percentages and reset times. Left-click for both providers' quota windows. Select a provider card to switch the **Tasks** and **History** tabs to that provider. Hover over or select a task for its token breakdown.
- Right-click to refresh the providers and local task list, manage startup, or exit.

## Panel appearance

Open the gear icon in the popup to choose **Light** or **Dark** and adjust background opacity from **20% to 100%**. The floating settings card blocks the main panel until you choose **Done** or press **Esc**. The first launch uses the Windows app theme as its initial choice and starts at **75%**. Drag to preview the setting and release to save. Windows high contrast uses system colors and a solid background.

Use **Tab** and **Shift+Tab** to move focus, **Enter** or **Space** to activate a control, and the arrow keys to adjust a focused slider or move through tasks. **Esc** cancels an active opacity drag or closes the popup. The appearance settings are stored in `%LOCALAPPDATA%\CodexMonitor\panel-appearance.json`.

## Run on Windows

Requires Windows 10 or 11 (x64) and the .NET 10 Desktop Runtime. Use the .NET 10 SDK or later to build from source.

```powershell
dotnet build -c Release
.\bin\Release\net10.0-windows\win-x64\CodexMonitor.exe
```

The Codex quota display uses the CLI bundled with the registered Codex Desktop installation and its existing ChatGPT sign-in. A standalone Codex CLI on PATH also works.

For Claude quota, sign in to Claude Code on Windows with your Claude subscription, then refresh the monitor. CodexMonitor reads the saved access token from `%USERPROFILE%\.claude\.credentials.json` or the directory specified by `CLAUDE_CONFIG_DIR` and uses it to read quota from Anthropic. It keeps the sign-in file read-only and does not send a prompt. An unavailable Claude login leaves Codex quota and tasks usable.

## How tasks are counted

Each completed Codex Desktop user turn is one row, including turns submitted in the same chat. The monitor prefers Codex's recorded per-turn usage. Older supported logs use the change in thread counters during the turn. The number includes cached input and reasoning tokens within their respective categories. Root turn IDs link recorded delegated work to the same row when the data is available. A completed turn without enough usage data shows as unavailable. Multi-turn goals are shown as individual user turns in this version.

AI Monitor reads `sessions` and `archived_sessions` under `CODEX_HOME` or `%USERPROFILE%\.codex`. Both JSONL and Zstandard-compressed JSONL are supported. The task list may take time to load on the first scan.

For Claude, completed turns come from the main Claude Code JSONL transcripts under `projects` in the Claude config directory. Repeated records for the same assistant response are counted once. Input includes cache reads and cache writes. Separate child-agent transcripts and chats with no eligible local transcript are outside the task totals.

The app keeps prompt previews in memory. Each provider's History chart starts with its first successful weekly quota sample. Existing Codex samples are retained, and Claude samples are stored separately in `%LOCALAPPDATA%\CodexMonitor`.

## Verification

```powershell
dotnet .\bin\Release\net10.0-windows\win-x64\CodexMonitor.dll --self-test
dotnet .\bin\Release\net10.0-windows\win-x64\CodexMonitor.dll --live-test
```

The live check reads your local Desktop records and requests account quota through the Codex CLI.

## License

MIT. Based on [Tooblippe/codex-usage](https://github.com/Tooblippe/codex-usage) at commit `7801b0445f133bef3d8db0bdae1b9c5670389f4b`. The upstream copyright and license are in [LICENSE](LICENSE). Compressed logs use [ZstdSharp.Port](https://www.nuget.org/packages/ZstdSharp.Port/0.9.1).
