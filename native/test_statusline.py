"""Checks the status line script for Claude Code with invented sessions and a disposable folder."""
import json
import os
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

SOURCE = Path(__file__).resolve().parent / 'claude_statusline.hpp'
SOON, LATER, NEXT_WEEK = 1900003600, 1900021600, 1900600000


def session(number):
    return f'{number:08d}-0000-4000-8000-000000000000'


def details(number=1, api=0, five=None, week=None, five_reset=SOON, minutes=90, **extra):
    """What Claude Code passes to the script, for a session that started some minutes ago."""
    limits = {}
    if five is not None:
        limits['five_hour'] = {'used_percentage': five, 'resets_at': five_reset}
    if week is not None:
        limits['seven_day'] = {'used_percentage': week, 'resets_at': NEXT_WEEK}
    return {'session_id': session(number), 'cwd': 'C:\\Users\\許功蓋', 'cost': {'total_duration_ms': minutes * 60000, 'total_api_duration_ms': api},
            'context_window': {'used_percentage': 77}, **({'rate_limits': limits} if limits else {}), **extra}


def launchers():
    """Claude Code runs the command in Git Bash on Windows, or in PowerShell without it."""
    shell = shutil.which('powershell') or shutil.which('pwsh')
    assert shell, 'PowerShell is required'
    options = ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File']
    yield 'PowerShell', lambda script: [shell, *options, script]
    bash = Path(os.environ.get('ProgramFiles', '/')) / 'Git/bin/bash.exe'
    if bash.exists():
        yield 'Git Bash', lambda script: [bash, '-c', f'powershell {" ".join(options)} "{script.as_posix()}"']


class Script:
    def __init__(self, folder, launch):
        self.path = folder / 'claude-statusline.ps1'
        self.report = folder / 'claude-statusline.json'
        text = SOURCE.read_text(encoding='utf-8')
        self.path.write_text(text[text.index('R"ps(') + 5:text.index(')ps"')], encoding='ascii')
        self.command = launch(self.path)
        # A Linux PowerShell may lack the ICU library.
        self.env = {**os.environ, 'DOTNET_SYSTEM_GLOBALIZATION_INVARIANT': '1'}

    def start(self, data):
        process = subprocess.Popen(self.command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=self.env)
        process.stdin.write((data if isinstance(data, str) else json.dumps(data, ensure_ascii=False)).encode())
        process.stdin.close()
        return process

    def run(self, data):
        process = self.start(data)
        output, errors = process.stdout.read(), process.stderr.read()
        assert process.wait() == 0 and not errors, errors
        return output.decode().strip()

    def kept(self):
        report = json.loads(self.report.read_text())
        limits = report['rate_limits']
        return tuple(limits.get(name, {}).get('used_percentage') for name in ('five_hour', 'seven_day'))


def check_statusline(name, launch):
    with tempfile.TemporaryDirectory(prefix='aimonitor 額度 ') as folder:
        script = Script(Path(folder), launch)

        def step(name, data, output, kept):
            shown = script.run(data)
            assert (shown, script.kept()) == (output, kept), (name, shown, script.kept())

        assert script.run(details()) == '' and not script.report.exists(), 'Nothing is kept before the first limits'
        step('first reply', details(1, 4700, 10, 30), 'Left: 5h 90% | Week 70%', (10, 30))
        step('reply in another session', details(2, 9100, 60, 35), 'Left: 5h 40% | Week 65%', (60, 35))
        before = script.report.read_bytes()
        for case, data in {'mode change': details(1, 4700, 10, 30), 'new conversation': details(3, 0, 10, 30),
                           'ended window': details(1, 4700, None, 30)}.items():
            script.run(data)
            assert script.report.read_bytes() == before, case
        # The setting reaches sessions whose last reply is hours old.
        step('old reply of a session not seen before', details(4, 5200, 20, 31), 'Left: 5h 80% | Week 69%', (60, 35))
        step('old reply from an earlier window', details(5, 5300, 95, 34, SOON - 18000), 'Left: 5h 5% | Week 66%', (60, 35))
        step('next reply there', details(4, 5900, 62, 36), 'Left: 5h 38% | Week 64%', (62, 36))
        step('first reply of a new session', details(6, 1200, 63, 36), 'Left: 5h 37% | Week 64%', (63, 36))
        step('next window', details(7, 1300, 1, 36, LATER), 'Left: 5h 99% | Week 64%', (1, 36))
        # Reaching a limit fails the request, which adds no API time.
        step('limit reached', details(7, 1300, 100, 40, LATER), 'Left: 5h 0% | Week 60%', (100, 40))
        before = script.report.read_bytes()
        script.run(details(7, 1300, 100, 40, LATER))
        assert script.report.read_bytes() == before, 'A reached limit is reported once'
        step('larger plan', details(7, 2600, 20.25, 7, LATER), 'Left: 5h 79% | Week 93%', (20.25, 7))
        step('limit reached before that', details(4, 5900, 62, 100), 'Left: 5h 38% | Week 0%', (20.25, 7))
        # Another account or plan can report less. A session that started after the last report has no older reading.
        step('young session', details(10, 900, 3, 2, LATER, minutes=2), 'Left: 5h 97% | Week 98%', (20.25, 7))
        report = json.loads(script.report.read_text())
        report['at'] -= 600
        script.report.write_text(json.dumps(report, separators=(',', ':')))
        step('session started later', details(11, 900, 3, 2, LATER, minutes=2), 'Left: 5h 97% | Week 98%', (3, 2))
        title = '"session_id":"x" "five_hour":{"used_percentage":1,"resets_at":2} "total_api_duration_ms":5'
        step('misleading title', details(7, 2700, 21, 8, LATER, session_name=title), 'Left: 5h 79% | Week 92%', (21, 8))
        step('indented input', json.dumps(details(7, 2800, 99.6, 99.6, LATER), indent=2), 'Left: 5h 0% | Week 0%', (99.6, 99.6))
        step('same again', details(7, 2800, 99.6, 99.6, LATER), 'Left: 5h 0% | Week 0%', (99.6, 99.6))

        report = json.loads(script.report.read_text())
        assert time.time() - 60 < report['at'] <= time.time() + 1, report['at']
        report['replies'] = [f'{session(9)}:{number}' for number in range(200)]
        script.report.write_text(json.dumps(report, separators=(',', ':')))
        step('full list', details(8, 3000, 99.7, 99.7, LATER), 'Left: 5h 0% | Week 0%', (99.7, 99.7))
        replies = json.loads(script.report.read_text())['replies']
        assert (len(replies), replies[0], replies[-1]) == (200, f'{session(8)}:3000', f'{session(9)}:198'), 'The list stays short'
        for damaged in ('{"at":17', '', '{"at":17,"rate_limits":{},"replies":[4700,9100]}'):
            script.report.write_text(damaged)
            step(f'damaged file {damaged}', details(1, 5000, 23, 9), 'Left: 5h 77% | Week 91%', (23, 9))
        assert script.run('not json') == '' and script.kept() == (23, 9), 'Unusable input changes nothing'

        if os.name == 'nt':  # Other systems do not enforce the file lock.
            script.report.unlink()
            processes = [script.start(details(number, 1000 + number, 10 * number, 40 + number)) for number in range(1, 8)]
            assert [process.wait() for process in processes] == [0] * 7
            replies = json.loads(script.report.read_text())['replies']
            assert script.kept() == (70, 47) and len(replies) == 7, (script.kept(), replies)
        print(f'Status line script in {name} PASS')


if __name__ == '__main__':
    for launcher in launchers():
        check_statusline(*launcher)
