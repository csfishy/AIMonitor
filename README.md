# AI Monitor

<img src="docs/screenshots/app-icon.png" width="48" height="48" align="right" alt="AI Monitor executable icon">

Keep Codex and Claude subscription quotas in the Windows notification area, and inspect the recorded token usage of completed local coding tasks.

**[Download AIMonitor-win-x64.exe](https://github.com/csfishy/AIMonitor/releases/latest/download/AIMonitor-win-x64.exe)** · [Release notes and SHA-256](https://github.com/csfishy/AIMonitor/releases/latest)

The release is a portable, self-contained Windows x64 executable. It includes the .NET Desktop Runtime and requires no installer. Windows 11 x64 is recommended. See Microsoft's [.NET 10 Windows requirements](https://learn.microsoft.com/en-us/dotnet/core/install/windows#supported-versions) for supported Windows editions.

## Get started

1. Download and run **AIMonitor-win-x64.exe**. If the icon is hidden, expand the notification area's **^** menu.
2. For Codex quota, sign in to **Codex Desktop** or a standalone **Codex CLI** with your ChatGPT account. For Claude quota, sign in to **Claude Code** on Windows with your Claude subscription.
3. Left-click the tray icon to open the panel. Right-click for **Refresh**, **Start with Windows**, or **Exit**. If you enable startup, keep the executable at the path you registered.

## System tray

<img src="docs/screenshots/tray-icon.png" width="112" height="112" alt="Enlarged AI Monitor tray icon with an upper teal usage bar and a lower orange usage bar">

The **upper teal bar is Codex** and the **lower orange bar is Claude**. Each shows the percentage remaining in the weekly quota window, or the five-hour window if the weekly one is unavailable. A gray dashed bar indicates an unavailable reading. Hover over the icon for each visible window's remaining percentage and local reset time.

## Popup panel

Click the **Codex** or **Claude** card to pick the provider for the tabs below. The selected card has a thicker outline. Both cards show their five-hour and weekly quota windows when reported.

### Tasks

Each row is a completed local task. Hover over or select a row for the recorded input, cache, and output token breakdown. The task and history screenshots use example data.

![Light-mode Tasks tab showing a selected Codex card, both providers' quotas, and completed tasks with recorded token counts](docs/screenshots/tasks-light.png)

### History

The chart tracks the selected provider's weekly quota over time. History begins with the first successful sample for that provider. Use **All data** to show the retained samples across reset windows, **Copy PNG** to copy the graph, or **Download CSV** to export the samples.

![History tab with the Claude card selected, plotting weekly quota and showing PNG and CSV controls](docs/screenshots/history-light.png)

### Appearance

Open the gear to choose **Light** or **Dark** and adjust the background opacity from **20% to 100%**. Drag to preview, then release to save. The settings card blocks the panel behind it until you choose **Done** or press **Esc**. The first launch uses the Windows app theme and **75%** opacity. Windows high contrast uses system colors and a solid background.

![Dark-mode Appearance card with a theme selector, an opacity slider, and the dimmed panel behind it](docs/screenshots/appearance-dark.png)

Use **Tab** and **Shift+Tab** to move focus, **Enter** or **Space** to activate a control, and the arrow keys to adjust the slider or move through tasks. While dragging the slider, **Esc** cancels the preview.

## Data sources and privacy

| Data | Source |
| --- | --- |
| Codex quota | The CLI bundled with the registered Codex Desktop installation, or a standalone Codex CLI on PATH. It reads rate limits using your existing ChatGPT sign-in. |
| Claude quota | The saved Claude Code sign-in under %USERPROFILE%\.claude, or the directory in CLAUDE_CONFIG_DIR. The app uses the access token for Anthropic's quota request and does not modify the credentials file. |
| Codex tasks | Local JSONL or Zstandard-compressed JSONL in sessions and archived_sessions under CODEX_HOME or %USERPROFILE%\.codex. Each completed user turn is a row. It includes linked child turns when the records support attribution. |
| Claude tasks | Local main-session JSONL under projects in the Claude Code config directory. Repeated records for the same assistant response are counted once. Input includes cache reads and writes. Separate subagent transcripts are outside these totals. |

The task list can take time to load on the first scan. A task needs an eligible local transcript to appear. Task token counts describe recorded model usage, while quota percentages come from the subscription services. Quota checks do not send model prompts. The app keeps task previews in memory and saves appearance preferences and quota samples under `%LOCALAPPDATA%\AiMonitor`. On the first launch after upgrading, existing preferences, weekly samples, and alert state are copied from the previous data location if the new files are missing.

## Build and test

Use the .NET 10 SDK or newer to build from source.

~~~powershell
dotnet build -c Release
dotnet .\bin\Release\net10.0-windows\win-x64\AIMonitor.dll --self-test
~~~

Publish a standalone Windows x64 executable from source:

~~~powershell
dotnet publish -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:EnableCompressionInSingleFile=true -p:DebugType=None -p:DebugSymbols=false
~~~

## License

[MIT](LICENSE). Based on [Tooblippe/codex-usage](https://github.com/Tooblippe/codex-usage) at commit 7801b0445f133bef3d8db0bdae1b9c5670389f4b. Compressed transcripts use [ZstdSharp.Port](https://www.nuget.org/packages/ZstdSharp.Port/0.9.1).

See the [bundled dependency notices](https://github.com/csfishy/AIMonitor/releases/latest/download/THIRD-PARTY-NOTICES.txt) for the release executable.
