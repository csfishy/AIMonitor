"""Run against the Windows build on a desktop without a running demo."""
import subprocess
import tempfile
import time
from pathlib import Path

app = Path(__file__).resolve().parent / 'bin' / 'AIMonitor-win-x64.exe'

def check_startup(app):
    with tempfile.TemporaryDirectory() as folder:
        cwd = Path(folder)
        for arg in ['--help', '-h', '/?']:
            result = subprocess.run([app, arg], cwd=cwd, capture_output=True, timeout=5, check=True)
            for option in (b'--review-center', b'--demo-review', b'--moderation-check', b'--validate-revision', b'--validate-submission', b'--demo-submission', b'--submission-check', b'--pack', b'--creator', b'--demo-gallery', b'--demo-gallery-update', b'--demo-community', b'--community-check', b'--gallery-check'):
                assert option in result.stdout
        for args in [['--unsupported'], ['--restart'], ['--restart', '0'], ['--restart', '42abc'],
                     ['--help', 'extra'], ['--creator', 'extra'], ['--self-test', 'extra'],
                     ['--review-center','extra'], ['--demo-review','extra'], ['--moderation-check','extra'], ['--validate-revision'],
                     ['--submission-check', 'extra'], ['--demo-submission', 'extra'], ['--validate-submission'],
                     ['--community-check', 'extra'], ['--demo-community', 'extra'], ['--demo-gallery', 'extra'], ['--demo-gallery-update', 'extra'], ['--gallery-check', 'extra'], ['']]:
            result = subprocess.run([app, *args], cwd=cwd, capture_output=True, timeout=5)
            assert result.returncode == 2, (args, result.returncode)
        assert not list(cwd.iterdir())
        print('Help and invalid command checks PASS')
        with subprocess.Popen([app, '--smoke-test'], cwd=cwd) as first:
            for _ in range(100):
                if (cwd / 'smoke.log').exists() or first.poll() is not None:
                    break
                time.sleep(.05)
            assert first.poll() is None and (cwd / 'smoke.log').exists()
            second = subprocess.run([app, '--smoke-test'], cwd=cwd, timeout=6)
            assert second.returncode == 4 and first.poll() is None
            assert first.wait(timeout=60) == 0, (cwd / 'smoke.log').read_text()
            print('Duplicate blocked, original process completed PASS')
            for line in (cwd / 'smoke.log').read_text().splitlines():
                if any(tag in line for tag in ('mini', 'thread_spawn', 'Hover ', 'recall',
                                                'Late text', 'Visible prompt', 'Initial hover',
                                                'Rail glass menu', 'Card reader', 'Return spark', 'Completed pet', 'redirects flight',
                                                'double click', 'close gesture')):
                    print(line)

if __name__ == '__main__':
    check_startup(app)
