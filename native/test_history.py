"""End-to-end history regression checks using disposable Codex and Claude homes only."""
import json
import os
import subprocess
import tempfile
from pathlib import Path
from uuid import UUID

APP = Path(__file__).resolve().parent / 'bin' / 'AIMonitor-win-x64.exe'


def write_log(path, records):
    path.parent.mkdir(exist_ok=True, parents=True)
    with path.open('w', encoding='utf-8', newline='\n') as stream:
        for row in records:
            stream.write(json.dumps(row, ensure_ascii=False) + '\n')


def codex(kind, **fields):
    return {'type': 'event_msg', 'payload': {'type': kind, **fields}}


def meta(session, **fields):
    return {'type': 'session_meta', 'timestamp': '2026-01-01T00:00:00Z',
            'payload': {'id': session, 'originator': 'Codex Desktop', **fields}}


def turn(key, end, amount, **fields):
    yield codex('task_started', turn_id=key, started_at=end - 1, **fields)
    yield codex('user_message', message='同名任務 exec_command_begin', turn_id=key)
    if amount is not None:
        yield {'type': 'token_usage_record',
               'payload': {'turn_id': key, 'turn_token_usage': {'total_tokens': amount}}}
    yield codex('task_complete', turn_id=key, completed_at=end)


def check_history(app=APP):
    with tempfile.TemporaryDirectory(prefix='aimonitor-history-') as tmp:
        root = Path(tmp)
        env = os.environ.copy()
        for name in ('USERPROFILE', 'HOME', 'LOCALAPPDATA', 'APPDATA', 'CODEX_HOME', 'CLAUDE_CONFIG_DIR'):
            env[name] = str(root / name)
            (root / name).mkdir()
        cx = root / 'CODEX_HOME' / 'sessions'
        cl = root / 'CLAUDE_CONFIG_DIR' / 'projects' / 'fixture'
        now = 1767225600
        write_log(cx / 'main.jsonl', [
            meta('main'), *turn('parent', now + 11, 25), *turn('gap', now + 21, None),
            *turn('partial', now + 31, None), *turn('later', now + 41, 5),
            codex('task_started', turn_id='cancelled'), codex('user_message', message='same'),
            codex('task_complete', turn_id='cancelled', status='cancelled', completed_at=now + 51)])
        for parent in ('parent', 'partial'):
            at = now + (10 if parent == 'parent' else 30)
            write_log(cx / f'helper-{parent}.jsonl', [
                meta('helper-' + parent, source={'subagent': {'thread_spawn': {}}}), meta('main'),
                *turn('sub-' + parent, at, 4, turn_attribution={'root_turn_id': parent})])
        write_log(cx / 'fork.jsonl', [
            meta('fork', forked_from_id='source'), meta('source'),
            *turn('copied', now - 700, 900), *turn('own', now + 61, 12)])

        session = str(UUID(int=1))

        def claude(kind, ident, parent=None, **message):
            return {'type': kind, 'uuid': ident, 'sessionId': session, 'parentUuid': parent,
                    'timestamp': '2026-01-01T00:00:05Z', 'message': message}

        prompt = claude('user', 'p', content='同名任務')
        answer = claude('assistant', 'a', 'p', id='msg', stop_reason='end_turn',
                        usage={'input_tokens': 8, 'cache_read_input_tokens': 3, 'output_tokens': 4})
        write_log(cl / f'{session}.jsonl', [prompt, answer, answer])
        helper = claude('assistant', 'child', 'a', id='extra', usage={'input_tokens': 6, 'output_tokens': 2})
        write_log(cl / session / 'subagents' / 'agent-test.jsonl', [answer, helper, helper])

        # A user message inside a tool loop steers the existing turn. Its
        # answer and both requests' costs must survive the full history scan.
        session = str(UUID(int=2))
        loop = [
            claude('user', 'original', content='Build'),
            claude('assistant', 'work', 'original', id='tool-msg', stop_reason='tool_use',
                   content=[{'type': 'tool_use', 'id': 'call', 'name': 'Read'}],
                   usage={'input_tokens': 10, 'output_tokens': 1}),
            claude('user', 'result', 'work', content=[{'type': 'tool_result', 'tool_use_id': 'call'}]),
            claude('user', 'guide', 'result', content='Also test'),
            claude('assistant', 'done', 'guide', id='final-msg', stop_reason='end_turn',
                   content='Built', usage={'input_tokens': 20, 'output_tokens': 1}),
        ]
        for i, record in enumerate(loop):
            record['timestamp'] = f'2026-01-01T00:00:{10+i:02}Z'
        write_log(cl / f'{session}.jsonl', loop)

        subprocess.run([app, '--scan-check'], cwd=root, env=env, timeout=45, check=True)
        results = (root / 'scan.txt').read_text().splitlines()
        expected = [{now + 11: 29, now + 21: -1, now + 31: 4, now + 41: 5, now + 61: 12},
                    {now + 5: 23, now + 14: 32}]
        for index, turns in enumerate(expected):
            actual = (root / f'scan{index}.txt').read_text().splitlines()
            want = sorted(f'{at} {amount}' for at, amount in turns.items())
            assert sorted(actual) == want, (index, actual, want)
            costs = [x for x in turns.values() if x >= 0]
            assert results[index] == f'{len(turns)} {len(costs)} {sum(costs)} 0', results
        print('Isolated history scan PASS')


if __name__ == '__main__':
    check_history()
