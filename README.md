# AI Monitor

<img src="docs/screenshots/app-icon.png" width="48" height="48" align="right" alt="AI Monitor icon">

Keep coding while Codex and Claude Code work. Pin a conversation to see how many tokens each turn used, check when your quota resets, and double-click a desktop companion to return to a finished task.

**[Download v0.10.4 for Windows x64](https://github.com/csfishy/AIMonitor/releases/download/v0.10.4/AIMonitor-win-x64.exe)** · [Portable ZIP](https://github.com/csfishy/AIMonitor/releases/download/v0.10.4/AIMonitor-win-x64.zip) · [Release notes](https://github.com/csfishy/AIMonitor/releases/tag/v0.10.4) · [SHA-256](https://github.com/csfishy/AIMonitor/releases/download/v0.10.4/SHA256SUMS.txt)

**New in v0.10.4** · [Read weekly and five-hour quotas together](#read-the-token-bar-rings) on the floating token bar. During a temporary outage, dimmed rings keep the last known readings visible.

Click a pinned card to read the conversation. Press **Ctrl+J** for the Work navigator or **F6** for context advice. Both work locally. Optional deeper analysis uses a personal OpenAI API key and may incur charges.

| Work navigator | Context and suggested next steps |
| --- | --- |
| ![Browse earlier turns](docs/screenshots/v0100-navigator.png) | ![Local context advice](docs/screenshots/v0100-health.png) |

## Meet Luna

https://github.com/user-attachments/assets/b12304df-b23e-4c86-9f45-664102f8f745

[Download the 36-second film in 1080p](https://github.com/csfishy/AIMonitor/releases/download/v0.5.0/AIMonitor-v0.5.0-Luna.mp4) · [Create your own companion](#create-a-companion)

### Bring Luna to your desktop

<img src="docs/screenshots/luna.png" width="240" align="right" alt="Luna riding a crescent moon with her star wand">

Luna, the little moon fox from the film, can now keep you company in Codex and Claude Code. Watch her brew a potion, write in her spellbook or tend her moon garden. When you call her back to an idle conversation, she falls asleep hugging a star.

**[Download Luna.aimon-pet](https://github.com/csfishy/AIMonitor/releases/download/v0.5.1/Luna.aimon-pet)** · 19.1 MiB · [Preview with sound](https://github.com/csfishy/AIMonitor/releases/download/v0.5.1/Luna-preview.mp4) · [View all 38 actions](https://github.com/csfishy/AIMonitor/releases/download/v0.5.1/Luna-actions.png)

Luna is an optional pack for AI Monitor v0.5.0 or later. It includes seven work animations and 22 original sounds. Moku and Poka remain built in.

#### Install Luna

Open **Settings → Companions → Explore → Official** and select Luna. Choose **Try on desktop** for a one-minute visit or **Install** to keep her. Once installed, apply her to Codex, Claude or both. If you imported Luna earlier, **Open in My packs** takes you to your local copy.

**For manual installation in v0.5.0 or later**

1. Save **Luna.aimon-pet** without extracting it.
2. Open the AI Monitor tray icon and go to **Settings → Companions → Import pack**. Select the file and confirm the import.
3. Select **Luna** and choose **Apply to Codex** or **Apply to Claude**. Repeat for the other provider if you want both.
4. Dismiss any existing companion and start a new task. Under **Settings → General**, enable **Show companions** and **Companion sounds** to see and hear her.

<br clear="both">

## Task companions

Give your project a familiar face. Right-click a pinned card in the right-hand token bar and choose **Task companion**. Select an installed companion compatible with that card’s provider. For example, use Belle for a design conversation while other Codex tasks keep using Moku.

| Open the card menu | Choose a companion |
| --- | --- |
| <img src="docs/screenshots/task-companion-menu.png" width="270" alt="Right-click menu with the Task companion option in Traditional Chinese"> | <img src="docs/screenshots/task-companion-choice.png" width="320" alt="Task companion submenu with Moku selected and Belle available"> |

- An existing companion changes appearance in place. Double-click the card to recall one when desktop companions are enabled.
- The choice survives restarts and takes priority over random favorites. Choose **Use provider settings** to restore the provider’s usual behavior. Unpinning or hiding the card in AI Monitor clears its assignment.
- If the pack becomes unavailable, new tasks fall back to the provider settings. Install more companions from the [gallery](#companion-gallery).

## Task results

Click a pinned Codex or Claude Code card once or choose **Open chat**. Click the page counter or press **Ctrl+J** to browse local prompts, even during a task or AI review. Choose **Back to live** to see current progress. Select a turn with the arrow keys and Enter, then choose **Back to turn** to restore your original reading position. Esc dismisses the list. No API key or network request is required for the directory. With **Task results** enabled, the reader opens first. Follow the task as it runs, then read the final reply in the same window. Press **Ctrl+P** to keep it beside your editor. Select **Continue chat** to return to the source app, or **Reply in app** when the agent has a question.

Completed companion notes stay centered above their owners where space permits. They overlap at the screen edge and can stack. Hover a note or its owner to bring it forward.

### AI review with a personal OpenAI API key

| AI assistance settings | Chapters and unreviewed turns |
| --- | --- |
| ![Personal key and estimated limits](docs/screenshots/v0100-settings.png) | ![Example review with two new turns](docs/screenshots/v0100-book.png) |

Click the health light or press F6 for work suggestions. Copy /compact for use in a supported CLI, generate a handoff after reviewing any pending API requests, or resume the conversation. Hover over the source indicator for estimated usage pressure and local warnings. It does not measure actual remaining context. Open the page counter or press **Ctrl+J** and choose **AI review**. Local rules and up-to-date reviews are used first. Deep review opens an editable preview. Each scan reads each source file once. Local progress counts matched turns. During API processing the progress bar counts completed batches. A sent request may incur charges. The first scan covers all available completed turns. Updates resume at the first unreviewed or invalidated batch. Review the cost estimate and remove sensitive content, preserving TURN numbers and batch boundaries. Each prompt and final reply is excerpted to about 3,000 UTF-16 units. Code blocks, key files and lines with a likely credential or a local path are left out. This check can miss a secret, so read the preview.

AI review opens inside the reader. The initial default is **gpt-6-luna**. Click the model name beside AI review in the lower left to switch to **gpt-5.4-mini**. Each model keeps separate results and progress for the same conversation. In a full preview, click the model or press F4 to recalculate the estimate for the edited text. For incremental reviews, return to the navigator before switching. The amount on the completed suggestions page uses reported token usage for saved batches only. Older reviews may lack usage records. Check OpenAI billing for actual charges.

In **Settings → General → AI assistance**, set the model, key and estimated limits. Test access queries the model without sending a conversation. Automatic sending is off by default. When enabled, explicitly clicking AI review may send excerpts without preview for warning signs, changed history, repeated fixes or 20+ unreviewed turns. If an excerpt contained a likely credential, the preview opens instead and nothing is sent until you confirm. Clear local advice takes priority. Otherwise use Deep review and **Send to OpenAI**. Manual review uses the saved key unless overridden. Each batch can include up to 12 turns, including Claude Code content, plus a short previous summary. Requests use the selected model with store=false and at most 2,000 output tokens per batch. Cancellation cannot reverse submitted charges. The saved key uses Windows DPAPI in review-settings.dat. Choose Remove and Save to clear it. Local estimated caps default to USD 0.05 per review and USD 5 per calendar month. Each batch reserves its estimate until usage is returned. Missing usage leaves the reservation in place. These checks cannot guarantee an invoice limit. See [API data controls](https://developers.openai.com/api/docs/guides/your-data).

Expand chapters, jump to sources, confirm decisions and copy the editable handoff before closing it. Draft edits are temporary. Reviews and mode are stored per conversation and language using Windows DPAPI. To clear all new reviews, close the app and remove navigator-*.dat from %LOCALAPPDATA%\AiMonitorNative. Older batch reviews remain separate.

If you use companions, you can also double-click one or click its finished result card. The reader, companion card and token bar now show elapsed time in the same format. A task under one second shows **&lt;1s**. A dash means the time is unknown.

![Task result with context status and reply actions](docs/screenshots/v0100-result.png)

*The build comparison and usage numbers in these examples are fictional. See the [release notes](https://github.com/csfishy/AIMonitor/releases/tag/v0.10.4) for validation results.*

| Follow progress | Find an answer |
| --- | --- |
| ![A Claude Code companion reporting progress on a build comparison](docs/screenshots/v0100-progress.png) | ![Search highlighting matching text in a completed task](docs/screenshots/v0100-search.png) |
| Scroll up to pause. Choose **New messages** to catch up. Expand **Progress** after completion to revisit earlier updates. | Press **Ctrl+F** to search the reply and available progress. Use **F3** and **Shift+F3** to move between matches, including table cells and code. |

- Use the header arrows to revisit earlier tasks in the same conversation. AI Monitor remembers where you stopped reading long replies.
- Select text and press **Ctrl+C**, copy an individual code block, or press **Ctrl+S** to export the finished reply as Markdown. The export omits the prompt and progress. Check local file paths before sharing it.
- Click a local image to zoom in. Use the folder button to locate an output file or your latest export in Explorer.
- To send another prompt or answer a question, choose **Continue chat** or **Reply in app** with **Open original chat** enabled. Approvals and messages stay in the original app.

The reader uses available local records. General ChatGPT and Claude chats show timing only. **[Try it offline](native/START-HERE.md#try-task-results)** by extracting the portable ZIP and running **Try-Task-Results.cmd**.

## Companion Gallery

**Christmas collection · v3.1.0** · Available in the [official gallery](https://github.com/csfishy/AIMonitor-Gallery) for AI Monitor v0.9.2 and later. Follow [Rudy](https://github.com/csfishy/AIMonitor-Gallery/releases/tag/rudy-v3.1.0) on a snowy expedition, play music with [Robin](https://github.com/csfishy/AIMonitor-Gallery/releases/tag/robin-v3.1.0), bake with [Snowy](https://github.com/csfishy/AIMonitor-Gallery/releases/tag/snowy-v3.1.0) or knit with [Belle](https://github.com/csfishy/AIMonitor-Gallery/releases/tag/belle-v3.1.0). Each pack has 38 actions and 18 sounds. Artwork and sounds by csFishy under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

Open **Settings → Companions → Explore**. Switch between **Official** and **Community**, filter community packs by provider and select a companion to inspect its author, license and animation.

![Official companion gallery with Luna on the animation stage](docs/screenshots/v073-motion.png)

Choose **Try on desktop** for a silent 60-second visit. Drag the companion, click to wave or right-click to finish early. A trial leaves your tasks, pins and assignments alone. If you install Luna during the same visit, AI Monitor reuses the verified download.

| Browse community examples | Compare a companion update |
| --- | --- |
| ![Momo, Sora and Kinako in the offline community demo](docs/screenshots/v073-community.png) | ![Comparing Luna with a simulated earlier version](docs/screenshots/v073-update.png) |

Open **View update** to compare versions. Choose **Update**, then **Confirm update** on the left. Favorites and assignments carry over. Active companions keep their artwork until dismissed. A successful update removes the old pack, so export it first if you want a copy. A changed creator credit blocks a community update.

## Cloud submissions

Have a companion you want to share? The optional cloud preview lets you send a pack directly to the reviewer. You can monitor tasks, use companions and browse the gallery without a creator account.

1. Open **Settings → Companions → Cloud**. Sign in with GitHub or Google in your browser and enter the pairing code shown in the app.
2. Choose **New submission**. Validate your pack, inspect the files and confirm that you can distribute the artwork and sounds. Check the destination before sending the pack for private review.
3. Return to **My submissions** with the same account to check the wait time and decision. Google and GitHub keep separate histories. Approval is private until the maintainer confirms publication.

**If a pack needs changes**, choose **Review & revise** to read the private feedback. Select the corrected original, validate it again and confirm distribution rights. You can reuse a rejected version unless it was already approved. After approval, retain the original account and credit and increase the version. A new submission uses one of three slots per rolling 24 hours, including uploads abandoned after reservation.

**When a pack goes live**, an installed companion celebrates with a short chime if companions and sound are enabled. AI Monitor uses your existing companion if the submitted pack is unavailable locally. Choose **Copy link** to share the public release.

| Creator confirmation | Reviewer view with time remaining |
| --- | --- |
| ![Offline practice showing the pack ID, version and upload size](docs/screenshots/v082-cloud-confirm.png) | ![Approved Sora pack with a ZIP retention deadline and publishing preview button](docs/screenshots/v082-cloud-approved.png) |

These screenshots use offline samples. Extract the ZIP, read [START-HERE.md](native/START-HERE.md) and run **Try-Cloud.cmd** to practice without signing in or uploading anything.

**Sign-in and notifications.** By default, the session lasts up to four hours and ends locally when you exit. On a private PC, select **Remember this PC for 30 days** to store the session with Windows user protection. Sign out to remove it. Local receipt and draft fields are protected separately. While signed in, AI Monitor checks for changes when you open settings and about every 30 minutes for outstanding submissions or reviewers. Windows notification settings apply.

**What gets shared?** The submission includes your pack, preview and listing details. Check embedded images, sounds, filenames and credit before sending. The app does not attach your task transcripts or quota history. Published credits and version records remain after delisting. [Read the cloud guide](native/GALLERY.md).

### Share an original companion by ZIP

1. Select your own pack in **Companions → Submit**, or choose **Create & share → Advanced → Submit a companion**.
2. Enter your public credit, license and description. Choose **Validate pack → View public files** and check the artwork, filenames and license text.
3. Confirm distribution rights, choose **Save review ZIP** and send that unencrypted file privately to the reviewer. Saving the ZIP does not upload it. Your published ID, credit and highest version stay on record after delisting.

| Check your listing | See what becomes public |
| --- | --- |
| ![Reviewing a sample submission](docs/screenshots/v073-submission-review.png) | ![Public files including the creator registry and closed-eye sprite](docs/screenshots/v073-submission-files.png) |

### Review before publication

![Original and closed-eye frames side by side in the media inspector](docs/screenshots/v073-review.png)

Reviewers inspect the cover, sprite sheets, individual frames and audio before approving a pack. Approval in the manual workflow prepares a local decision. A maintainer with repository write access publishes it separately. [Read the submission and review guide](docs/gallery/README.md).

**Try the workflow** with the [portable ZIP](https://github.com/csfishy/AIMonitor/releases/latest/download/AIMonitor-win-x64.zip). Extract it and run **Try-Community.cmd**, **Try-Submission.cmd** or **Try-Review.cmd** for offline examples. **Try-Gallery.cmd** and **Try-Update.cmd** use the online gallery. [See the gallery guide](native/GALLERY.md).

## Get started

The [v0.10.4](https://github.com/csfishy/AIMonitor/releases/tag/v0.10.4) executable is a single Windows x64 file. It runs without an installer or .NET. The screenshots use sample data. Some screenshots show the Traditional Chinese interface.

1. Download and run **AIMonitor-win-x64.exe**. If the icon is hidden, expand the notification area's **^** menu.
2. For Codex quota, sign in to **Codex Desktop** or a standalone **Codex CLI** with your ChatGPT account. For Claude quota, sign in to **Claude Code** on Windows with your Claude subscription.
3. Left-click the tray icon to open the panel. Right-click for **Refresh**, **Start with Windows**, or **Exit**. If you enable startup, keep the executable at the path you registered.

If a provider card shows **Quota unavailable**, select **Setup help** to see its current status, open the official guide, or copy its sign-in command. Select **Retry** after setup to refresh that provider.

**Try it offline** with `AIMonitor-win-x64.exe --demo`. Watch the companions start a task, welcome a helper and show their results. Demo mode leaves your settings unchanged.

[Pin a conversation](#pin-a-conversation) · [Read the quota rings](#read-the-token-bar-rings) · [Meet the companions](#desktop-companions) · [Windows guide](native/README.md)

## Pin a conversation

<img src="docs/screenshots/v0100-menu.png" width="310" align="right" alt="Glass menu for a Claude conversation with local pin, tint, quota and settings controls">

**Right-click a row** to [assign a companion](#task-companions), manage its pin, deepen the glass tint or toggle the quota rings. Right-click empty space to browse recent conversations by provider. Use the arrow keys to move, **Enter** to select and **Esc** to close.

**Open chat** and double-clicking a row have separate roles. The button opens the reader first. If **Task results** is off, the button opens the source app only when **Open original chat** is enabled. Double-clicking still recalls a companion or prompts you to enable companions.

<br clear="both">

<table>
<tr>
<td width="53%"><img src="docs/screenshots/v0104-hover.png" alt="Hovering over the Claude outer arc highlights the five-hour balance"></td>
<td width="47%"><img src="docs/screenshots/v050-bar-sleep.png" alt="Moku and Poka sleeping beside idle conversations"></td>
</tr>
</table>

1. Open the tray panel and choose **Settings → Token bar → Show token bar**. The bar starts off. Once enabled, it checks the Codex sidebar about every 30 seconds.
2. Click **+** on the bar to choose a recent conversation, or right-click a task or companion to pin it locally. Turn on **Follow Claude pins · Beta** to include starred, unarchived conversations from Claude Desktop's **Code** tab. Drag Claude pins to reorder them in AI Monitor. Changes stay local.
3. Hover over a row to see one turn's input, output, included helper usage and duration. Trace the chart to inspect up to 20 completed turns. The total covers the available history. Dashed values are provisional, **≥** means only part of the usage is known, and **—** means data is missing.
4. Enable **Show remaining quota** to keep the rings above the scrolling list. Moving from a task to a ring hides unlocked details.

### Read the token bar rings

The **center number and colored ring** show the percentage left this week. A dash means no weekly reading is available. The **outer arc** shows the five-hour balance. It starts white and turns progressively red below 35%. Hover over the center or outer edge to highlight that period's reset time.

| Weekly only | Low five-hour balance | Temporary outage |
| --- | --- | --- |
| ![Codex with a soft weekly rim above Claude with a full five-hour glow](docs/screenshots/v0104-weekly.png) | ![Codex showing a short red arc and 15 percent left in the five-hour window](docs/screenshots/v0104-low.png) | ![Dimmed Claude readings with their original update time](docs/screenshots/v0104-offline.png) |
| A thin, soft white rim indicates weekly data only. The brighter full circle below it means 100% left for five hours. | The outer arc shrinks as the five-hour balance falls. At zero, a red outline and dot remain. | A dimmed ring shows a cached reading. Hover to see when it was last updated. |

For Claude, the weekly-only rim appears after at least three consecutive successful weekly-only readings spanning 15 minutes. A missing period alone does not establish a plan restriction.

After a temporary connection failure, AI Monitor retries at intervals of 15, 45 and 120 seconds. Cached readings expire after 30 minutes or at their reset time, whichever comes first. Sign-in and rate-limit errors skip these fast retries.

### Check Codex pin sync

Open **Settings → Token bar → Pinned conversations**. Under **Follow Codex pins**, “5 synced · 1 pending” means five conversations are available and one still needs a local record. You can add, remove and reorder other pins while AI Monitor retries. When the missing record arrives, the card returns with its previous live rank.

![Token bar settings showing five synced Codex conversations and one pending](docs/screenshots/v0103-pin-sync.png)

A pending entry does not identify a cloud task. AI Monitor cannot report cloud agent status or token usage from this cache. If all entries are unresolved, the database is unavailable or multiple accounts conflict, the last good list stays visible. Clearing the entire list requires two empty reads at least 10 seconds apart.

**Which Codex conversations appear?** Newer Codex Desktop builds cache up to 10 local conversations, with pinned items first. Custom sections can fill unused slots. Use **+** to pin any missing conversation locally. Older installations without the sidebar cache use the local App Server.

### Keep the newest task in view

Open **Settings → Token bar → Pinned conversations** and enable **Move live cards to the top**. This option is off by default.

<table>
<tr>
<td width="84%">In this example, Dashboard just started. Review stays in second place after finishing. When Tests starts a new task, its card moves above both of them.</td>
<td width="16%"><img src="docs/screenshots/v0103-live-order.png" alt="Dashboard is live above a completed review and idle tests"></td>
</tr>
</table>

Each new task moves its card to the top, whether it comes from Codex or Claude Code. Progress updates, completion and marking a result as read leave the order alone. AI Monitor remembers the order across restarts. Turn the option off to restore the original pin order. Neither app’s sidebar changes.

**Live** means the task is running. **✓ Done** pulses blue when a pinned task finishes. Hover over the card or its latest details for two seconds to mark it **Idle** and put the companion to sleep in place. Opening the conversation from the bar or manually dismissing its finished companion also clears the reminder. Unread completions persist locally across restarts. Mint and apricot trend lines identify Codex and Claude.

**Double-click a row** with desktop companions enabled to call back a missing companion. When a new task arrives in that conversation, the sleeping companion wakes in place, catches a paper plane and gets to work. With sound enabled, the plane plays the companion’s guidance sound once as it appears. Right-click the companion and choose **Put companion away**. The sparkles fly to its visible row, or back to the tray if the row is out of view.

### Resize or hide the token bar

Drag the top grip to move the bar between monitors. Drag the **top or bottom edge** to adjust its height. Release to save, or double-click either edge to fit the list again. The bar stays 77 logical pixels wide.

Enable **Settings → Token bar → Auto-hide token bar** to leave a slim glass tab at the right edge when the pointer moves away. Hover over the tab to bring back the bar and any locked details. The tab follows the bar's vertical midpoint and stays within the work area. Auto-hide is off by default.

<details>
<summary>Token bar settings and appearance</summary>

Drag the lower-left corner of the detail pane to resize it independently. Use **Deepen glass tint** over busy backgrounds.

[See the token bar settings](#keep-the-newest-task-in-view).

</details>

## Create a companion

![Preview a companion before assigning it to Codex or Claude](docs/screenshots/v050-modules-glass.png)

Open **Settings → Create & share** to design a character. To try an existing pack, download [Luma, the sample companion](https://github.com/csfishy/AIMonitor/raw/refs/heads/main/creator-kit/Luma.aimon-pet) from the [creator kit](creator-kit/README.md) and import it under **Companions**. The light bulb starts an 11-step walkthrough. To try the editor without scanning task logs, run `AIMonitor-win-x64.exe --creator`.

![Text creation with separate Codex and Claude token estimates](docs/screenshots/v050-creator-light.png)

1. **Describe the character** or choose **Reference image** and add details to keep or change. Choose Light (4 poses), Standard (16), Full (37), or Custom.
2. **Review usage** before drafting. Full image mode shows one recorded run per model. Other plans estimate total tokens from the pose count and split input (including cache) and output using each sample's ratio. Prompt size is separate. [Estimation details](creator-kit/README.md)
3. **Draft in Codex or Claude** in a local Code workspace. Check the folder, image path and permissions, then send the request yourself. If the editor cannot be verified, check for an existing draft before using **Copy prompt** and **Copy image**.
4. **Import the result.** The agent is asked to report the finished file path. Open **Creations** to review validation or drag the `.aimon-pet` file into Companion Center. Preview and apply the pack to either provider. New companions use the new selection.

<details>
<summary>See the reference image editor and guided tour</summary>

![Reference image and full plan estimates for both providers](docs/screenshots/v050-reference-light.png)

![The light bulb walkthrough highlights the current field](docs/screenshots/v050-tour-light.png)

</details>

**Share locally.** Export a pack to share the full file. Check the included images, character references and licenses first. For gallery review, use **Submit** to prepare a separate ZIP. Share it privately with the maintainer. For online delivery, use [Cloud submissions](#cloud-submissions).

**Local files.** Drafting or copying creates a workspace under `%LOCALAPPDATA%\AiMonitorNative\Creations`. It can contain a PNG copy of your reference, the instructions and output. They remain until you remove them. Sending the draft lets the selected agent access the referenced files subject to its permissions. Keep the leading tracking ID to match eligible task logs in normal mode.

## System tray

| Weekly only | Both windows | Low weekly quota | Week exhausted | Codex only |
| :---: | :---: | :---: | :---: | :---: |
| <img src="docs/screenshots/tide-weekly.png" width="64" alt="Weekly levels without ticks"> | <img src="docs/screenshots/tray-tide.png" width="64" alt="Weekly levels with white five-hour ticks"> | <img src="docs/screenshots/tide-low.png" width="64" alt="Codex below 20 percent"> | <img src="docs/screenshots/tide-blocked.png" width="64" alt="Codex weekly quota exhausted"> | <img src="docs/screenshots/tide-codex.png" width="64" alt="Codex fills the full tray icon"> |

**Codex is on the left and Claude is on the right.** The fill shows weekly quota remaining. A white tick shows five-hour quota remaining when available. Higher means more left. Hover for percentages, reset times and cached readings.

Below 20% weekly quota, the fill turns red. When the week runs out, a red stop sign replaces that provider’s level and tick. Gray dots mean no reading is available. Right-click and choose **Tray icon** to display both providers or give one the full width without changing what AI Monitor tracks.

## Popup panel

The panel opens at the bottom-right of the tray monitor’s work area with an 8-pixel margin at 100% scaling. It follows display scaling and stays clear of the taskbar.

Click **Codex** or **Claude**, then expand **Tasks** or **History**. Both sections start collapsed. Click the active section again or press **Esc** to collapse it.

![Compact quota panel with five-hour and weekly percentages and reset times](docs/screenshots/v0100-usage.png)

If Codex reports only a weekly quota, the panel shows a single larger ring. Claude keeps both slots. A missing reading is marked **—**. Zero usage with no reset time shows **100%** and **Timer not started**. Cached readings include the time they were obtained.

[See the weekly-only layout](docs/screenshots/v050-usage-weekly.png)

### Tasks

Each row represents a completed local task. Hover over or select a row for the recorded input, cache, and output token breakdown.

![Tasks tab showing a selected Codex card, both providers' quotas, and completed tasks with recorded token counts](docs/screenshots/v050-usage-glass.png)

### History

The chart tracks the selected provider's weekly quota over time. History begins with the first successful sample for that provider. Use **All data** to show the retained samples across reset windows, **Copy PNG** to copy the graph, or **Download CSV** to export the samples.

![History tab with the Codex card selected, plotting weekly quota and showing PNG and CSV controls](docs/screenshots/v050-history-glass.png)

### Appearance

Open the gear for **General**, **Token bar**, **Companions** and **Create & share** in one window. Changes save automatically. Close with **×**. Under **General**, switch between English and Traditional Chinese, choose a light or dark theme and adjust glass opacity. Windows high contrast uses a solid background.

![General settings with theme, language, glass opacity, companions and sounds](docs/screenshots/v050-settings-en.png)

Use **Tab** and **Shift+Tab** to move focus, **Enter** or **Space** to activate a control, and the arrow keys to adjust the slider or move through tasks.

## Desktop companions

**Show companions** and **Companion sounds** are on by default. Open the gear to change either setting. AI Monitor keeps your saved choices when you upgrade. Choose **Preview companions** from the tray menu to meet the mint cloud (Codex) and orange flame (Claude Code).

You’ll hear a soft whoosh when a companion flies out and a little pop when a mini helper appears. Listen for occasional keystrokes, pencil strokes and other sounds that match their work. A chime signals success. Each reminder motion has its own sound. A soft descending chime follows the flight back to the system tray. Pickup and landing sounds can interrupt other sounds on the shared audio channel. Dragging does not repeat the sound. You can mute them at any time without stopping the animations. [Preview the original 16 sounds (WAV)](https://github.com/csfishy/AIMonitor/releases/download/v0.2.8/AI-Monitor-Sounds.wav)

![Moku and Poka wiggle when picked up and bounce back to work](docs/screenshots/companion-lift.gif)

<details>
<summary>Work animations, helpers and reminders</summary>

Each new local task gets a companion. Linked subagents appear beside it as smaller helpers. Drag a group to move it. The companions look for space away from other windows and use the sides of the screen when space is limited. When you send additional guidance during a turn, a paper plane flies in with a short two-note chime. Mini helpers also chime when they receive guidance.

Each new companion and helper is assigned one random work animation and keeps it for the duration of its task. It might type at a desktop computer, operate a little machine, sweep, write with a quill, water a plant, whisk batter, or use its original work pose. Drag two companions close together to see them wave or exchange hearts. Working companions placed side by side can also high-five or pass a paper plane. After a greeting or steering reaction, each companion returns to its assigned animation. These animations are decorative.

![Native work poses with normal and closed eyes](docs/screenshots/native-sprites.png)

![A native result card with elapsed time and token count](docs/screenshots/native-result.png)

When a task or chat reply finishes successfully, the main companion plays a random celebration, then idles with its checkmark card. The checkmark stays upright when the companion faces left. The result bubble stays in place during the idle motion and during two reminders, around 45 seconds and two minutes after completion.

Moku, Poka and mini helpers gently close their eyes while the pointer rests on them. Their animation continues, and their usual expression returns when the pointer moves away. When two companions overlap, the one directly under the pointer responds.

![Moku and Poka in the same poses with their eyes open and while hovered.](docs/screenshots/companion-hover-blink.png)

Drop a companion close to another to bring them shoulder to shoulder when there is room. Their bodies can overlap slightly while their clickable result cards find separate spots above or nearby. Nearby pairs stay together during automatic window avoidance. New companions also have a 25% chance of looking for a free spot beside a working companion. Active side-by-side companions sometimes carry a box, run a machine or clean together, then return to their own work.

A new Codex or Claude Code turn with the same conversation ID reuses the companion if it is still on screen. The companion keeps its work animation, clears the old result and shows the new result when the turn finishes.

![Finished companions showing upright checkmarks, and pairs carrying a box, running a machine and sweeping together](docs/screenshots/companion-interactions-v0.2.4.png)

</details>

At the end of a task, a card stays on top with an excerpt of the final response, elapsed time and available token counts. Click the card or double-click a companion to read its latest local reply. Use **×** on the card to put the companion to sleep. Right-click and choose **Put companion away** to return it to the bar or tray.

Click once to wave. Helpers link to the parent task. Hold the main companion for about a quarter second or drag it to pick it up. In [Task results](#task-results), drag an edge or corner to resize the window. Double-click the empty header to reset its size.

Codex and Claude Code desktop sessions use conversation IDs when available. ChatGPT and Claude general chat can only restore the original window. A running Claude CLI session can focus its terminal, while an ended session may resume in a new terminal. The app cannot always verify which conversation is displayed.

**Idle companion limit** keeps 1–30 finished companions, with a default of 10. When a main task starts or a new result arrives, the oldest excess results close first. Active tasks, tasks waiting for your input and mini helpers are excluded. Switch the feature off to stop monitoring and remove every companion. Task text may be visible to anyone viewing your desktop.

The feature follows local JSONL updates while enabled. Timing, steering, waiting states and subagent links depend on the events written by the client. Claude Code transcripts do not show an open permission prompt or a closed terminal. For those, AI Monitor checks the list of running sessions that Claude Code keeps on your PC. The companion shows a question mark while a prompt is open and stops shortly after its terminal closes. The result card uses local text and requires no extra model requests. Elapsed time falls back to the observed interval if the log omits timing information.

For regular chats in the Windows ChatGPT and Claude desktop apps, AI Monitor watches the visible chat composer's send and stop buttons through Windows accessibility. The companion appears during generation. The card shows when the reply ended and the observed duration. Keep the chat visible while sending a message. Very short replies may finish between checks.

Claude Desktop's Chat and Code tabs can both show a stop button. AI Monitor checks the visible document route or selected tab in each window before starting a chat companion. Code and Cowork indicators take precedence. If the view cannot be identified, chat detection waits for a recognizable Chat view. A short **Stop** label must also appear near the chat attachment button. Claude Code uses its local transcript, so a regular chat in another window can still have its own companion.

## Recover Claude quota readings

When the saved Claude Code access expires, AI Monitor runs `claude -p /usage` in the background, at most every 15 minutes. That local command makes Claude Code renew its own sign-in without calling the model or using quota. If the card still reports expired access, open Claude Code in PowerShell and select **Retry**. If prompted, sign in again. The setup guide uses the native Windows executable path when available.

If Claude Code quota cannot be refreshed, AI Monitor checks about every 20 seconds for a supported English usage label beside the message box in the visible **Claude Desktop → Code** tab. This fallback updates one quota window at a time and retains readings with a known reset time until that time. Weekly history records fallback samples at most once every five minutes. Open Claude Code to restore both quota readings.

## Read Claude limits from the status line

By default, AI Monitor uses the saved Claude Code sign-in to request your limits. It can read the limits that Claude Code passes to its [status line](https://code.claude.com/docs/en/statusline) instead. AI Monitor then neither reads the access token nor sends usage requests to Anthropic.

1. Right-click the tray icon and choose **Claude quota source → Claude Code status line…**. Select **Copy setting and switch**.
2. Paste the setting inside the outermost braces of the `settings.json` file shown in the dialog. Separate it from other settings with a comma.
3. Use Claude Code in a terminal. After its next reply, the remaining limits appear below the prompt and in AI Monitor.

This source needs a Pro, Max or Ultra subscription. Only terminal sessions update it, because Claude Desktop does not run the status line. After 15 minutes without a new reply, the reading is shown as cached, and a usage label that is visible in Claude Desktop can fill in as described above. To switch back, choose **Claude Code sign-in** from the same menu. The line in the terminal stays until you remove the `statusLine` setting.

If you already use a custom status line, keep your setting and pass the same input on to the script that AI Monitor saves when you switch. In a Bash script:

```bash
input=$(cat)
printf '%s' "$input" | powershell -NoProfile -ExecutionPolicy Bypass \
  -File "$LOCALAPPDATA/AiMonitorNative/claude-statusline.ps1" > /dev/null
```

In a PowerShell script:

```powershell
$text = @($input) -join "`n"
$text | & "$env:LOCALAPPDATA\AiMonitorNative\claude-statusline.ps1" | Out-Null
```

## Data sources and privacy

| Data | Source |
| --- | --- |
| Task companions | AI Monitor saves conversation keys and pack IDs in local pins.json. Changing an assignment leaves the source app’s pins and provider defaults unchanged. |
| AI review | Local suggestions work offline. Optional OpenAI analysis sends excerpts from the selected conversation and may incur API charges. [Review controls and storage](#ai-review-with-a-personal-openai-api-key). |
| Companion Gallery | Explore requests the selected Official or Community catalog and missing previews from GitHub. Opening Companions can also refresh a missing or stale catalog for recognized gallery packs when automatic checks are enabled. Downloads use GitHub Releases. The gallery sends no prompts, account credentials or usage history. |
| Codex quota | The CLI bundled with the registered Codex Desktop installation, or a standalone Codex CLI on PATH. It reads rate limits using your existing ChatGPT sign-in. |
| Claude quota | The saved Claude Code sign-in under %USERPROFILE%\.claude, or the directory in CLAUDE_CONFIG_DIR. The app reads the access token for Anthropic's quota request and leaves the credentials file unchanged. Only Claude Code renews it. If that fails, AI Monitor reads the visible Code usage label through Windows accessibility. With the optional [status line source](#read-claude-limits-from-the-status-line), AI Monitor reads claude-statusline.json in its own data folder instead of the access token. That file holds the usage limits, API times and session IDs that Claude Code reports, and no conversation content. |
| Codex tasks | Local JSONL or Zstandard-compressed JSONL in sessions and archived_sessions under CODEX_HOME or %USERPROFILE%\.codex. Each completed user turn is a row. It includes linked child turns when the records support attribution. |
| Claude tasks | Local main-session JSONL under projects in the Claude Code config directory. Repeated records for the same assistant response are counted once. Input includes cache reads and writes. Linked subagent and workflow usage is included when the owner can be identified. Turns that a branched conversation shares with its original are counted once. |
| Claude sessions | Process ID, session ID and status from the sessions folder in the Claude Code config directory. Read-only. Used to notice permission prompts and closed terminals while a task is running, and to find the right window or workspace. |
| Codex pins | Read from the local Codex sidebar cache and thread metadata, with a local App Server fallback for older installations. No changes are written to Codex. |
| Claude pins | Read from local Code session metadata for one account and workspace. New pins append to the local order. General chats and Cowork are excluded. |

The first scan builds a local index. Later launches reuse unchanged transcripts and can show the last saved Codex trend while checking for changes. Files in `%LOCALAPPDATA%\AiMonitorNative` include conversation IDs, pin titles, display order, token counts and references to source records. Task details can show a prompt excerpt. Hide the token bar before sharing your screen if the titles or prompts are sensitive.

A task needs an eligible local transcript to appear. Task token counts describe recorded model usage, while quota percentages come from the subscription services. Quota checks do not send model prompts. Claude Code deletes terminal transcripts after 30 days by default, and their tasks then disappear from AI Monitor. Raise [`cleanupPeriodDays`](https://code.claude.com/docs/en/settings-reference#cleanupperioddays) in Claude Code's settings to keep them longer. The app keeps task previews in memory and saves appearance preferences and quota samples under `%LOCALAPPDATA%\AiMonitorNative`. On the first launch after upgrading, existing preferences, weekly samples, and alert state are copied from the previous data location if the new files are missing.

## Updates

Exit all older tray instances before manually replacing the EXE. Run `AIMonitor-win-x64.exe --help` to list commands without starting the monitor. Unrecognized arguments exit with an error.


### Upgrading from v0.2.8 or earlier

1. If **Start with Windows** is enabled, turn it off in the old tray menu. Choose **Exit**.
2. Download and run **AIMonitor-win-x64.exe** in a writable folder. Re-enable startup from the new tray menu if desired.
3. The native version copies missing preferences, quota history and notification settings from `%LOCALAPPDATA%\AiMonitor` into `%LOCALAPPDATA%\AiMonitorNative` on launch. Existing native settings take priority. The previous [v0.2.8 release](https://github.com/csfishy/AIMonitor/releases/tag/v0.2.8) remains available.

### Updating the native version

AI Monitor checks GitHub shortly after launch and once a day. Right-click the tray icon to check manually or disable automatic checks. Choose **Update and restart** to download the next version, or **Later** to keep working. The app verifies the file size and SHA-256 against GitHub release metadata before replacing the executable. Restarting closes active companions. Settings and quota history stay in place. After restarting, the new app removes the previous executable if it can verify its identity and the file is unlocked.

The v0.10.4 release includes **AIMonitor-native.exe** for early preview users. Both EXE downloads contain the same binary. Run only one. The final soft-rim preview uses this same executable. If you used an earlier v0.10.4 preview, exit it and replace it manually. The updater compares only the three-part version number.

## Build and test

Install Visual Studio with **Desktop development with C++** and a Windows SDK. Run these commands from the repository root in PowerShell.

```powershell
.\native\build.ps1
Set-Location .\native\bin
Start-Process .\AIMonitor-win-x64.exe -ArgumentList '--self-test' -Wait
Start-Process .\AIMonitor-win-x64.exe -ArgumentList '--smoke-test' -Wait
```

The first test writes sample screenshots and checks event parsing, quota calculations and companion behavior. The second opens a muted preview and renders the tray icon and tooltip without registering an icon with Explorer. Use the first test for screenshots. For interactive demos and real tray checks, reuse a single executable path across builds so Windows can reuse the same icon settings. Both `selftest.txt` and `smoke.log` should end with `PASS`.

Run `AIMonitor-win-x64.exe --community-check` for the offline gallery tests and sample screenshots. Check `community-check.log` for `PASS`. See the [community feed format](docs/gallery/README.md) for the separate publication path.

To test public gallery downloads separately, run `AIMonitor-win-x64.exe --gallery-check` from a writable folder. It downloads Luna to a temporary library, briefly displays a silent trial companion and writes `gallery-check.log` and preview images. The log ends with `PASS` on success.

The C++20 source is in [native](native). The build embeds the icon, PNG artwork and PCM audio, statically links the C++ runtime and uses Win32, Direct2D, DirectWrite, WIC and WinMM.

## License

[MIT](LICENSE). Based on [Tooblippe/codex-usage](https://github.com/Tooblippe/codex-usage) at commit 7801b0445f133bef3d8db0bdae1b9c5670389f4b. The native build includes [nlohmann/json](native/vendor/json-LICENSE) [miniz](native/vendor/miniz-LICENSE) and the [Zstandard decoder](native/vendor/zstd-LICENSE).

See the [bundled dependency notices](https://github.com/csfishy/AIMonitor/releases/latest/download/THIRD-PARTY-NOTICES.txt) for the release executable.
