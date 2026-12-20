-- D1. Never store a path, bearer token or executable content here.
CREATE TABLE IF NOT EXISTS submissions (
    id          TEXT PRIMARY KEY,
    creator     TEXT NOT NULL,
    sha256      TEXT NOT NULL,
    size        INTEGER NOT NULL CHECK (size BETWEEN 1 AND 36700160),
    created     INTEGER NOT NULL,
    status      TEXT NOT NULL CHECK (status IN
                 ('uploading','receiving','pending','failed','expired','approved','rejected')),
    due         INTEGER NOT NULL,
    removed     INTEGER,
    reviewer    TEXT,
    decision_at INTEGER,
    reason      TEXT NOT NULL DEFAULT '' CHECK(reason IN ('','rights','metadata','content','other')),
    feedback TEXT NOT NULL DEFAULT '' CHECK(length(feedback)<=300),
    pack_id     TEXT,
    version     TEXT,
    version_key TEXT,
    author      TEXT
);
CREATE INDEX IF NOT EXISTS sub_mine ON submissions(creator, created DESC, id DESC);
CREATE INDEX IF NOT EXISTS sub_queue ON submissions(status, created, id);
CREATE INDEX IF NOT EXISTS sub_cleanup ON submissions(due) WHERE removed IS NULL;
CREATE INDEX IF NOT EXISTS sub_digest ON submissions(creator, sha256);
CREATE UNIQUE INDEX IF NOT EXISTS sub_edition ON submissions(pack_id, version) WHERE status='approved';
CREATE UNIQUE INDEX IF NOT EXISTS sub_open ON submissions(creator, sha256)
    WHERE status IN ('uploading','receiving','pending','approved');

-- Reservations count against capacity until the corresponding R2 object is
-- confirmed deleted. Admission is one conditional INSERT, not a read-then-write.
CREATE TABLE IF NOT EXISTS submission_capacity (
    singleton INTEGER PRIMARY KEY CHECK(singleton=1),
    bytes     INTEGER NOT NULL CHECK(bytes>=0),
    objects   INTEGER NOT NULL CHECK(objects>=0)
);
INSERT OR IGNORE INTO submission_capacity VALUES (1,0,0);

CREATE TABLE IF NOT EXISTS submission_owners (
    pack_id     TEXT PRIMARY KEY,
    creator     TEXT,  -- NULL reserves a pre-cloud ID until its creator is verified.
    author      TEXT NOT NULL,
    version     TEXT NOT NULL,
    version_key TEXT NOT NULL
);
-- Additive migration. Existing approvals have no proof and require a fresh review.
CREATE TABLE IF NOT EXISTS publications (
    submission TEXT PRIMARY KEY REFERENCES submissions(id) ON DELETE CASCADE,
    actor TEXT NOT NULL, digest TEXT NOT NULL CHECK(length(digest)=64),
    rules INTEGER NOT NULL, changed INTEGER NOT NULL,
    phase TEXT NOT NULL DEFAULT 'ready' CHECK(phase IN ('ready','publishing','published','withdrawing','withdrawn','superseded')),
    base TEXT NOT NULL DEFAULT '', last_catalog INTEGER NOT NULL DEFAULT 0
);
CREATE TRIGGER IF NOT EXISTS replace_publication AFTER UPDATE OF phase ON publications
WHEN NEW.phase='published' AND OLD.phase<>'published'
BEGIN
    UPDATE publications SET phase='superseded',changed=NEW.changed
    WHERE submission<>NEW.submission AND phase IN ('published','ready','publishing','withdrawing')
      AND submission IN (SELECT s.id FROM submissions s JOIN submissions newer ON s.pack_id=newer.pack_id
        WHERE newer.id=NEW.submission AND s.version_key<newer.version_key);
END;

CREATE TABLE IF NOT EXISTS submission_events (
    sequence   INTEGER PRIMARY KEY,
    submission TEXT NOT NULL,
    actor      TEXT NOT NULL,
    at         INTEGER NOT NULL,
    outcome    TEXT NOT NULL,
    sha256     TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS events_at ON submission_events(at);

CREATE TRIGGER IF NOT EXISTS publication_transition AFTER UPDATE OF phase ON publications
WHEN OLD.phase<>NEW.phase
BEGIN
    INSERT INTO submission_events(submission,actor,at,outcome,sha256)
    VALUES(NEW.submission,NEW.actor,NEW.changed,NEW.phase,NEW.digest);
END;

-- Optional bounded private preview. The parent row controls every read.
-- A 1 MiB part is below D1's 2 MB row limit even in base64 representation.
CREATE TABLE IF NOT EXISTS submission_parts (
    submission TEXT NOT NULL REFERENCES submissions(id) ON DELETE CASCADE,
    part       INTEGER NOT NULL CHECK(part BETWEEN 0 AND 34),
    payload    TEXT NOT NULL CHECK(length(payload) BETWEEN 1 AND 1398104),
    PRIMARY KEY(submission,part)
) WITHOUT ROWID;

CREATE TRIGGER IF NOT EXISTS reserve_capacity AFTER INSERT ON submissions
BEGIN
    UPDATE submission_capacity SET bytes=bytes+NEW.size, objects=objects+1 WHERE singleton=1;
    INSERT INTO submission_events(submission,actor,at,outcome,sha256)
    VALUES(NEW.id,NEW.creator,NEW.created,NEW.status,NEW.sha256);
END;

CREATE TRIGGER IF NOT EXISTS free_capacity AFTER UPDATE OF removed ON submissions
WHEN OLD.removed IS NULL AND NEW.removed IS NOT NULL
BEGIN
    UPDATE submission_capacity SET bytes=bytes-OLD.size, objects=objects-1 WHERE singleton=1;
END;

-- Both the claim and the audit record belong to the decision's transaction.
-- Never replace creator or display credit when advancing a version.
CREATE TRIGGER IF NOT EXISTS claim_edition AFTER UPDATE OF status ON submissions
WHEN OLD.status='pending' AND NEW.status='approved'
BEGIN
    INSERT INTO submission_owners(pack_id,creator,author,version,version_key)
    VALUES(NEW.pack_id,NEW.creator,NEW.author,NEW.version,NEW.version_key)
    ON CONFLICT(pack_id) DO UPDATE SET version=excluded.version,version_key=excluded.version_key;
END;

CREATE TRIGGER IF NOT EXISTS submission_transition AFTER UPDATE OF status ON submissions
WHEN OLD.status<>NEW.status
BEGIN
    INSERT INTO submission_events(submission,actor,at,outcome,sha256)
    VALUES(NEW.id,COALESCE(NEW.reviewer,NEW.creator),COALESCE(NEW.decision_at,unixepoch()),NEW.status,NEW.sha256);
END;
