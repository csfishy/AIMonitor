-- Private identity records. Never copy these tables into the public gallery.
CREATE TABLE IF NOT EXISTS auth_users (
    id TEXT PRIMARY KEY NOT NULL,
    provider TEXT NOT NULL CHECK (provider IN ('github','google')),
    subject TEXT NOT NULL,
    name TEXT NOT NULL,
    UNIQUE (provider, subject)
);

CREATE TABLE IF NOT EXISTS auth_pairs (
    id TEXT PRIMARY KEY NOT NULL,
    provider TEXT NOT NULL CHECK (provider IN ('github','google')),
    challenge TEXT NOT NULL,
    pair_hash TEXT,
    attempts INTEGER NOT NULL DEFAULT 0,
    phase TEXT NOT NULL CHECK (phase IN ('created','oauth','checking','confirm','approved','denied')),
    browser_hash TEXT UNIQUE,
    subject TEXT,
    name TEXT,
    expires INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS auth_pairs_expiry ON auth_pairs(expires);

CREATE TABLE IF NOT EXISTS auth_sessions (
    token_hash TEXT PRIMARY KEY NOT NULL,
    user_id TEXT NOT NULL REFERENCES auth_users(id) ON DELETE CASCADE,
    expires INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS auth_session_expiry ON auth_sessions(expires);
CREATE INDEX IF NOT EXISTS auth_session_user ON auth_sessions(user_id);
