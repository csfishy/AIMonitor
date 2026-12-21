# AI Monitor 0.9.0 Preview 6 for Windows x64

Exit the previous tray instance, then start **AIMonitor-win-x64.exe**.

Build 0.9.0.11 separates Claude Desktop Code from ordinary chat. Code tasks use local transcripts. A chat companion requires a recognizable Chat view in its own window. Unidentified views may miss short replies.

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
