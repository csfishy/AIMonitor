# Private submissions for AI Monitor 0.8

A Cloudflare Worker accepts creator submissions and keeps the review queue private. The desktop validates the archive locally before upload. The reviewer downloads the exact bytes, verifies the digest and runs the desktop validator again. The Worker never extracts, executes or renders uploaded content. Treat the archive and all author-supplied metadata as untrusted until reviewed.

Only the designated GitHub reviewer can inspect the queue, decide or export an approved ZIP. Approval keeps a private record and makes the archive available to the reviewer for seven days. Publishing to AIMonitor-Gallery is still a separate, explicit step. The Worker has no gallery write credentials or public archive URL.

## Upgrade to 0.8.2

Apply migrate-082.sql once to an existing 0.8.1 database before deploying the Worker. Fresh databases use schema.sql directly. GET /v1/usage returns account limits and the maximum currently admissible file size. Only the reviewer receives storage and queue totals. Decision feedback stays in private receipts. Do not copy it to logs or gallery files.

## Desktop publication in 0.8.2

Apply the additive publications table and triggers from schema.sql before deploying this Worker. Old approvals without a rules-v1 digest must be inspected again. POST /v1/review/{id}/publication accepts preview, begin and finish for publish or withdraw. The reviewer, creator, ZIP, module digest, edition and current ownership must agree. A five-minute lease serializes publication attempts. The desktop supplies the pinned Git head and performs writes locally using GitHub CLI directly from Program Files. The desktop workflow requires no PowerShell or external script. The Worker checks the public catalog at a specific commit and checks the public release asset digest and size before marking the edition published. The Worker uses the existing GitHub OAuth app credentials for public API reads on api.github.com only. It rejects redirects. Without app credentials, shared anonymous API limits can delay verification. Raw catalog requests and desktop gallery downloads remain anonymous. The Worker has no repository write token.

Keep published metadata for later delisting. The normal seven-day cleanup still deletes the private ZIP. Delisting does not delete a release, tag, thumbnail or installed copy. Use the offline demo for QA. A real confirmation targets the public gallery.

## Preview deployment

The Windows client contacts the private origin after explicit use of the submission feature or restoration of an opted-in session. An authenticated client can check receipts in the background. Its public `GET /v1/auth/providers` response consists of two booleans. Each provider stays disabled until both of its secrets exist. No cloud identity is required for anonymous gallery browsing or local practice. Use the numeric GitHub identity for the reviewer. The production service excludes test sessions, Node adapters and browser automation.

This preview uses a dedicated D1 database, the D1 storage switch and an hourly cleanup trigger at minute 17. The ignored wrangler.preview.local.jsonc describes the deployed resources without OAuth secrets. Keep the default local template separate. To verify a new build run the native cloud check, the loopback test with its disposable server, and test_cloud.py against a packaged ZIP. Then confirm a creator cannot see the review queue on the live service, and use actual provider accounts to verify intake before inviting other users.

The opaque user identifier and verified pack ID can support optional community features later. Keep private review records separate from any public engagement statistics. Do not count review downloads as public downloads. This version does not track user activity in the public gallery.

## Run locally

Run these commands from this directory using Node.js 26 and Wrangler 4.36 or newer. The Node tests use only built-in modules, isolated in-memory SQLite databases, a local R2 double and mocked identity providers.

```powershell
node --test auth.test.mjs submissions.test.mjs
npx wrangler@4 d1 execute aimonitor-cloud --local --file=auth.sql
npx wrangler@4 d1 execute aimonitor-cloud --local --file=schema.sql
npx wrangler@4 dev --local --ip 127.0.0.1 --port 8787 --test-scheduled
```

The checked-in configuration uses a placeholder D1 ID, local storage and a loopback origin. Sign-in requires the separate test registrations in [Desktop sign-in](AUTH.md). Keep local test credentials in ignored `.dev.vars`. Never copy the loopback fixture or its synthetic sessions into a shared environment. `worker.mjs` is the sole deployment entry point.

For an isolated native transport test, stop Wrangler and start `loopback.test-server.mjs` with `AIMONITOR_LOCAL_CLOUD=1` in a disposable development environment. It binds only to `127.0.0.1:8787` for ten minutes, creates synthetic local identities and discards its state on exit. Use only synthetic ZIPs. Other processes on the same computer can access that fixture. The optional `--memory-r2` flag substitutes the in-memory bucket for D1 preview storage.

## Configure a private environment

