"""Integration checks against the built Windows application. No live account data."""
import json
import subprocess
import tempfile
import zipfile
from pathlib import Path

here = Path(__file__).resolve().parent
app = here / 'bin/AIMonitor-win-x64.exe'
example = here.parent / 'assets/examples/Luma'
with tempfile.TemporaryDirectory(dir=here/'bin') as tmp:
    base = Path(tmp)
    def check(path, valid=True):
        p = subprocess.run([app, '--validate-pack', path], cwd=base, timeout=20)
        assert p.returncode == (0 if valid else 1), (path, p.returncode)
        report = json.loads((base/'pack-report.json').read_text(encoding='utf8'))
        assert report['valid'] is valid, (path, report)
        print(path.name, report.get('error','OK'))
    check(example)
    check(example/'manifest.json')
    check(example.with_suffix('.aimon-pet'))
    data = (example/'sprites/idle.png').read_bytes()
    minimal = dict(schemaVersion=1, id='example.test', name='Test', version='1.0.0',
                   actions={'idle':{'frames':[{'file':'sprites/idle.png'}]}})
    def fixture(title, valid=False, extra=None, **props):
        path = base/(title+'.aimon-pet')
        with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
            z.writestr('manifest.json', json.dumps({**minimal, **props}))
            z.writestr('sprites/idle.png', data)
            for name, value in (extra or {}).items():
                z.writestr(name, value)
        check(path,valid)
    fixture('idle-only', True)
    # Luma idle is 512 square. Unused references count too.
    refs = {f'sprites/test{i}.png': data for i in range(95)}
    fixture('pixel-limit', True, extra=refs)
    refs['sprites/overflow.png'] = data
    fixture('pixel-overflow', extra=refs)
    assert 'PNG pixel budget' in json.loads((base/'pack-report.json').read_text('utf8'))['error']
    for cue, ok in [('pickup1', True), ('builtin.pickup1', True), ('pickup6', False)]:
        fixture('cue-' + cue, ok, actions={'idle': {**minimal['actions']['idle'], 'markers': [{'atMs': 0, 'sound': cue}]}})
    # Exercise the version boundary declared by the Windows build.
    declared = next(line for line in (here/'app.rc').read_text('utf8').splitlines()
                    if line.strip().startswith('PRODUCTVERSION '))
    major, minor, patch, _ = map(int, declared.split(maxsplit=1)[1].split(','))
    fixture('previous', True, minAppVersion='0.5.1')
    fixture('current', True, minAppVersion=f'{major}.{minor}.{patch}')
    fixture('future', minAppVersion=f'{major}.{minor}.{patch + 1}')
    fixture('reserved',id='builtin.poka')
    fixture('invalid-schema',schemaVersion=2)
    def emitters(items):
        return {'idle': {**minimal['actions']['idle'], 'anchors': {'tip': [0.4, 0.5]}, 'particles': items}}
    star = {'type': 'star', 'anchor': 'tip'}
    fixture('particles', True, actions=emitters([star]))
    fixture('missing-anchor', True, actions=emitters([{**star, 'anchor': 'missing'}]))
    fixture('bad-interval', actions=emitters([{**star, 'intervalMs': 0}]))
    fixture('bad-emitter', actions=emitters([{**star, 'type': 'unknown'}]))
    fixture('too-many-emitters', actions=emitters([star] * 9))
    fixture('bad-role',role='unknown')
    fixture('no-idle',actions={})
    fixture('missing-file',actions={'idle':{'frames':[{'file':'sprites/missing.png'}]}})
    fixture('bad-rect',actions={'idle':{'frames':[{'file':'sprites/idle.png','rect':[0,0,999,999]}]}})
    fixture('cycle',actions={**minimal['actions'],'wave':{'fallback':'success'}})
    fixture('bad-duration',actions={'idle':{'frames':[{'file':'sprites/idle.png','durationMs':-1}]}})
    fixture('invalid-audio',extra={'sounds/voice.wav':b'bad'})
    fixture('duplicate-case',extra={'sprites/Idle.png':data})
    fixture('path',extra={'../outside.png':data})
    fixture('unexpected',extra={'run.exe':b'not allowed'})
    fixture('ratio',extra={'README.md':b'A'*300000})
    fixture('deep',extra={'bad/file.ps1':b'x'})
    print("PASS")
