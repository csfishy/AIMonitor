# AI Monitor v0.8.2 · Publishing community companions

## Track your submission

Sign in through **Settings → Companions → Cloud**. Sign-in lasts up to four hours by default and ends locally when you exit. On a private PC you may choose 30 days. Windows protects the saved session and local receipt data, including listing fields for corrections. Sign out to remove the saved session. Local history is separate for each account. GitHub and Google are different accounts.

While signed in, AI Monitor checks for changes on opening settings and roughly every 30 minutes for pending work or a reviewer. Windows notification settings apply. Published packs celebrate with an installed companion when enabled. No automatic download occurs. **Copy link** shares the GitHub release.

Rejected? Choose **Review & revise**, select the corrected original pack and validate again. The rejected version can be reused unless already approved. An approval reserves the ID and credit even if its ZIP expires. Use a higher version after approval. Each new reservation, including abandoned uploads, counts against three per rolling day. At most three may be open. The preview holds 128 MiB or 128 archives. Check ZIP size and capacity before confirming.

Private comments are limited to 300 plain-text characters. Pending files expire after 30 days and decided files after seven. Receipts generally last 90 more days, with active publication records retained. Audit events last 180 days. Creator ownership persists. Delisting does not recall downloads.

## Try cloud review offline

Run **Try-Cloud.cmd** after extracting the ZIP. Submit a sample or choose your own original pack. Validate the files, check distribution rights and confirm the simulated submission. Open **Review inbox**, inspect the artwork, frames, sounds and licensing and approve or reject. Check the outcome in **My submissions**. The practice inbox stays in memory. It never connects to the Worker.

In the regular app open **Settings → Companions → cloud icon**. The preview uses the system browser to sign in. Disabled providers require administrator setup. See **Cloud-Sign-In.md** in the ZIP and **CLOUD.zh-TW.md** for the preview callback URLs. You can still save a local ZIP and use all existing local tools. Only an explicit final confirmation sends a verified ZIP.

In offline practice, open **Approved → Preview…** and try cancelling, publishing and delisting. No public changes are made.

## Publishing as the designated GitHub reviewer

Use the 0.8.2 Worker and the standalone AIMonitor executable. For desktop publication and delisting, install GitHub CLI in `Program Files\GitHub CLI` and check that `gh auth status` identifies a maintainer with write access to csfishy/AIMonitor-Gallery. Only the optional manual publication workflow below needs PowerShell and the bundled script.

The desktop applies the verified catalog after publication or delisting. Reopening the community gallery displays the cached list while checking for changes in the background. Delisting preserves installed copies.

Approval is private. Within seven days open **Approved → Preview…** and check attribution, artwork, license and version. Older approvals require another inspection. **Confirm publication makes the companion public.** The desktop stages the decision, invokes the local publisher, checks the anonymous download and records the result. Keep your private CommunityReview folder. If interrupted, check permissions and reopen the same preview after five minutes. Retry verification when the catalog cache catches up. Delisting removes the listing only. Existing release downloads and installations remain available.

The manual ZIP and review workflow below remains available.

## Try the review center first

Extract the ZIP and run **Try-Review.cmd** or start `AIMonitor-win-x64.exe --demo-review`. Practice, the private review desk and your regular monitor can stay open together. The demo uses a temporary inbox, two submissions and one local listing. Closing the window removes the practice workspace.

1. Select Momo in **Inbox**. Compare the submitted preview with the actual sprites. Use the arrows to choose a pose. Open the media inspector to check the cover, complete sprite sheets and every frame, including the closed-eye view. Confirm each item. Listen to every sound through the end. If playback fails, retry or practice with Sora, who has no audio. **View details** shows both descriptions, hashes and any separate license text. Use the wheel or arrows to read long entries.
2. Check the two review boxes and select **Approve**, then **Confirm approval**. A second click in the same place cancels. **History** shows the decision.
3. Return to **Inbox**, reject Sora and select a reason. Rejections stay private. Open **Catalog** and delist a companion. This leaves existing installations alone.
4. Switch between English and Traditional Chinese in the header. The monitor's own language stays unchanged.

## Real review workspace

Only a maintainer needs **Review-Community.cmd** (`--review-center`). It keeps decisions under `%LOCALAPPDATA%\AiMonitorNative\CommunityReview\.aimonitor-review`. Keep that location private. On first use, import the current public **community** catalog. Choose **Start empty** only if the community catalog has never been published. Keep using this workspace to preserve ownership and version history, including delisted IDs.

Use **Select inbox** to open a separate folder containing the creators' original ZIPs. The reviewer reads ordinary files in that folder only. Copy cloud placeholders to a regular private folder first. Click **↻** to refresh. Each batch is limited to 128 ZIPs, 256 MiB and 4,096 directory entries. Split larger collections into separate folders. You can cancel during enumeration and reading. New and changed submissions are checked again. Identical submissions already reviewed are hidden. Unreadable entries cannot be approved.

Independently verify the creator's identity and redistribution rights. Matching credit text alone cannot prove identity. Approval stages an immutable local revision. Rejection does not send a message. Delisting prepares a revised catalog and keeps existing downloads and installations. A local decision does not change GitHub.

