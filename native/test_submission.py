"""Offline submission checks for the packaged Windows preview.

Run on a desktop without another demo open. Window messages target only
this child process. No pointer movement, global keystrokes or clipboard use.
"""
import ctypes as c
from ctypes import wintypes as w
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
from zipfile import ZipFile

from test_gallery import app, find, ui

ui.GetDlgItem.argtypes = [w.HWND, c.c_int]
ui.GetDlgItem.restype = w.HWND
ui.SendMessageTimeoutW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM,
                                   w.UINT, w.UINT, c.POINTER(c.c_size_t)]
ui.SendMessageTimeoutW.restype = w.LPARAM


def isolated_env(root):
    env = os.environ.copy()
    for name in ('LOCALAPPDATA', 'APPDATA', 'USERPROFILE', 'CODEX_HOME', 'CLAUDE_CONFIG_DIR'):
        env[name] = str(root / name)
    return env


def sample_submission(*, idle_fields=None, license_bytes=None):
    """Check a small independent ZIP fixture against the reviewer CLI."""
    png = (Path(__file__).resolve().parents[1] / "creator-kit/Starter/sprites/idle.png").read_bytes()

    def archive(entries):
        buf = BytesIO()
        with ZipFile(buf, "w") as z:
            for name, data in entries.items():
                z.writestr(name, data)
        return buf.getvalue()

    def encode(obj):
        return json.dumps(obj, sort_keys=True, ensure_ascii=False, separators=(",", ":")).encode()

    shared = dict(name="Sample", id="community.sample", author="測試作者", license="Example",
                  version="1.0.0", minAppVersion="0.7.0", description={"en": "Test", "zh-TW": "測試"})
    manifest = dict(shared, schemaVersion=1, role="codex",
                    actions={"idle": {"frames": [{"file": "sprites/idle.png"}]}})
    if idle_fields:
        manifest["actions"]["idle"].update(idle_fields)
    payload = {"manifest.json": encode(manifest), "sprites/idle.png": png}
    if license_bytes is not None:
        payload["LICENSE"] = license_bytes
    pack = archive(payload)
    listing = dict(shared, approved=False, builtin=False, official=False, featured=False,
                   providers=["codex"], actions=1, sounds=0, size=len(pack), file="sample.aimon-pet",
                   sha256=sha256(pack).hexdigest(), preview="community/sample/preview.png",
                   previewSha256=sha256(png).hexdigest(), release="community-sample-v1.0.0")
    pending = dict(schemaVersion=1, rightsConfirmed=True, listing=listing, status="pending")
    data = archive({"submission.json": encode(pending), "preview.png": png, "companion.aimon-pet": pack})
    return pending, data, pack, png


def test_valid_submission():
    pending, data, _, _ = sample_submission()
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        path = root / "待審檔.zip"
        path.write_bytes(data)
        run = subprocess.run([app, "--validate-submission", path], cwd=root, env=isolated_env(root),
                             capture_output=True, timeout=15)
        assert run.returncode == 0, (run.returncode, run.stdout)
        assert json.loads(run.stdout) == dict(valid=True, submission=pending, sha256=sha256(data).hexdigest())
        assert list(root.iterdir()) == [path] and path.read_bytes() == data
        print("Reviewer CLI verified a valid ZIP without changing the folder PASS", flush=True)


def test_invalid_submissions():
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        bad = root / 'invalid.zip'
        bad.write_bytes(b'not a submission')
        wrong = root / 'ordinary.zip'
        with ZipFile(wrong, 'w') as archive:
            archive.writestr('submission.json', '{}')
        large = root / 'oversize.zip'
        with large.open('wb') as out:
            out.truncate(40 * 1024 * 1024 + 1)
        for path in (bad, wrong, large):
            run = subprocess.run([app, '--validate-submission', path], cwd=root, env=isolated_env(root),
                                 capture_output=True, timeout=15)
            assert run.returncode == 1, (path.name, run.returncode, run.stderr)
            report = json.loads(run.stdout)
            assert report['valid'] is False, (path.name, report)
        assert not list(root.rglob('*.aimon-pet')) and not list(root.rglob('PackSettings*.json'))
        print('Rejected malformed, incomplete and oversized submission ZIPs PASS', flush=True)


def test_submission_privacy():
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        path = root / 'review.zip'
        for valid, options in [
            (True, dict(idle_fields=dict(blink=[4200, 2000, 120]), license_bytes="授權\n".encode("utf-8"))),
            (False, dict(idle_fields=dict(blink=[4200, 2000, 120, 'extra note']))),
            (False, dict(idle_fields=dict(displayName={'en': {'notes': 'extra note'}}))),
            (False, dict(license_bytes="Example".encode("utf-16"))),
            (False, dict(license_bytes=b'Example\0note')),
        ]:
            _, data, _, _ = sample_submission(**options)
            path.write_bytes(data)
            run = subprocess.run([app, '--validate-submission', path], cwd=root, env=isolated_env(root),
                                 capture_output=True, timeout=15)
            assert run.returncode == (0 if valid else 1), (options, run.returncode, run.stderr)
            assert json.loads(run.stdout)['valid'] is valid and b'extra note' not in run.stdout
            assert path.read_bytes() == data
        print('Public metadata and UTF-8 license validation match the native exporter PASS', flush=True)


