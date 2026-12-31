"""Exercise bin/checkpins.exe against disposable Codex sidebar databases."""
import json
import os
import sqlite3
import subprocess
import tempfile
from contextlib import closing
from pathlib import Path
from uuid import UUID

PROBE = Path(__file__).resolve().parent / 'bin' / 'checkpins.exe'
KEY = 'sidebar-startup-thread-ids-v1'
OWNER = 'electron-owner-atoms:' + 'a' * 64


def check_sidebar(probe=PROBE):
    with tempfile.TemporaryDirectory(prefix='aimonitor-sidebar-') as tmp:
        root = Path(tmp)
        env = os.environ.copy()
        for name in ('USERPROFILE', 'HOME', 'LOCALAPPDATA', 'APPDATA', 'CODEX_HOME', 'CLAUDE_CONFIG_DIR'):
            env[name] = str(root)

        settings = root / '.codex-global-state.sqlite'
        threads = root / 'state_5.sqlite'
        a, b, c, missing, archived = (str(UUID(int=n)) for n in range(10, 15))
        with closing(sqlite3.connect(settings, isolation_level=None)) as g, \
                closing(sqlite3.connect(threads, isolation_level=None)) as db:
            g.execute('CREATE TABLE settings(scope TEXT, key TEXT, value TEXT, PRIMARY KEY(scope,key))')
            db.execute('CREATE TABLE threads(id TEXT PRIMARY KEY, name TEXT, archived INTEGER)')
            db.executemany('INSERT INTO threads VALUES(?,?,?)', [
                (a, 'Same title', 0), (b, 'Same title', 0), (c, None, 0), (archived, 'Archived', 1)])

            def pin(ids):
                g.execute('INSERT OR REPLACE INTO settings VALUES(?,?,?)', (OWNER, KEY, json.dumps(ids)))

            def expect(label, ids=None, pending=0):
                before = settings.read_bytes(), threads.read_bytes()
                output = subprocess.run([probe, root], cwd=root, env=env, capture_output=True,
                                        timeout=10, check=True).stdout
                got = json.loads(output)
                assert got['valid'] is (ids is not None), (label, got)
                if ids is not None:
                    assert (got['ids'], got['pending']) == (ids, pending), (label, got)
                assert before == (settings.read_bytes(), threads.read_bytes()), label
                print(label, 'PASS')

            pin([a])
            expect('Initial pin', [a])
            pin([a, missing, b, archived])
            expect('Add after a missing row, skip archived', [a, b], 1)
            pin([b, missing, c, a])
            expect('Move pins around missing row', [b, c, a], 1)
            pin([c, missing, a])
            expect('Unpin while another row is missing', [c, a], 1)
            db.execute('INSERT INTO threads VALUES(?,?,?)', (missing, 'Recovered', 0))
            expect('Metadata arrives without a new pin event', [c, missing, a])
            db.execute('DELETE FROM threads WHERE id=?', (missing,))
            pin([a.upper(), a, missing, missing, b])
            expect('Deduplicate resolved and missing IDs', [a, b], 1)
            pin([missing, str(UUID(int=15))])
            expect('All rows missing', [], 2)
            pin([missing, archived])
            expect('Unresolved list differs from empty', [], 1)
            pin([archived])
            expect('Only archived', [])
            pin([])
            expect('Explicit empty list', [])
            pin([a, b, c, missing, archived, a, a, b, b, c])
            expect('Ten slots', [a, b, c], 1)
            pin([a] * 11)
            expect('Reject oversized list')
            pin([a, 'bad-id', b])
            expect('Reject malformed identifier')
            pin([a, None])
            expect('Reject non-string identifier')
            g.execute('UPDATE settings SET value=?', ('[',))
            expect('Reject damaged JSON')
            pin([a, missing])
            g.execute('INSERT INTO settings VALUES(?,?,?)', ('electron-owner-atoms:' + 'b' * 64,
                                                           KEY, json.dumps([b])))
            expect('Reject ambiguous account')
            g.execute('DELETE FROM settings WHERE scope<>?', (OWNER,))
            expect('Recover after ambiguity', [a], 1)
            db.execute('ALTER TABLE threads RENAME TO unavailable')
            expect('SQL failure is not a missing thread')
            db.execute('ALTER TABLE unavailable RENAME TO threads')
            expect('Recover after SQL failure', [a], 1)
            g.execute('DROP TABLE settings')
            expect('Reject unavailable sidebar schema')


if __name__ == '__main__':
    check_sidebar()