## Verify a release offline

In **History**, select an approval or delisting and choose **Open decision folder**. Keep the entire decision history in place. Open PowerShell 7.4 or later in the extracted application folder. Substitute the actual decision number in these commands.

```powershell
$revision = Join-Path $env:LOCALAPPDATA 'AiMonitorNative/CommunityReview/.aimonitor-review/00000001'
& .\AIMonitor-win-x64.exe --validate-revision $revision | Out-String
.\Publish-Community.ps1 -Revision $revision
```

The script defaults to an offline preview. Never attach the review folder or original submission ZIP to a public issue. Only the repository maintainer should run the trusted script with `-Publish` and an authorized GitHub CLI session. That explicit step can create a public release and update `csfishy/AIMonitor-Gallery`. Use this version of both the script and the executable. Publish current decisions in order. Skip rejections and superseded approvals. Delisting before an initial publication cancels that approval. The tool verifies a draft first, commits the catalog and ownership records, then opens the download. If interrupted, retry the same revision. A conflicting live catalog requires reconciliation.

Use **View public files** before submitting. Check artwork, filenames and license text. Use UTF-8 for LICENSE. The unencrypted ZIP belongs in a private folder. Only published IDs, credits and versions enter the public ownership registry. These remain there after delisting. A changed creator credit blocks ordinary updates.

Run `--moderation-check` in a writable test directory for the isolated review suite.

## Practice privately

Extract the ZIP and run **Try-Submission.cmd**, or start `AIMonitor-win-x64.exe --demo-submission`. Close other demo sessions first. The normal monitor can stay open.

1. Edit Momo’s public creator name. Clear the name and select **Validate pack** to see how a missing credit is handled.
2. Enter a name, validate again and inspect the listing. Use **Back to edit** to revise it. Any revision clears the rights confirmation.
3. Check the simulated permission box and choose **Simulate save**. This runs the checks in memory. No sample is installed, written or sent.

## Prepare a real submission

1. Open **Settings → Companions**. Select your original local companion and choose **Submit**. If the current selection is built in or downloaded, **Submit** opens a file picker. You can also use **Create & share → Advanced → Submit a companion** to select an original `.aimon-pet` or `manifest.json` without installing it.
2. Confirm the community ID suffix, author credit, license and minimum app version. Enter at least one description. If one language is blank, the listing uses the other for both. Keep your ID and increase your pack version for updates.
3. Select **Validate pack**. Review all public content, including any LICENSE file and the artwork and sounds. Confirm your distribution rights only if you have permission.
4. Choose **Save review ZIP**. Pick a private folder. Existing submissions with the same ID and version are never replaced. Share the ZIP privately with the maintainer or use a private folder they have shared with you. For online delivery and status tracking, use the cloud icon and sign in before creating a submission.

The ZIP contains `submission.json`, `companion.aimon-pet` and `preview.png`. The original pack is unchanged. The submission copy omits the separate reference image, identity file, README and unused assets. This is an ordinary ZIP without encryption. Keep it out of public issues, repositories and public links.

Reviewers can run `AIMonitor-win-x64.exe --validate-submission PATH.zip` and read the JSON report on stdout. Exit code 0 means the pending ZIP passed technical checks. A human still needs to check authorship, permissions and content. Run `--submission-check` in a writable directory for the offline regression checks.

## Start with the offline community demo

1. Extract the ZIP and double-click **Try-Community.cmd**. The standalone equivalent is `AIMonitor-win-x64.exe --demo-community`. Close any other demo first. The regular monitor can stay open.
2. In **Community**, switch between **All**, **Codex** and **Claude**. Momo works with both tools. Sora supports Codex and Kinako supports Claude.
3. Choose a card, play its animation, and try it on the desktop for up to 60 seconds. The samples have their own sounds. Use **Listen** on the completion scene to hear one.
4. Choose **Install**. Check the author, license and pack ID. The right button now cancels. Choose **Confirm install** on the left to open **My packs** and try a provider assignment.
5. Switch back to **Explore** to see which packs you installed. Close the demo to discard them. The three examples are generated in memory and never appear in the public catalog.

## Browse community releases

In the regular monitor, open **Settings → Companions → Explore → Community**. The public feed is separate from **Official**. Only approved community entries can be listed. Check the creator and license before installing. The gallery will never replace your own local pack just because its ID matches a listing.

The new feed has not been published with this test build. An empty or unavailable Community page offers **Try three sample pets** to open an isolated window. The official catalog remains available. Pending submissions stay separate from the public catalog. The review center prepares local revisions. The maintainer publishes them separately.

## Try the gallery without changing your setup

All demo launchers follow the Windows display language and leave your saved preferences untouched.