def edit_message(control, message, buffer):
    # WM_GETTEXT and WM_SETTEXT are marshalled across the process boundary by User32.
    result = c.c_size_t()
    size = len(buffer) if message == 0x0D else 0
    if not ui.SendMessageTimeoutW(control, message, size, c.addressof(buffer), 2, 3000, c.byref(result)):
        raise c.WinError(c.get_last_error())
    return result.value


def test_packaged_submission():
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        start = subprocess.STARTUPINFO()
        start.dwFlags = subprocess.STARTF_USESHOWWINDOW
        start.wShowWindow = subprocess.SW_HIDE
        proc = subprocess.Popen([app, '--demo-submission'], cwd=root, env=isolated_env(root), startupinfo=start)

        def center():
            return find(proc.pid, 'AiNative.CompanionCenter')

        def wait_for(predicate, failure, timeout=10):
            end = time.monotonic() + timeout
            while time.monotonic() < end and proc.poll() is None:
                result = predicate()
                if result:
                    return result
                time.sleep(.04)
            raise AssertionError(f'{failure} (exit code: {proc.poll()})')

        try:
            hwnd = wait_for(center, 'Submission demo did not open', 20)

            def title():
                buf = c.create_unicode_buffer(256)
                ui.GetWindowTextW(hwnd, buf, len(buf))
                return buf.value

            def step(n):
                wait_for(lambda: title().endswith(f' · {n}/3'), f'Did not reach step {n}')

            step(1)
            rect = w.RECT()
            assert ui.GetClientRect(hwnd, c.byref(rect))
            scale = min(ui.GetDpiForWindow(hwnd) / 96, rect.right / 920, rect.bottom / 640)
            width, height = rect.right / scale, rect.bottom / scale

            def click(x, y):
                assert center() == hwnd
                point = (round(y * scale) << 16) | round(x * scale)
                assert ui.PostMessageW(hwnd, 0x201, 1, point)
                assert ui.PostMessageW(hwnd, 0x202, 0, point)
                time.sleep(.2)

            def editor():
                child = ui.GetDlgItem(hwnd, 750)
                return child if child and ui.IsWindowVisible(child) else None

            def field_text():
                child = editor()
                if not child:
                    return None
                buf = c.create_unicode_buffer(512)
                edit_message(child, 0x0D, buf)
                return buf.value

            def finish_edit():
                child = editor()
                assert child and ui.PostMessageW(child, 0x100, 0x1B, 0)  # Esc
                wait_for(lambda: not editor(), 'Editor did not close')

            author = 'Momo 測試作者'
            click(440, 218 + min(32, max(0, (height - 640) / 4)))
            child = wait_for(editor, 'Author editor did not open')
            name = c.create_unicode_buffer(64)
            assert ui.GetClassNameW(child, name, len(name)) and name.value.lower() == 'edit'
            assert edit_message(child, 0x0C, c.create_unicode_buffer(author))
            assert field_text() == author
            assert ui.PostMessageW(child, 0x100, 9, 0)  # Tab
            wait_for(lambda: field_text() not in (None, author), 'Tab did not switch fields')
            finish_edit()
            click(width - 140, height - 60)
            step(2)
            review_title = title()
            click(width - 125, 103)
            wait_for(lambda: title() != review_title and title().endswith(' · 2/3'), 'No public file inventory')
            assert ui.PostMessageW(hwnd, 0x100, 0x1B, 0)
            wait_for(lambda: title() == review_title, 'Esc did not return from the file list')
            print('Public file inventory and return to review PASS', flush=True)
            click(width - 140, height - 60)  # Disabled until the rights declaration is checked.
            assert title().endswith(' · 2/3') and not list(root.rglob('*.zip'))
            click(width * .40 + 20, height - 60)
            step(1)
            click(440, 218 + min(32, max(0, (height - 640) / 4)))
            wait_for(lambda: field_text() == author, 'Returning from review lost the edited author')
            finish_edit()
            print('Unicode editing, Tab, Esc, rights gate and review round trip PASS', flush=True)
            click(width - 140, height - 60)
            step(2)
            click(width - 240, height - 128)
            click(width - 140, height - 60)
            step(3)
            assert ui.PostMessageW(hwnd, 0x100, 0x1B, 0)
            wait_for(lambda: center() == hwnd and title() and not title().endswith('/3'),
                     'Esc did not return to the normal companion center')
        finally:
            hwnd = center()
            if hwnd:
                ui.PostMessageW(hwnd, 0x10, 0, 0)
            proc.wait(timeout=10)
        assert proc.returncode == 0
        for pattern in ('*.zip', '*.aimon-pet', 'PackSettings*.json', 'submission.json'):
            assert not list(root.rglob(pattern)), pattern
        print('Simulated submission completed without writing or installing a pack PASS')


if __name__ == '__main__':
    test_valid_submission()
    test_invalid_submissions()
    test_submission_privacy()
    test_packaged_submission()
