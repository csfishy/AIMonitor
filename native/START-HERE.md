# AI Monitor 0.10.4 for Windows x64

Turn on **Settings → Token bar → Show remaining quota**. The number and colored ring show weekly quota. The outer glow shows five-hour quota when available. It fades from white to red below 35%. Hover over each ring to see the reset time. A thin, soft white rim indicates a weekly-only reading. Hovering over it shows the weekly reset.

If a Codex or Claude connection drops, the token bar dims the last reading. Hover to see its original time. Each cached reading disappears after 30 minutes or at its reset time, whichever comes first.

Exit the previous tray instance, then start **AIMonitor-win-x64.exe**.

**Check Codex pin sync.** Open Settings → Token bar → Pinned conversations. Pending means a sidebar entry has no matching local thread record yet. Other conversations keep syncing. AI Monitor retries about every 30 seconds and retains the previous list if no entries can be resolved. This build does not track cloud agent activity.

**Follow the newest task.** Open Settings → Token bar → Pinned conversations and enable Move live cards to the top. Completed cards keep their position. The Codex sidebar cache holds up to 10 local conversations and can include custom sections. Use + to add missing pins locally.

**Choose a task companion.** Right-click a pinned card and choose Task companion. Pick an installed companion or Use provider settings. Double-click the card to recall it.

**Find earlier work.** Click a card and press Ctrl+J to browse earlier turns, even while a task or review is running. Choose Back to live to see current progress. Press F6 for local context advice. For optional analysis, configure a personal API key in Settings → General → AI assistance. Check excerpts and estimated charges before sending. Automatic sending is off by default.

**Check the tray icon.** Codex is on the left and Claude is on the right. The fill shows weekly quota remaining. A white tick shows the five-hour quota when available. Higher means more remaining. A red fill means less than 20% remains for the week. A red stop sign means the weekly quota is exhausted and overrides the tick. Gray dots mean no data.

Right-click the icon and choose **Tray icon** to display both providers or give one the full width. AI Monitor keeps monitoring both.

**Open chat on the token bar** shows Task results first, even with desktop companions off. Choose Continue chat in Task results to open the source conversation when navigation is enabled. If Task results is disabled, the button follows your Open original chat setting. Double-clicking a card still recalls its companion or prompts you to enable companions.

**Right-click the token bar** to try the glass menu. Use the arrow keys to move, Enter to select and Esc to dismiss. Right-click empty space to browse recent conversations.

**Check task duration.** Open a completed task from a companion, then switch to an older reply and back. The result window, companion card and token bar use the same format, such as **45s**, **8m 32s** or **1h 23m 45s**. A recorded interval under one second appears as **&lt;1s**. A dash means timing is unavailable. AI Monitor rebuilds the local history index once after this update.

Double-click a desktop companion to open **Task results**. Pin the window with **Ctrl+P**, search with **Ctrl+F** and save a finished reply with **Ctrl+S**. To explore with sample data, extract the ZIP and run **Try-Task-Results.cmd**.

After a connection failure, quota checks can retry after 15, 45 and 120 seconds. Authentication and rate-limit errors skip these extra attempts.

Claude Desktop Code tasks use local transcripts. A chat companion requires a recognizable Chat view in its own window. Unidentified views may miss short replies.

## Use a finished reply

- Drag across the text, including links, then use **Copy selection** or **Ctrl+C**. Shift-click to extend the selection. Drag beyond the top or bottom edge to scroll. Selecting part of a table row copies that row as tab-separated text.
- Click the text to clear the selection. **Copy reply** copies the original Markdown. Each **Copy code** button copies just the code with its indentation.
- Click the download arrow or press **Ctrl+S** to save the entire finished reply as UTF-8 Markdown. Prompts and progress are excluded. Image and file references stay as links. Review any local paths before sharing.
- The folder button reveals the first available local file linked in the reply. After saving, it prioritizes that Markdown file while the result stays open. It never runs the linked file.
- Closing a long result or switching tasks saves the reading position for up to 80 completed replies in `%LOCALAPPDATA%\AiMonitorNative\result-positions.json`. It stores a hashed identifier, offsets and expansion flags. It never stores the text or search term. Scroll to the top before closing to forget a position. Offline demos do not persist reading positions.

