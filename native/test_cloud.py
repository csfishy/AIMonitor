"""Isolated desktop test for the packaged --demo-cloud entry point."""
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import subprocess
import tempfile
import time
from zipfile import ZipFile

from test_gallery import app, find, ui
from test_moderation import sandbox


def test_practice():
    with ZipFile(app.with_suffix('.zip')) as archive:
        assert b'--demo-cloud' in archive.read('Try-Cloud.cmd')
        assert archive.read(app.name) == app.read_bytes()
        assert 'CLOUD.zh-TW.md' in archive.namelist()
        assert not any(n.endswith(('.sql', '.mjs', '.log', '.jsonc', '.env')) for n in archive.namelist())
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        env = sandbox(root)
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = subprocess.SW_HIDE
        process = subprocess.Popen([app, '--demo-cloud'], cwd=root, env=env, startupinfo=startup)
        def wait_for(fn):
            end = time.monotonic() + 10
            while process.poll() is None and time.monotonic() < end:
                result = fn()
                if result:
                    time.sleep(.15)
                    return result
                time.sleep(.05)
            raise AssertionError(f'UI timeout or exit {process.poll()}')
        hwnd = None
        try:
            hwnd = wait_for(lambda: find(process.pid, 'AiNative.CompanionCenter'))
            def title():
                buf = c.create_unicode_buffer(256)
                ui.GetWindowTextW(hwnd, buf, len(buf))
                return buf.value
            wait_for(lambda: 'Offline practice' in title() or '離線演練' in title())
            home = title()
            rect = w.RECT()
            assert ui.GetClientRect(hwnd, c.byref(rect))
            scale = min(ui.GetDpiForWindow(hwnd) / 96, rect.right / 920, rect.bottom / 640)
            width, height = rect.right / scale, rect.bottom / scale
            def click(x, y):
                assert process.poll() is None and find(process.pid, 'AiNative.CompanionCenter') == hwnd
                point = (round(y * scale) << 16) | round(x * scale)
                assert ui.PostMessageW(hwnd, 0x201, 1, point)
                assert ui.PostMessageW(hwnd, 0x202, 0, point)
                time.sleep(.23)
            click(width/2, height*.43+98)
            wait_for(lambda: title().endswith('1/3'))
            click(width-140, height-58)
            wait_for(lambda: title().endswith('2/3'))
            click(width-144, height-58)
            assert title().endswith('2/3')
            click(width-191, height-133)
            click(width-144, height-58)
            click(width/2, height*.35+186)
            wait_for(lambda: title() == home)
            click(278,109)
            click(width-139,220)
            click(width-145,32)
            click(121,109)
            assert process.poll() is None
            assert not list(root.rglob('*.zip')) and not list(root.rglob('*.aimon-pet'))
            print('Cloud practice opened, validated, submitted and returned without creating private ZIP files')
        finally:
            if hwnd:
                ui.PostMessageW(hwnd, 0x10, 0, 0)
            try:
                process.wait(timeout=6)
            except subprocess.TimeoutExpired:
                process.terminate()
                process.wait(timeout=4)
                raise
            assert process.returncode == 0


if __name__ == '__main__':
    test_practice()
