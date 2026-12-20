"""Packaged install and update demos. Only the official update requires GitHub."""
import ctypes as c
from ctypes import wintypes as w
import os
from pathlib import Path
import subprocess
import tempfile
import time

from test_gallery import app, check_demo_language, find, ui


def exercise_gallery(community):
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        env = os.environ.copy()
        for name in ('LOCALAPPDATA', 'APPDATA', 'USERPROFILE', 'CODEX_HOME', 'CLAUDE_CONFIG_DIR'):
            env[name] = str(root / name)
        start = subprocess.STARTUPINFO()
        start.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        start.wShowWindow = subprocess.SW_HIDE
        mode = '--demo-community' if community else '--demo-gallery-update'
        proc = subprocess.Popen([app, mode], cwd=root, env=env, startupinfo=start)
        center = lambda: find(proc.pid, 'AiNative.CompanionCenter')
        trial = lambda: find(proc.pid, 'AiNative.GalleryTrial')
        try:
            end = time.monotonic() + 20
            while not center():
                assert proc.poll() is None and time.monotonic() < end, 'No update demo window'
                time.sleep(.05)
            hwnd = center()
            check_demo_language(hwnd)
            rect = w.RECT()
            assert ui.GetClientRect(hwnd, c.byref(rect))
            scale = min(ui.GetDpiForWindow(hwnd) / 96, rect.right / 920, rect.bottom / 640)

            def click(x, y, delay=.3):
                assert proc.poll() is None and center() == hwnd
                point = (round(y) << 16) | round(x)
                assert ui.PostMessageW(hwnd, 0x201, 1, point)
                assert ui.PostMessageW(hwnd, 0x202, 0, point)
                time.sleep(delay)

            if community:
                # Switch to Claude and try its exclusive companion, Kinako.
                split = min(460, max(326, rect.right / scale * .355))
                click((split + 190) * scale, 165 * scale)
                click(rect.right / 2, rect.bottom - 70 * scale)
            # Begin with a real trial of the incoming version. Its appearance
            # also tells us both catalog and pack verification have finished.
            y = rect.bottom / 2 + 104.5 * scale
            left, right = rect.right * .492 + 85 * scale, rect.right * .81
            end = time.monotonic() + 100
            next_click = time.monotonic() + 2
            while not trial():
                assert time.monotonic() < end and proc.poll() is None, 'Preview did not start'
                if time.monotonic() >= next_click:
                    click(left, y)
                    next_click = time.monotonic() + 5
                time.sleep(.05)
            click(left, y)
            assert not trial(), 'Trial did not close'
            print('Incoming version desktop trial PASS', flush=True)
            # Replay the same-position double click that caused an unintended
            # no-backup update in v0.6.2. Preview must still be available.
            start_click = time.monotonic()
            click(right, y, .15)
            interval = round((time.monotonic() - start_click) * 1000)
            click(right, y)
            assert interval < ui.GetDoubleClickTime(), interval
            click(left, y)
            assert trial(), 'Repeat click left Explore or installed the pack'
            print(f"{mode}: Repeated click at {interval} ms cancels replacement or install PASS", flush=True)
            click(left, y)
            assert not trial()
            click(right, y)  # Review again
            click(left, y)   # Deliberately confirm at a different location
            end = time.monotonic() + 15
            while not trial():
                assert time.monotonic() < end, 'My packs did not open after confirmation'
                click(rect.right - 215 * scale, 181 * scale)
                time.sleep(.35)
            print(f'{mode}: Trial from My packs after confirmation PASS', flush=True)
        finally:
            hwnd = center()
            if hwnd:
                ui.PostMessageW(hwnd, 0x10, 0, 0)
            proc.wait(timeout=10)
        assert proc.returncode == 0 and not trial()
        assert not list(root.rglob('PackSettings*.json')) and not list(root.rglob('*.aimon-pet'))
        print(f'{mode}: No persistent installation PASS')


def test_packaged_update():
    exercise_gallery(False)


def test_packaged_community():
    exercise_gallery(True)


if __name__ == '__main__':
    test_packaged_community()
    test_packaged_update()
