"""Offline process-isolation check for the packaged review desk.

Run with all review and demo windows closed. Only child processes use the
temporary profile. No private decisions are made and no global input is used.
"""
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import subprocess
import tempfile
import time

from test_gallery import app, find, ui
from test_moderation import sandbox


ui.FindWindowW.argtypes = [w.LPCWSTR, w.LPCWSTR]
ui.FindWindowW.restype = w.HWND
hosts = {'--review-center': 'ReviewCenter', '--demo-review': 'ReviewPractice',
         '--demo-submission': 'Demo'}


def host_pid(mode):
    handle = ui.FindWindowW('AiNative.Host', hosts[mode])
    pid = w.DWORD()
    if handle:
        ui.GetWindowThreadProcessId(handle, c.byref(pid))
    return pid.value


def ready(process, mode):
    if process.poll() is not None or host_pid(mode) != process.pid:
        return False
    hwnd = find(process.pid, 'AiNative.CompanionCenter')
    caption = c.create_unicode_buffer(256)
    if not hwnd or not ui.GetWindowTextW(hwnd, caption, len(caption)):
        return False
    if mode == '--review-center':
        return caption.value == 'AI Monitor · Community review'
    if mode == '--demo-review':
        return caption.value.startswith(('AI Monitor · Review practice ·', 'AI Monitor · 審核演練 ·'))
    return caption.value.endswith(' · 1/3')


def check_order(order):
    if any(host_pid(mode) for mode in hosts):
        raise RuntimeError('Close existing demo and review windows before running this test.')
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        env = sandbox(root)
        profile = Path(env['LOCALAPPDATA']) / 'AiMonitorNative'
        profile.mkdir(parents=True)
        (profile / 'panel-appearance.json').write_bytes(b'{"Language":1}')
        start = subprocess.STARTUPINFO()
        start.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        start.wShowWindow = subprocess.SW_HIDE
        children = {}
        try:
            for mode in order:
                proc = subprocess.Popen([app, mode], cwd=root, env=env, startupinfo=start)
                children[mode] = proc
                deadline = time.monotonic() + 20
                while time.monotonic() < deadline and proc.poll() is None and not ready(proc, mode):
                    time.sleep(.04)
                assert ready(proc, mode), (mode, proc.poll())
            for mode in ('--review-center', '--demo-review'):
                # Relaunch must activate the matching process without spawning another desk.
                subprocess.run([app, mode], cwd=root, env=env, startupinfo=start, timeout=10, check=True)
                assert all(ready(p, m) for m, p in children.items()), mode
        finally:
            for proc in reversed(list(children.values())):
                if proc.poll() is None:
                    hwnd = find(proc.pid, 'AiNative.CompanionCenter')
                    if hwnd:
                        ui.PostMessageW(hwnd, 0x10, 0, 0)
                    proc.wait(timeout=12)
        assert all(p.returncode == 0 for p in children.values())
        assert not (profile / 'CommunityReview').exists()
        assert not list(root.rglob('.aimonitor-review'))
        print('Isolated windows and same-mode activation', *order, 'PASS', flush=True)


def test_review_modes():
    check_order(tuple(hosts))
    check_order(tuple(reversed(hosts)))


if __name__ == '__main__':
    test_review_modes()
