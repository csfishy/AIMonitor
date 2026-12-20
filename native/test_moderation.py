"""Offline review checks for the packaged preview. Run with other demos closed.

Only the spawned demo's Companion Center receives test window messages.
The real pointer, keyboard, clipboard and application directories are unused.
"""
import ctypes as c
from ctypes import wintypes as w
import json
from pathlib import Path
import subprocess
import tempfile
import time

from test_gallery import app, find, ui
from test_submission import isolated_env


def sandbox(root):
    env = isolated_env(root)
    scratch = root / 'scratch'
    scratch.mkdir()
    env['TMP'] = env['TEMP'] = str(scratch)
    return env


def test_invalid_revision():
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        env = sandbox(root)
        empty = root / 'empty'
        empty.mkdir()
        for rev in (root / 'missing', empty):
            result = subprocess.run([app, '--validate-revision', rev], cwd=root, env=env,
                                    capture_output=True, timeout=15)
            assert result.returncode == 1, (rev.name, result.returncode, result.stderr)
            assert json.loads(result.stdout)['valid'] is False, result.stdout
        assert not (root / 'missing').exists() and not list(empty.iterdir())
        print('Missing and incomplete revisions rejected without creating review data PASS', flush=True)


def test_private_history_reopen():
    from test_review_release import review_fixture
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        env = sandbox(root)
        desk = Path(env['LOCALAPPDATA']) / 'AiMonitorNative' / 'CommunityReview'
        review_fixture(desk / '.aimonitor-review')
        def snapshot():
            return {p: p.read_bytes() for p in desk.rglob('*') if p.is_file()}
        original = snapshot()
        start = subprocess.STARTUPINFO()
        start.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        start.wShowWindow = subprocess.SW_HIDE
        proc = subprocess.Popen([app, '--review-center'], cwd=root, env=env, startupinfo=start)
        try:
            end = time.monotonic() + 20
            while time.monotonic() < end and proc.poll() is None:
                hwnd = find(proc.pid, 'AiNative.CompanionCenter')
                if hwnd:
                    buf = c.create_unicode_buffer(160)
                    ui.GetWindowTextW(hwnd, buf, len(buf))
                    if buf.value.endswith(' · 0 / 0 / 2'):
                        break
                time.sleep(.04)
            else:
                raise AssertionError('Private decision history did not reopen')
        finally:
            hwnd = find(proc.pid, 'AiNative.CompanionCenter')
            if hwnd:
                ui.PostMessageW(hwnd, 0x10, 0, 0)
            proc.wait(timeout=10)
        assert proc.returncode == 0 and snapshot() == original
        print('Separate reviewer entry reopened two private decisions without changing files PASS')


def test_packaged_review():
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        env = sandbox(root)
        profile = Path(env['LOCALAPPDATA']) / 'AiMonitorNative'
        profile.mkdir(parents=True)
        marker = profile / 'panel-appearance.json'
        marker.write_bytes(b'{"Language":1}')
        start = subprocess.STARTUPINFO()
        start.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        start.wShowWindow = subprocess.SW_HIDE
        proc = subprocess.Popen([app, '--demo-review'], cwd=root, env=env, startupinfo=start)

        def center():
            return find(proc.pid, 'AiNative.CompanionCenter')

        def wait_for(predicate, message):
            end = time.monotonic() + 20
            while proc.poll() is None and time.monotonic() < end:
                result = predicate()
                if result:
                    return result
                time.sleep(.04)
            raise AssertionError(f'{message} (exit code {proc.poll()})')

        try:
            hwnd = wait_for(center, 'No review demo window')

            def title():
                buf = c.create_unicode_buffer(256)
                ui.GetWindowTextW(hwnd, buf, len(buf))
                return buf.value

            def counts(pending, listed, history):
                suffix = f' · {pending} / {listed} / {history}'
                wait_for(lambda: title().endswith(suffix), f'Expected {suffix}, saw {title()}')
                time.sleep(.15)  # Let the new set of controls finish painting.

            counts(2, 1, 1)
            rect = w.RECT()
            assert ui.GetClientRect(hwnd, c.byref(rect))
            scale = min(ui.GetDpiForWindow(hwnd) / 96, rect.right / 920, rect.bottom / 640)
            width, height = rect.right / scale, rect.bottom / scale

            def click(x, y, delay=.2):
                assert proc.poll() is None and center() == hwnd
                point = (round(y * scale) << 16) | round(x * scale)
                assert ui.PostMessageW(hwnd, 0x201, 1, point)
                assert ui.PostMessageW(hwnd, 0x202, 0, point)
                time.sleep(delay)

            left, right, bottom = width - 465, width - 176, height - 61
            inbox, listed = (315, 32), (440, 32)
            reason = width - 350, 280

            def attest():
                click(width - 250, height - 175)
                click(width - 250, height - 128)

            def inspect_silent_example():
                # Practice ZIP 2 has no sounds. Keep desktop automation silent.
                # ZIP 1's audio failure and completion paths are exercised in
                # --moderation-check with a simulated playback result.
                click(120, 240)
                click(width - 125, height - 268)
                for _ in range(3 + 8 * 2):  # Cover, 2 sheets and 8 two-frame actions.
                    click(right, bottom, .14)

            def repeated_click(x):
                started = time.monotonic()
                click(x, bottom, min(.14, ui.GetDoubleClickTime() / 3000))
                elapsed = round((time.monotonic() - started) * 1000)
                click(x, bottom)
                assert elapsed < ui.GetDoubleClickTime(), elapsed

            # Without both checks, even the normal approve + confirm sequence
            # must leave the catalog unchanged. Cancel any rejection prompt.
            click(right, bottom)
            click(left, bottom)
            click(left, bottom)
            counts(2, 1, 1)
            click(*inbox)
            attest()
            click(right, bottom)
            click(left, bottom)
            counts(2, 1, 1)
            click(left, bottom)  # Cancel the rejection opened by the preceding click.
            print('Uninspected media blocks approval PASS', flush=True)

            inspect_silent_example()
            attest()
            repeated_click(right)
            counts(2, 1, 1)
            print('Approval requires permission checks and a separate confirmation PASS', flush=True)

            click(*inbox)
            inspect_silent_example()
            attest()
            click(right, bottom)
            click(left, bottom)
            counts(1, 2, 2)
            print('Approval adds one listing and one review decision PASS', flush=True)

            click(*inbox)
            click(left, bottom)
            click(right, bottom)  # Confirmation is unavailable without a reason.
            counts(1, 2, 2)
            click(*reason)
            click(right, bottom)
            counts(0, 2, 3)
            print('Rejection needs a reason and keeps the catalog unchanged PASS', flush=True)

            click(*listed)
            click(right, bottom)
            click(*reason)
            click(left, bottom)
            counts(0, 1, 4)
            print('Withdrawal removes one listing and keeps the decision history PASS', flush=True)
        finally:
            window = center()
            if window:
                ui.PostMessageW(window, 0x10, 0, 0)
            proc.wait(timeout=10)
        assert proc.returncode == 0
        assert list(profile.iterdir()) == [marker] and marker.read_bytes() == b'{"Language":1}'
        for pattern in ('*.zip', '*.aimon-pet', 'PackSettings*.json', '.aimonitor-review',
                        'decision.json', 'catalog-v1.json', 'submission.json'):
            assert not list(root.rglob(pattern)), pattern
        print('Closing the demo leaves no private decisions or persistent installations PASS', flush=True)


if __name__ == '__main__':
    test_invalid_revision()
    test_private_history_reopen()
    test_packaged_review()