1. Extract the portable ZIP into a folder. Double-click **Try-Gallery.cmd** or run `AIMonitor-win-x64.exe --demo-gallery`.
2. Select **Official**, then choose Luna, Moku or Poka using the cards, the mouse wheel or the left and right arrow keys. Each page shows the supported providers, version, author, action count and sound count.
3. Choose **Preview animation** for Luna. The first preview or trial fetches 19.1 MiB from GitHub and verifies it in memory. Pause the animation or use the arrows beneath it to change scenes. **Listen** plays one sound if enabled.
4. Choose **Try on desktop**. The companion waves, tries a few jobs, reacts to guidance and takes a nap. Hover to see a squint, click for a wave or drag to lift. The desktop trial is silent and ends after 60 seconds. Click the countdown’s **×**, right-click the companion or choose **End trial** to stop sooner. Esc also ends it when Settings has focus.
5. Select **Install** to reuse the verified preview and open **My packs**. Select **Apply to Codex** or **Apply to Claude**. You can also try local packs directly from **My packs**. Close the window to discard this demo session.

This mode can run alongside your normal monitor. It uses a temporary library, skips task monitoring and starts with the two built-in companions. It requires a connection to fetch the catalog and artwork.

## Try a pack update

1. Close the other demo, then double-click **Try-Update.cmd** or run `AIMonitor-win-x64.exe --demo-gallery-update`. Wait for Luna’s artwork to load. A simulated v0.9.0 exists only in memory. The version on the right is the real release from the public catalog.
2. Preview the new version or try it on your desktop. Click **Update** twice in the same spot. The second click lands on **Cancel**, leaving the simulated copy unchanged.
3. Select **Update** again, then **Confirm update** on the left. The gallery verifies the new pack or reuses the verified preview. **My packs** opens with the new version selected. Close the demo to discard all changes.

## Update an installed pack

Open **Settings → Companions**. With automatic checks enabled and a recognized gallery pack installed, opening this page checks the catalog if the local copy is over six hours old or missing. Choose **Check online** to request a fresh check or **View update** to compare versions. Only the catalog is checked automatically. Installing a replacement requires your confirmation.

Successful updates keep favorites, random lists and provider assignments. Active companions continue using their original artwork until dismissed. New companions use the new version. The previous pack is removed after a successful save, so export it first if you want to keep it. Canceling or failing validation leaves your installed version in place. If saving the settings fails, AI Monitor discards new files from that attempt and preserves earlier files.

If a companion disappears from the catalog, **Open in My packs** takes you back to your local copy. Choose another card to continue browsing. AI Monitor keeps the latest valid catalog when a server returns an older revision.

AI Monitor preserves unrecognized or edited pack contents under `%LOCALAPPDATA%\AiMonitorNative\Quarantine` for inspection. If another process locks a file, cleanup pauses after three failed attempts and tries again on the next launch.

The gallery recognizes packs installed through Explore and the original Luna 1.0.0 release from earlier builds. It protects unrelated local packs with matching IDs, skips downgrades and blocks updates that would drop a provider in use. To update your own pack, use **From file** and choose a higher version with the same ID.

## Preview and trial behavior

The gallery holds one downloaded pack in memory at a time. You can switch to a built-in companion and back without downloading it again. Leaving Explore releases the temporary pack. Choosing another companion ends the current trial, as does leaving the companion page. Minimizing the window pauses the gallery animation while the desktop countdown continues.

A trial stays separate from task notifications. It never changes your provider assignments, opens a conversation, creates a token record or uses an AI service. It does not consume a slot in your idle companion limit.

## Keep Luna for real tasks

Exit any other running copy of AI Monitor from its tray menu. Run **AIMonitor-win-x64.exe** without arguments. Open **Settings → Companions → Explore** and choose Luna. Select **Install**. Once verification has finished, select **Apply to Codex** or **Apply to Claude**. Repeat to use Luna with both. Start a new task to see the change. Existing companions keep their original artwork until dismissed.

If your local pack is current or has an unrecognized source, open it in **My packs**. To repair a broken pack, import its original file again. Manual imports also work without a gallery connection.

## What gets downloaded

- The [gallery repository](https://github.com/csfishy/AIMonitor-Gallery) provides separate official and community catalogs. Opening a collection requests its catalog and any missing previews. In normal mode, AI Monitor reuses a valid catalog for six hours. **Refresh** requests a new copy immediately.
- If a refresh fails, the last valid catalog and saved images remain available. The `Gallery` and `CommunityGallery` caches under `%LOCALAPPDATA%\AiMonitorNative` each have a 100 MiB target. AI Monitor removes old thumbnails first and keeps installed packs separate.
- Optional packs are fetched from GitHub Releases on request. AI Monitor verifies the archive size, SHA-256, manifest, compatibility and media before installation. The digest comes from the same official repository as the catalog.
- Gallery requests contain no account credentials, conversation text or task history. No GitHub sign-in is needed.

## Build and verify

Run `.\build.ps1` from the native source directory. In `bin`, run `AIMonitor-win-x64.exe --self-test` and `AIMonitor-win-x64.exe --smoke-test`. Run `AIMonitor-win-x64.exe --community-check` to test the community workflow offline with a disposable library and a brief desktop trial. The separate `--gallery-check` command needs a network connection. It tests a real download in a temporary library, briefly shows a silent trial window and writes `gallery-check.log` and preview images to the current folder. Return to the native directory and run `.\package-preview.ps1 -Gallery -PreviewDir .\bin` to rebuild the portable ZIP.