1. Copy `wrangler.jsonc` to an ignored file such as `wrangler.preview.local.jsonc`. Pass that file with `--config` to every Wrangler command for this environment. Set an exact HTTPS `PUBLIC_ORIGIN` and route only that hostname to the Worker. The template leaves workers.dev and preview URLs disabled.
2. Bind an isolated D1 database as `DB`. Apply `auth.sql` and `schema.sql` in order. Keep automated backups of the ownership records according to your retention policy. Maintain the cron trigger every ten minutes.
3. Select **one** storage mode below. Keep bindings unchanged for outstanding submissions. A storage migration requires draining or migrating all live objects first.
4. Follow [Desktop sign-in](AUTH.md) for `ADMIN_GITHUB_ID`, identity provider credentials, callbacks and browser verification. Keep browser URLs, cookies, ZIPs, private IDs and authorization headers out of logs and analytics. Use distinct local, staging and production databases and secrets.
5. Import the trusted ownership registry below before opening intake. Check a real signed-in creator and a reviewer in staging, including a rejection and a private export. Verify the native client points to exactly the same origin. Monitor storage, expired tickets, scheduled cleanup errors and [Workers usage limits](https://developers.cloudflare.com/workers/platform/limits/).

### Storage options

| Mode | Bindings | Active reservation cap |
| --- | --- | --- |
| Private R2 | Bind `BUCKET`, omit `D1_PREVIEW_STORAGE` | 8,000,000,000 bytes and 5,000 objects |
| Bounded D1 preview | Remove `r2_buckets` and set `vars.D1_PREVIEW_STORAGE` to the string `"1"` | 128 MiB of ZIP data and 128 objects |

R2 uses the [Workers R2 API](https://developers.cloudflare.com/r2/api/workers/workers-api-reference/) with a create-only condition and an expected SHA-256 checksum. Use a dedicated private bucket. Disable public access, custom bucket domains and public listing. A 40-day lifecycle rule for `inbox/` provides a fallback for orphaned objects.

The preview stores 1 MiB chunks as base64 in a separate table, with a maximum encoded payload of 1,398,104 bytes per row. Reservation limits apply to raw bytes. Encoded data, metadata, indexes and SQLite overhead consume additional space. Each part is bound to a ticket in the receiving state. Only a complete, matching digest allows the atomic transition to pending. A ZIP header check is just an early format check. The desktop validates the actual module. Interrupted uploads remain private until cleanup. Test realistic ZIP sizes under the target [D1 limits](https://developers.cloudflare.com/d1/platform/limits/) and CPU budget before opening public intake. A valid 35 MiB archive can still exceed a deployment's execution budget.

### Reserve existing community IDs

Obtain `community-owners-v1.json` and `community/catalog-v1.json` from the same trusted commit of AIMonitor-Gallery. Preserve the exact catalog bytes, including line endings. Include retired listings from the registry. Resolve any missing legacy ownership history with the existing gallery publisher before accepting claims.

```powershell
node seed-owners.mjs community-owners-v1.json community/catalog-v1.json seed.local.sql
npx wrangler@4 d1 execute aimonitor-cloud --local --file=seed.local.sql
```

Inspect the generated SQL and check the resulting owner count. The offline tool checks the catalog hash, active records and metadata. It reserves new IDs with a null creator and leaves existing mappings intact. A legacy owner must prove control of the original identity to the operator before a manual, audited binding of the verified internal account ID. Never link by display name. The service preserves the credited author and requires a greater numeric three-part version for every later approval.

## Desktop API

Use `Authorization: Bearer <session>` as described in [Desktop sign-in](AUTH.md). Desktop clients omit `Origin`. JSON bodies use UTF-8 and `application/json`. The maximum JSON request size is 4 KiB. HTTP errors return `{"error":"code"}`. The Worker sets `Cache-Control: private, no-store`.

| Route | Request and result |
| --- | --- |
| `POST /v1/submissions` | Send `sha256` as 64 lowercase hex characters and `size` as an integer from 1 to 36,700,160 bytes. HTTP 201 returns `id` and `status`. A duplicate active ticket for the same creator and digest returns HTTP 200. |
| `PUT /v1/submissions/{id}/content` | Send the exact raw ZIP with `Content-Type: application/zip` and exact `Content-Length`. Only the creator can upload. HTTP 200 returns `id` and `status`. The first successful upload is immutable. |
| `GET /v1/submissions` | Returns the creator's own receipts, newest first. Rejections include a category and optional private plain-text feedback of up to 300 characters. |
| `GET /v1/review` | Reviewer only. Pending by default. Use `?status=approved` for approved files still within retention. Oldest first. |
| `GET /v1/review/{id}/content` | Reviewer only. Returns the private, unexpired pending or approved ZIP as an attachment. Verify its length and digest again before opening or exporting. |
| `POST /v1/review/{id}/decision` | Reviewer only. Send `sha256`, `action`, `reason`, `packId`, `version` and `author`. Approval uses `approve`, an empty reason and validated metadata. Rejection uses `reject` and one of `rights`, `metadata`, `content` or `other`. Omit all three metadata fields for unreadable archives. Identical retries are safe. A changed decision or ownership conflict returns HTTP 409. |

Both lists return `items` and `next`. Use `limit` from 1 to 50 (default 20) and pass the previous nonempty `next` unchanged as `cursor`. Items include `id`, `sha256`, `size`, `status` and Unix creation time `created`. Metadata fields `packId`, `author` and `version` are empty until recorded by the reviewer. Review lists include the internal `creator` ID. Creator receipts include `reason`. No user-supplied filename is used as a storage key.

## Quotas and retention

- Each account may reserve three tickets per rolling 24 hours and hold three open tickets. A failed or abandoned ticket still counts against the rolling limit. A duplicate ticket lookup does not consume another reservation. Global capacity is reserved atomically and released only after cleanup.
- [Cloudflare rate limits](https://developers.cloudflare.com/workers/runtime-apis/bindings/rate-limit/) apply per source IP at the edge. The template allows 120 requests per minute and ten sign-in starts per minute. These limits supplement transactional D1 quotas. HTTP 429 calls for backoff.
- Upload tickets last ten minutes. A claimed upload has a one-hour timeout. Creator lists show both stages as `uploading`. An invalid digest produces `failed`. An abandoned ticket or an unreviewed file past its deadline becomes `expired`.
- A `pending` archive remains reviewable for 30 days from upload. An `approved` archive remains privately exportable for seven days after the decision. A `rejected` archive becomes inaccessible immediately. Cleanup removes both kinds of decided archives after seven days.
- Each scheduled run reclaims up to 100 files. Successful removal starts a further 90-day receipt period. Audit events retain the submission, actor, timestamp, outcome and digest for 180 days. Permanent owner mappings survive file removal. Provider backups can have separate retention windows.
