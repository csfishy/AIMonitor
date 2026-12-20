# Desktop sign-in

AI Monitor pairs a Windows session with a GitHub or Google account in the system browser. The browser asks for the six digits on your own desktop, then shows the account and asks for confirmation. Never use a code from someone else. Cancel if you did not start the request or the name looks wrong. A reviewer sees a separate access notice.

## Configure a private Worker

1. Bind `DB` to the private D1 database and apply `auth.sql` before `schema.sql`. Keep production and local test data separate. Retain the Worker request and sign-in rate limits.
2. Set `PUBLIC_ORIGIN` to the exact HTTPS origin used by the desktop, for example `https://upload.example.com`. Omit the trailing slash. Keep the browser and API on this origin. For isolated local tests only, the exact origin `http://127.0.0.1:8787` is also accepted. This does not grant any identity or role.
3. Register each provider below. Set the client IDs and secrets using Worker secret bindings. Do not put credentials in the desktop build, public gallery, Wrangler config or source control. A provider missing either binding returns HTTP 503.
4. Set `ADMIN_GITHUB_ID` to a string containing the designated reviewer's numeric GitHub user ID. The owner can check it from their own authenticated GitHub CLI with `gh api user --jq '.id'`. An empty value disables reviewer access. Every protected request checks the current binding. A username change cannot transfer the role. Google accounts always have creator access only.
5. Keep request URLs, query strings, bodies, cookies, authorization headers and provider responses out of access logs, tracing and analytics. In particular, authorization codes arrive in callback query strings. Review any proxy logging before production use.

| Provider | Registration | Exact callback relative to `PUBLIC_ORIGIN` | Worker secrets |
| --- | --- | --- | --- |
| GitHub | Dedicated OAuth App | `/oauth/github/callback` | `GITHUB_CLIENT_ID`, `GITHUB_CLIENT_SECRET` |
| Google | OAuth client of type Web application | `/oauth/google/callback` | `GOOGLE_CLIENT_ID`, `GOOGLE_CLIENT_SECRET` |

GitHub uses the [authorization code flow with PKCE](https://docs.github.com/en/apps/oauth-apps/building-oauth-apps/authorizing-oauth-apps) and reads the authenticated user ID and login. The application requests [public identity access without scopes](https://docs.github.com/en/apps/oauth-apps/building-oauth-apps/scopes-for-oauth-apps) and rejects additional grants. Use a separate OAuth App from any repository automation.

Google uses [OpenID Connect](https://developers.google.com/identity/openid-connect/openid-connect) with `openid profile`. Configure the consent screen and add the intended testers while the application is in testing. The Worker [verifies the ID token](https://developers.google.com/identity/gsi/web/guides/verify-google-id-token) against Google's signing keys and checks issuer, audience, authorized party when present, timestamps, nonce and subject.

The Worker assigns an internal random UUID to each provider and stable subject pair. GitHub uses its numeric user ID. Google uses `sub`. Names can change. Even matching names and email addresses across providers cannot merge accounts. No provider access token, refresh token or ID token is persisted or returned to the desktop.

## Desktop protocol

Desktop calls use JSON and omit the browser `Origin` header. The system browser alone handles the OAuth pages. Native clients must verify the configured HTTPS origin and exact pairing path before opening a returned URL.

1. Generate 32 random bytes and encode them as 64 lowercase hexadecimal characters. Keep that string as `secret`. SHA-256 hash its ASCII characters and encode the digest in lowercase hex as `challenge`.
2. Send `POST /v1/auth/start` with `provider` set to `github` or `google` and the `challenge`. The response contains a 64-character lowercase hex `id`, a six-digit `pairCode` string, `url`, `expiresIn` of 600 seconds and `interval` of 5 seconds. Keep leading zeros in the code. Open `/oauth/pair?id=<id>` in the system browser. Keep the pairing code and secret out of URLs.
3. Enter the code from AI Monitor. Five incorrect six-digit attempts end the request. The browser flow binds single-use state and an S256 PKCE verifier to a short-lived HttpOnly cookie. A successful provider callback still requires explicit approval in that browser.
4. Send `POST /v1/auth/poll` with `id` and `secret` every five seconds. HTTP 202 means pending. Stop on 403 for denial or 410 for an invalid, expired or already claimed request. On HTTP 200 consume `token`, `name`, `admin` and `expiresIn` once. Restart pairing if that response is lost.
5. Use `Authorization: Bearer <token>` for `GET /v1/auth/me` and protected submission calls. The opaque session expires after four hours by default. Sending the optional boolean `remember: true` when polling requests a fixed 30-day session. The desktop encrypts this app session with per-user Windows DPAPI and refreshes privileges from the service on restart. No provider credentials are stored. Clear it on HTTP 401. Use `POST /v1/auth/logout` with the same header to revoke it immediately.

[D1 batches](https://developers.cloudflare.com/d1/worker-api/d1-database/) atomically create a session and consume the approved pair. Only the SHA-256 hash of the session token is stored. Expired rows are rejected on access. The scheduled handler calls `cleanupAuth(env)` to remove up to 2,000 expired pairs and 2,000 expired sessions per run. Account records remain available for ownership checks.

## Verify before enabling production

Run `node --test cloud/auth.test.mjs` from the repository root with Node.js supporting `node:sqlite`. Tests use in-memory SQLite, locally signed test ID tokens and mocked provider responses. No live credentials are needed.

For staging, use separate provider registrations and an isolated database. Check each provider in a real system browser, including cancellation after account selection and successful return to the desktop. Test an ordinary creator and the designated GitHub reviewer, revoke reviewer access and confirm the current session loses its privileges. Sign out and confirm the previous bearer is rejected. Keep the local test server and its fixtures out of the Worker bundle.
