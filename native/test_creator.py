"""Offline creator regression checks for the Windows executable."""
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile

root = Path(__file__).resolve().parent
app = root / 'bin/AIMonitor-win-x64.exe'
kit = root.parent / 'creator-kit'
with tempfile.TemporaryDirectory(dir=root/'bin') as d:
    cwd = Path(d)

    def call(*args, expected=0):
        proc = subprocess.run([app, *args], cwd=cwd, timeout=30, capture_output=True)
        assert proc.returncode == expected, (args, proc.returncode, proc.stdout[:400])
        return json.loads(proc.stdout) if proc.stdout else {}

    assert call('--list-actions') == json.loads((kit/'actions.json').read_bytes())
    source = cwd/'測試 精靈'
    archive = cwd/'測試 精靈.aimon-pet'
    call('--init-pack', kit/'Starter/sprites/idle.png', '--output', source)
    call('--init-pack', kit/'Starter/sprites/idle.png', '--output', source, expected=1)
    report = call('--missing-actions', source)
    assert report['fallback']['work.desktop'] == 'idle' and len(report['missing']) == 36
    call('--pack', source, '--output', source/'inside.aimon-pet', expected=1)
    assert not (source/'inside.aimon-pet').exists()
    call('--pack', source/'manifest.json', '--output', archive)
    original = archive.read_bytes()
    call('--pack', source, '--output', archive, expected=1)
    assert archive.read_bytes() == original
    with zipfile.ZipFile(archive) as z:
        assert sorted(z.namelist()) == ['manifest.json', 'sprites/idle.png']
    assert call('--validate-pack', archive)['fallback'] == report['fallback']
    for name in ('Starter', 'Luma'):
        folder = call('--contact-sheet', kit/name)
        sheet = cwd/'contact-sheet.png'
        png = sheet.read_bytes()
        assert png.startswith(b'\x89PNG') and len(png) > 10000
        assert folder == call('--contact-sheet', kit/(name+'.aimon-pet'))
        assert sheet.read_bytes() == png
    manifest = source/'manifest.json'
    bad = json.loads(manifest.read_bytes())
    bad['actions']['idle']['frames'][0]['durationMs'] = -1
    manifest.write_text(json.dumps(bad), encoding='utf8')
    failure = call('--pack', source, '--output', cwd/'bad.aimon-pet', expected=1)
    assert not failure['valid'] and not (cwd/'bad.aimon-pet').exists()
    assert failure['errors'][0]['field'] == 'actions.idle.frames[0].durationMs'
    call('--pack', expected=2)
    print('Creator CLI PASS')
