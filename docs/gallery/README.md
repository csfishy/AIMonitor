# Community catalog v1

This directory contains a [starter catalog](community/catalog-v1.json) and [JSON Schema](community-v1.schema.json) for a separate collection in the [gallery repository](https://github.com/csfishy/AIMonitor-Gallery). They are local development files. The desktop app reads the gallery repository's main branch.

## Private submissions in v0.8.1

For online submission, see the [cloud workflow](../../native/GALLERY.md). The following steps describe the manual ZIP workflow.

**View public files** lists the catalog, public credit registry, preview, release and files inside the sanitized pack. Review every sprite sheet, filename, sound and license for personal content before sending. Nested fields have type and length limits. Optional LICENSE files must contain readable UTF-8 text. Both submission and review enforce these rules.

Use **Companions → Submit** to package original work. **Create & share → Advanced → Submit a companion** also accepts a local file. Offline imports retain their existing requirements. A submission needs a public author name, license, minimum app version and a description in English or Traditional Chinese. Confirm rights for all artwork and sounds. The original pack and installed library stay unchanged.

Save to a private local folder or an agreed private shared folder. The submission must reach the maintainer through a private channel. Saving a ZIP locally does not send it to the cloud service. The ZIP itself is unencrypted. Folder access and any cloud synchronization are controlled by the folder owner.

### Receiving a package

In PowerShell, capture the JSON report from the executable and wait for its exit code.

```powershell
$report = & .\AIMonitor-win-x64.exe --validate-submission .\community.example-v1.0.0.zip | Out-String
if ($LASTEXITCODE -ne 0) { throw 'Submission validation failed' }
($report | ConvertFrom-Json).submission.listing
```

Validation reads in memory. It writes no report file and installs nothing. An invalid or inaccessible file returns 1, incorrect arguments return 2. A valid report contains `valid: true`, the outer ZIP SHA-256 and the pending submission document. Its contents do not establish authorship, license validity or approval.

| Entry | Accepted contents |
| --- | --- |
| `submission.json` | UTF-8, at most 32 KiB. The required fields are `schemaVersion: 1`, `status: "pending"`, `rightsConfirmed: true` and `listing`. The catalog row has `approved`, `official`, `builtin` and `featured` all set to false. |
| `companion.aimon-pet` | A derived pack up to 32 MiB with the community ID, public metadata, referenced sprites and sounds, plus LICENSE if present. |
| `preview.png` | A thumbnail generated from the idle pose. Acceptance limits are 512 × 512 pixels and 2 MiB. |

Keep the original review ZIP intact. The application writes three stored entries with no additional files. It checks for ambiguous keys, unsupported paths, invalid images and audio, inconsistent metadata, incorrect hashes and duplicate files. The public catalog parser rejects pending rows. Use the original creator's identity and the last public version to check for conflicts, including when the creator prepared the submission offline. Compare the thumbnail to the actual animation.

Run `--submission-check` from a writable test directory for the isolated regression suite. Use `--demo-submission` to practice in memory.

## Review and publication in v0.8.1

### Set up the review center

Use **Try-Review.cmd** or `--demo-review` to practice with temporary files. A practice revision fails the publishing tool's preflight. Practice, **Review-Community.cmd** and your regular monitoring session each use a separate process. Check the heading before making a decision.

1. On first launch import the current public community catalog. **Start empty** is only for a repository with no public community catalog. It creates a private version 0 baseline. The first approval produces catalog version 1.
2. Keep the local history at `%LOCALAPPDATA%\AiMonitorNative\CommunityReview\.aimonitor-review` private. It holds attribution and version history for delisted IDs. Back it up as a unit. A public catalog alone cannot reconstruct past withdrawals or decisions.
3. Select a separate private folder containing the original pending ZIPs. Only ordinary top-level files are read. Copy cloud placeholders to a local folder first. The app skips links, nested folders, duplicate submissions and decisions it has already recorded. Invalid ZIPs stay blocked. Refresh to discover new submissions. Each scan allows 128 ZIPs, 256 MiB and 4,096 directory entries. Split larger batches into separate folders. You can cancel during enumeration and reading.
4. Verify the creator independently. Choose **Check media**. Inspect the thumbnail, complete sprite sheets and every frame with its closed-eye comparison. Use the original-size view for details. Listen to each sound to completion. Failed playback does not count. Read the descriptions and license. The reviewer must confirm identity, distribution rights and content. An identical author string cannot establish ownership.
5. Approval, rejection and delisting each need confirmation. A repeated click in the same place cancels. Rejections and delistings require a private reason. The app never sends a rejection message. If the submission changes, refresh and review the new file.

### Local decisions

**Catalog** shows the proposed local state, which may be ahead of GitHub. **History** shows decisions in reverse chronological order. Use **Open decision folder** to locate a revision. The eight-digit decision number includes rejections, so it can differ from the public catalog version.

Each revision contains `private/decision.json`, `private/base.json` and `private/catalog.json`. An approval also creates the next `public/community/catalog-v1.json`, one preview and one versioned `release` asset. A delisting stages just the next public catalog. A rejection produces no public files and leaves the catalog version unchanged. The original ZIP stays in the inbox. Local decisions are written as a unit. Stale writers must reload.

### Publishing from a trusted installation

Use PowerShell 7.4 or later in the extracted application folder. Keep the publisher and matching executable together. Only use your own private decision directory. An incoming ZIP is never a publication source.

```powershell
$revision = Join-Path $env:LOCALAPPDATA 'AiMonitorNative/CommunityReview/.aimonitor-review/00000001'
& .\AIMonitor-win-x64.exe --validate-revision $revision | Out-String
.\Publish-Community.ps1 -Revision $revision
```

Both commands run offline. Use the matching v0.8.1 executable and publisher. A historical record can have `valid: true` and `publishable: false`. Obsolete approvals cannot be published. They validate the decision chain, previous and next catalogs, permitted changes, release bytes and preview hashes. Never upload a decision directory. It contains private records.

Only when ready to publish, an authorized maintainer may explicitly add `-Publish` to the last command. It uses the maintainer's GitHub CLI session on github.com. The target is fixed to `csfishy/AIMonitor-Gallery`. Publish current decisions in order. Skip rejected and superseded decisions. If a creator cancels before publication, delist the approved item locally. A later approval is rebuilt from the checked live catalog without uploading cancelled items. Public catalog versions may skip numbers. A delisting of an unpublished item requires no public write.

The tool verifies the uploaded asset in a draft. It commits the catalog, preview and ownership registry together against the expected main branch head. Only then does it make the draft public. The local desk cannot save decisions during the final upload and publication. Use one maintainer at a time across machines.

If a transfer or commit fails, an unpublished draft may remain visible to repository maintainers. If the commit succeeds but the last step fails, the public listing may temporarily lack a download. Retry the same current decision. The script verifies the asset and preview before completing it. Reconcile any competing changes first. Never manually publish a cancelled draft. Delisting leaves older releases and installed files intact.

The public registry retains the ID, credit and highest released version after delisting. On the first upgrade the tool checks prior public catalogs in Git history. Incomplete history blocks publication. Keep private backups of the desk. A changed creator credit also blocks ordinary client updates.


### Regression checks

- `--moderation-check` exercises review, conflict handling, archive changes, delisting, approved file verification and the bilingual UI using temporary fixtures.
- `native/test_moderation.py` exercises the packaged practice window. `native/test_review_release.py` checks an extracted publisher with a native verifier and no GitHub CLI.
- `native/Test-PublishCommunity.ps1` replaces the transport with offline fixtures to test retries and conflicts.

## Publication layout

| File in AIMonitor-Gallery | Purpose |
| --- | --- |
| `catalog.json` | Existing Official feed. Keep its schema and content independent. |
| `community/catalog-v1.json` | Only reviewed and approved third-party releases. An empty list is valid. |
| `community-owners-v1.json` | Creator credits and highest published versions, including delisted IDs, bound to the public catalog hash. |
| `community/<slug>/preview.png` | Approved PNG thumbnail, up to 512 × 512 and 2 MiB. |
| GitHub Release `community-<slug>-v<version>` | The verified `.aimon-pet` file, up to 32 MiB. |

Use a unique stable ID of the form `community.<slug>`. The suffix must match the thumbnail directory. Use a single lowercase slug with letters, numbers, hyphens or periods. Start with a letter or number. Avoid repeated periods, reserved Windows filenames and trailing periods.

## Maintainer checks

1. Keep pending submissions private. Check the author, permission to distribute artwork and sounds, license, preview and contents before approval. The public catalog has no pending or rejected state.
2. Run `AIMonitor-win-x64.exe --validate-pack <file.aimon-pet>`. Check the manifest against the listing, including author, license, role, minimum app version and action and sound counts. Use a higher pack version for changed bytes.
3. Verify the exact byte size and lowercase SHA-256 of the release archive and thumbnail. Keep all assets on the gallery repository. The client constructs the URL from fixed hosts and validated path components.
4. Mark approved entries with `approved: true`, `official: false` and `builtin: false`. Increment the independent community catalog version on every change, including removals. Validate with PowerShell 7.4 or later from this directory.

```powershell
Get-Content -Raw ./community/catalog-v1.json | Test-Json -SchemaFile ./community-v1.schema.json
```

Schema validation checks the structure. The desktop parser also checks duplicate IDs and JSON keys, UTF-8 byte lengths, thumbnail paths and metadata. It rejects the entire invalid revision and keeps the last valid list. Removing a listing does not uninstall local copies. Approval is a maintainer decision. The flag is not proof of authorship.

## Local exercise

Run `AIMonitor-win-x64.exe --community-check` in a writable directory. It exercises validation, rendering, filters, review, trials, installation, updates to the catalog and withdrawal using generated fixtures. The sample companions in `--demo-community` belong to that temporary session. Do not publish them as real community contributions.
