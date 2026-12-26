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

        def timed(records, second):
            for i, record in enumerate(records):
                record['timestamp'] = f'2026-01-01T00:00:{second + i:02}Z'
            return records

        # Case B: one message logged as two end_turn lines (empty thinking
        # block, then the public text). Usage counts once per message.
        session = str(UUID(int=3))
        usage_b = {'input_tokens': 67000, 'output_tokens': 113}
        write_log(cl / f'{session}.jsonl', timed([
            claude('user', 'uB', content='Case B'),
            claude('assistant', 'b1', 'uB', id='msgB', stop_reason='end_turn',
                   content=[{'type': 'thinking', 'thinking': ''}], usage=usage_b),
            claude('assistant', 'b2', 'b1', id='msgB', stop_reason='end_turn',
                   content=[{'type': 'text', 'text': 'FINAL-B'}], usage=usage_b),
        ], 20))

        # Case A: a background agent reports back through a meta notification;
        # the reply after it belongs to the same turn.
        session = str(UUID(int=4))
        agent = 'abc123def456'
        write_log(cl / f'{session}.jsonl', timed([
            claude('user', 'uA', content='Case A'),
            claude('assistant', 'a1', 'uA', id='msg1', stop_reason='tool_use',
                   content=[{'type': 'text', 'text': 'PROGRESS'},
                            {'type': 'tool_use', 'id': 'call-agent', 'name': 'Agent'}],
                   usage={'input_tokens': 67000, 'output_tokens': 214}),
            {**claude('user', 'r1', 'a1', content=[{'type': 'tool_result', 'tool_use_id': 'call-agent'}]),
             'toolUseResult': {'isAsync': True, 'status': 'async_launched', 'agentId': agent}},
            claude('assistant', 'a2', 'r1', id='msg2', stop_reason='end_turn',
                   content=[{'type': 'text', 'text': 'WAITING'}],
                   usage={'input_tokens': 66000, 'output_tokens': 792}),
            {**claude('user', 'n1', 'a2', content=f'<task-notification><task-id>{agent}</task-id>'
                                                  '<status>completed</status></task-notification>'),
             'isMeta': True},
            claude('assistant', 'a3', 'n1', id='msg3', stop_reason='end_turn',
                   content=[{'type': 'thinking', 'thinking': ''}],
                   usage={'input_tokens': 68000, 'output_tokens': 12}),
            claude('assistant', 'a4', 'a3', id='msg3', stop_reason='end_turn',
                   content=[{'type': 'text', 'text': 'FINAL-A'}],
                   usage={'input_tokens': 68000, 'output_tokens': 12}),
        ], 30))
        child = claude('assistant', 'c1', None, id='child-msg', stop_reason='tool_use',
                       content=[{'type': 'tool_use', 'id': 'hand', 'name': 'SubagentHandback',
                                 'input': {'result': 'CHILD'}}],
                       usage={'input_tokens': 45000, 'output_tokens': 452})
        child['isSidechain'] = True
        child['agentId'] = agent
        write_log(cl / session / 'subagents' / f'agent-{agent}.jsonl', timed([child], 33))

        # Case C: a workflow keeps its helpers one folder deeper. Another turn
        # runs in the meantime, so only the run ID links them to their own.
        session = str(UUID(int=5))
        run = 'wf_0123abcd-e45'
        write_log(cl / f'{session}.jsonl', timed([
            claude('user', 'uC', content='Case C'),
            claude('assistant', 'w1', 'uC', id='msgC1', stop_reason='tool_use',
                   content=[{'type': 'tool_use', 'id': 'call-flow', 'name': 'Workflow'}],
                   usage={'input_tokens': 100, 'output_tokens': 10}),
            {**claude('user', 'w2', 'w1', content=[{'type': 'tool_result', 'tool_use_id': 'call-flow'}]),
             'toolUseResult': {'status': 'async_launched', 'taskType': 'local_workflow',
                               'taskId': 'w349n2ada', 'runId': run}},
            claude('assistant', 'w3', 'w2', id='msgC2', stop_reason='end_turn', content='Running',
                   usage={'input_tokens': 100, 'output_tokens': 20}),
            claude('user', 'uC2', 'w3', content='Meanwhile'),
            claude('assistant', 'w4', 'uC2', id='msgC3', stop_reason='end_turn', content='Sure',
                   usage={'input_tokens': 200, 'output_tokens': 1}),
        ], 40))
        helper = {**claude('assistant', 'f1', id='flow-msg', stop_reason='end_turn',
                           usage={'input_tokens': 1000, 'output_tokens': 7}),
                  'isSidechain': True, 'agentId': 'a5b6c7d8e9f0'}
        folder = cl / session / 'subagents' / 'workflows' / run
        write_log(folder / 'agent-a5b6c7d8e9f0.jsonl', timed([helper], 44))
        write_log(folder / 'journal.jsonl', [{'type': 'result', 'agentId': 'a5b6c7d8e9f0'}])

        # Case D: a branch repeats the earlier records under a new session ID.
        # The shared turn is listed and charged once.
        session = str(UUID(int=6))
        shared = timed([
            claude('user', 'uD', content='Case D'),
            claude('assistant', 'd1', 'uD', id='msgD', stop_reason='end_turn', content='First',
                   usage={'input_tokens': 300, 'output_tokens': 3}),
        ], 50)
        write_log(cl / f'{session}.jsonl', shared)
        source, session = session, str(UUID(int=7))
        copies = [{**row, 'sessionId': session, 'forkedFrom': {'sessionId': source, 'messageUuid': row['uuid']}}
                  for row in shared]
        write_log(cl / f'{session}.jsonl', [*copies, *timed([
            claude('user', 'uD2', 'd1', content='On the branch'),
            claude('assistant', 'd2', 'uD2', id='msgD2', stop_reason='end_turn', content='Second',
                   usage={'input_tokens': 400, 'output_tokens': 4}),
        ], 52)])

        subprocess.run([app, '--scan-check'], cwd=root, env=env, timeout=45, check=True)
        results = (root / 'scan.txt').read_text().splitlines()
        expected = [{now + 11: 29, now + 21: -1, now + 31: 4, now + 41: 5, now + 61: 12},
                    {now + 5: 23, now + 14: 32, now + 22: 67113, now + 36: 247470,
                     now + 43: 1237, now + 45: 201, now + 51: 303, now + 53: 404}]
        for index, turns in enumerate(expected):
            actual = (root / f'scan{index}.txt').read_text().splitlines()
            want = sorted(f'{at} {amount}' for at, amount in turns.items())
            assert sorted(actual) == want, (index, actual, want)
            costs = [x for x in turns.values() if x >= 0]
            assert results[index] == f'{len(turns)} {len(costs)} {sum(costs)} 0', results
        print('Isolated history scan PASS')


if __name__ == '__main__':
    check_history()