## Find text in a task

Press **Ctrl+F** or click the magnifying glass. Search covers the current reply, including code and table cells, and the available progress messages, even when collapsed. It ignores letter case and excludes the original prompt. Search runs locally.

Use **Enter** or **F3** for the next match and **Shift+Enter** or **Shift+F3** for the previous one. The arrows wrap around. The stronger highlight marks the current match. **Esc** closes search first. Switching results clears the query.

During live work, search pauses automatic scrolling. Close search and select **Latest** or **New messages** to resume following. To try it offline, open a finished result in **Try-Task-Results.cmd** and search for `report`.

## Try task results

Double-click the mint companion while it works to follow public progress messages. Scroll up to pause following. Click **New messages** to catch up. After completion, expand **Progress** above the reply. The timeline depends on messages written by Codex or Claude Code. Thinking, tool calls and raw tool outputs are excluded. It retains the latest 512 entries or 262,144 UTF-16 units per task, with up to 32,768 units per message.

Extract the ZIP and launch **Try-Task-Results.cmd** for an offline demo. Double-click the orange companion during the first few seconds to see a sample question. After completion, double-click a companion or click its result card. Use the arrows to compare two sample results. The demo never opens a real conversation.

- Right-click a companion for the glass menu. Select **Put companion away**, or manage its conversation pin when available. Use the arrow keys and Enter to choose, or Escape to cancel.
- Click the pin next to Close or press **Ctrl+P** to toggle **Keep on top**. It starts enabled and is independent of conversation pins.
- Drag any edge or corner to resize the reader. Text, tables and photos follow the available space. Double-click an empty part of the header to restore the default size. Regular mode remembers the size and pin setting across launches. Offline demos do not save preferences.
- Drag the title bar to move the reader. Scroll with the wheel, scrollbar or Page Up and Page Down. Press Esc to close.
- Use **Prompt** to reveal the original request. Use the left and right arrows for older and newer results in the same conversation. Available history depends on local logs and the task index.
- Fenced code uses a monospace font and basic syntax colors. **Copy code** copies only that block with the original indentation. **Copy reply** retains the original Markdown.
- Pipe tables with up to ten columns wrap their cells. Select a table and press Ctrl+C for tab-separated values.
- Click a local file link to select the file in Explorer. This does not launch the file. HTTP and HTTPS links open in the default browser. The demo includes a link to this guide.
- Click a preview image. Use the wheel or + and − to zoom up to 8× the fitted size. Drag to pan. Click the percentage or press 0 to reset. Left and Right switch images. Esc returns to the same reading position.
- The reader previews up to eight linked local PNG, JPEG or WebP files on fixed drives, subject to size and decoder limits. Online images are never fetched. Unavailable images retain their link text.
- For real conversations, enable **Task results** and **Open original chat** in Desktop companions. **Continue chat** closes the reader and opens the original app. Completed companions rest. **Reply in app** takes you back to an active question without approving or submitting anything.
- All prompt entry, model selection and approvals stay in the original app. The reader does not use the clipboard to verify conversations.

Codex tasks sent to another existing conversation get a separate companion and Live status on the receiving pin. Spawned subagents still appear as mini companions.

## Choose how to share

- **Cloud** in Settings → Companions sends a validated ZIP for private review after your confirmation. Use the same GitHub or Google account to track the decision. Approval and publication are separate.
- **Export** shares an .aimon-pet directly with a friend.
- **Submit → Save review ZIP** creates an unencrypted local file for manual handoff.

## Try it safely

1. Extract the entire ZIP and run **Try-Cloud.cmd** to practice submission, review and publication without a network connection. Reject a sample and open **My submissions → Review & revise**. Live review adds browser pairing, quotas, waiting for a reviewer and public verification. Practice data disappears on exit.
2. **Try-Community.cmd**, **Try-Submission.cmd** and **Try-Review.cmd** are separate offline demos. **Try-Gallery.cmd** and **Try-Update.cmd** use the public gallery.
3. **Review-Community.cmd** is a real manual review tool for maintainers.

Read [GALLERY.md](GALLERY.md) or [繁體中文指南](CLOUD.zh-TW.md) before submitting real artwork.
