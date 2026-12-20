"""Opt-in desktop integration test. Needs Windows, GitHub and a minute of wall time.

Run after package-preview.ps1 -Gallery on a desktop with no demo already running.
Only targets the test process. No global pointer or keyboard input is generated.
"""
import ctypes as c
from ctypes import wintypes as w
import os
from pathlib import Path
import subprocess
import tempfile
import time

app = Path(__file__).resolve().parent / 'bin' / 'preview' / 'AIMonitor-win-x64.exe'
ui = c.WinDLL('user32', use_last_error=True)
ui.SetProcessDpiAwarenessContext(c.c_void_p(-4))
callback = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
ui.EnumWindows.argtypes = [callback, w.LPARAM]
ui.GetWindowThreadProcessId.argtypes = [w.HWND, c.POINTER(w.DWORD)]
ui.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
ui.IsWindowVisible.argtypes = [w.HWND]
ui.GetClientRect.argtypes = [w.HWND, c.POINTER(w.RECT)]
ui.GetDpiForWindow.argtypes = [w.HWND]
ui.GetWindowTextW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
ui.ShowWindow.argtypes = [w.HWND, c.c_int]
ui.IsIconic.argtypes = [w.HWND]
ui.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]


def find(pid, name):
    windows = []

    @callback
    def visit(hwnd, _):
        owner = w.DWORD()
        ui.GetWindowThreadProcessId(hwnd, c.byref(owner))
        if owner.value == pid:
            title = c.create_unicode_buffer(100)
            ui.GetClassNameW(hwnd, title, len(title))
            if title.value == name and ui.IsWindowVisible(hwnd):
                windows.append(hwnd)
        return True

    ui.EnumWindows(visit, 0)
    assert len(windows) <= 1, (name, windows)
    return windows[0] if windows else None


def check_demo_language(hwnd):
    title = c.create_unicode_buffer(128)
    assert ui.GetWindowTextW(hwnd, title, len(title))
    windows_lang = c.WinDLL("kernel32").GetUserDefaultUILanguage()
    expected = "精靈管理中心" if windows_lang in (0x404, 0xC04) else "Companion Center"
    assert title.value.endswith(expected), (title.value, expected)
    print(f"Gallery demo language follows Windows ({windows_lang:#06x}) PASS", flush=True)


def test_packaged_trial():
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        env = os.environ.copy()
        for name in ('LOCALAPPDATA', 'APPDATA', 'USERPROFILE', 'CODEX_HOME', 'CLAUDE_CONFIG_DIR'):
            env[name] = str(root / name)
        start = subprocess.STARTUPINFO()
        start.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        start.wShowWindow = subprocess.SW_HIDE
        proc = subprocess.Popen([app, '--demo-gallery'], env=env, cwd=root, startupinfo=start)
        center = lambda: find(proc.pid, 'AiNative.CompanionCenter')
        trial = lambda: find(proc.pid, 'AiNative.GalleryTrial')
        try:
            deadline = time.monotonic() + 20
            while not center():
                assert proc.poll() is None and time.monotonic() < deadline, 'No demo window'
                time.sleep(.05)
            hwnd = center()
            check_demo_language(hwnd)
            rect = w.RECT()
            assert ui.GetClientRect(hwnd, c.byref(rect))
            scale = min(ui.GetDpiForWindow(hwnd) / 96, rect.right / 920, rect.bottom / 640)
            x = round(rect.right * .492 + 85 * scale)
            y = round(rect.bottom / 2 + 104.5 * scale)
            # The button is disabled while fetching or validating the official pack.
            # Retry only while the catalog is loading, never on other windows.
            deadline = time.monotonic() + 100
            next_click = time.monotonic() + 2
            while not trial():
                assert proc.poll() is None and center() == hwnd and time.monotonic() < deadline, 'Trial did not start'
                if time.monotonic() >= next_click:
                    ui.PostMessageW(hwnd, 0x201, 1, (y << 16) | x)
                    ui.PostMessageW(hwnd, 0x202, 0, (y << 16) | x)
                    next_click = time.monotonic() + 5
                time.sleep(.03)
            t0 = time.monotonic()
            overlay = trial()
            print('Trial opened from Explore', flush=True)
            time.sleep(1)
            ui.ShowWindow(hwnd, 7)  # SW_SHOWMINNOACTIVE
            assert ui.IsIconic(hwnd)
            while trial():
                assert trial() in (overlay, None) and time.monotonic() - t0 < 65
                time.sleep(.08)
            elapsed = time.monotonic() - t0
            assert 59.4 < elapsed < 64 and ui.IsIconic(hwnd), elapsed
            print(f'Minimized countdown and automatic dismissal in {elapsed:.2f}s PASS', flush=True)
        finally:
            hwnd = center()
            if hwnd:
                ui.PostMessageW(hwnd, 0x10, 0, 0)
            proc.wait(timeout=10)
        assert proc.returncode == 0 and not trial()
        assert not list(root.rglob('PackSettings*.json')) and not list(root.rglob('*.aimon-pet'))
        print('Packaged demo exit without installation PASS')


if __name__ == '__main__':
    test_packaged_trial()
