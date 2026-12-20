"""Offline integration with the packaged verifier and publisher. No live GitHub calls."""
from hashlib import sha256
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile

from test_submission import sample_submission, isolated_env

bundle = Path(__file__).resolve().parent / 'bin' / 'preview' / 'AIMonitor-win-x64.zip'


def review_fixture(root, withdraw=True):
    def encode(value):
        return json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(',', ':')).encode()

    pending, raw, pack, png = sample_submission()
    row = dict(pending["listing"], approved=True)
    empty = dict(schemaVersion=1, collection='community', catalogVersion=0, companions=[])
    listed = dict(empty, catalogVersion=1, companions=[row])
    removed = dict(empty, catalogVersion=2)
    previous = ''
    for i, (action, before, after) in enumerate(
            [('init', empty, empty), ('approve', empty, listed), ('withdraw', listed, removed)]):
        if i==2 and not withdraw:
            break
        directory = root / f'{i:08d}'
        private = directory / 'private'
        private.mkdir(parents=True)
        event = dict(action=action, author=row['author'] if i else '', version=row['version'] if i else '',
                     id=row['id'] if i else '', sha256=sha256(raw).hexdigest() if i == 1 else '',
                     reason='Private reason' if i == 2 else '', at=1797740000 + i,
                     previousSha256=previous, baseSha256=sha256(encode(before)).hexdigest(),
                     catalogSha256=sha256(encode(after)).hexdigest(), catalogVersion=after['catalogVersion'])
        previous = sha256(encode(event)).hexdigest()
        (private / 'decision.json').write_bytes(encode(event))
        (private / 'base.json').write_bytes(encode(before))
        (private / 'catalog.json').write_bytes(encode(after))
        if i:
            path = directory / 'public/community/catalog-v1.json'
            path.parent.mkdir(parents=True)
            path.write_bytes(encode(after))
        if i == 1:
            thumb = directory / 'public' / row['preview']
            thumb.parent.mkdir()
            thumb.write_bytes(png)
            archive = directory / 'release' / row['release'] / row['file']
            archive.parent.mkdir(parents=True)
            archive.write_bytes(pack)


def test_packaged_publisher():
    shell = shutil.which('pwsh.exe')
    assert shell
    with tempfile.TemporaryDirectory() as temp:
        cwd = Path(temp)
        with ZipFile(bundle) as z:
            for file in ('Publish-Community.ps1', 'AIMonitor-win-x64.exe'):
                (cwd / file).write_bytes(z.read(file))
        index = cwd / 'isolated review' / '.aimonitor-review'
        review_fixture(index)
        env = isolated_env(cwd)
        # No GitHub CLI, profiles or credentials needed for any test here.
        env['PATH'] = str(Path(shell).parent)
        script = cwd / 'Publish-Community.ps1'
        approved = cwd / 'pending' / '.aimonitor-review'
        review_fixture(approved, withdraw=False)
        first = approved / '00000001'
        withdrawn = index / '00000001'
        live = cwd / 'live.json'
        live.write_text("null", encoding="utf8")
        def check(folder, against=False):
            args = [cwd / 'AIMonitor-win-x64.exe', '--validate-revision', folder]
            if against:
                args += ['--against', live]
            r = subprocess.run(args, cwd=cwd, env=env, capture_output=True, timeout=25)
            return json.loads(r.stdout)
        projection=check(first, True)['projection']
        assert projection['state']=='apply'
        assert projection['catalogText'].encode()==(first/'private/catalog.json').read_bytes()
        assert sha256(projection['catalogText'].encode()).hexdigest()==projection['catalogSha256']
        assert check(withdrawn)['valid'] and not check(withdrawn)['publishable']
        assert not check(withdrawn, True)['valid']
        assert check(index/'00000002', True)['projection']['state']=='cancelled'
        print('Verified Chinese metadata, current eligibility and local cancellation PASS')
        # Exercise the actual script, native CLI and catalog encoding together.
        # Replace only the GitHub reads. No gh.exe is available in this sandbox.
        harness = cwd / 'check-plan.ps1'
        harness.write_text(r"""
param($decision)
$null = . "$PSScriptRoot/Publish-Community.ps1" -Revision $decision
function Invoke-GalleryApi([string]$Endpoint, [hashtable]$Data) {
    if ($Endpoint.EndsWith('/git/ref/heads/main')) { return @{object=@{sha='1'*40}} }
    if ($Endpoint -like '*/commits?*') { return }
    if ($Endpoint -eq 'graphql' -and $Data.query.StartsWith('query')) {
        return @{data=@{repository=@{object=$null;owners=$null}}}
    }
    throw 'No network writes in this test'
}
$plan = Get-ReviewPlan $decision
$state = Get-GalleryState $plan
if ($state.files.Count -ne 3 -or $state.files[0].contents -cne $plan.additions[0].contents) {
    throw 'Wrong projected catalog'
}
$registry=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($state.files[2].contents))
if (($registry | ConvertFrom-Json -AsHashtable).owners['community.sample'].author -cne '測試作者') {
    throw 'Creator identity did not round-trip'
}
""", encoding='utf8')
        r = subprocess.run([shell,'-NoProfile','-File',harness,first],
                           cwd=cwd,env=env,capture_output=True,timeout=25)
        assert r.returncode == 0, (r.stdout,r.stderr)
        print('Packaged PowerShell, native projection and UTF-8 ownership registry agree PASS')
        hidden = cwd / 'hidden.ps1'
        hidden.write_text(r"""
param($decision, $python)
$ErrorActionPreference='Stop'
$null = . "$PSScriptRoot/Publish-Community.ps1" -Revision $decision
$path = Join-Path $decision 'private/base.json'
$decoded = & $python -c 'import sys;sys.stdout.buffer.write(open(sys.argv[1],"rb").read())' $path
if ((Get-CatalogHash $decoded) -cne (Get-CatalogHash ([IO.File]::ReadAllText($path)))) { throw 'Encoding mismatch' }
if ((Get-ReviewReport $decision $decoded).projection.state -ne 'apply') { throw 'Withdrawal projection failed' }
""", encoding='utf8')
        r = subprocess.run([shell,'-NoProfile','-NonInteractive','-File',hidden,index/'00000002',sys.executable],
                           cwd=cwd,env=env,creationflags=subprocess.CREATE_NO_WINDOW,capture_output=True,timeout=25)
        assert r.returncode == 0, (r.stdout,r.stderr)
        print('Hidden UTF-8 withdrawal preview PASS')
        r = subprocess.run([shell,'-NoProfile','-File',script,'-Revision',withdrawn],
                           cwd=cwd,env=env,capture_output=True,timeout=25)
        assert r.returncode and b'Offline preview' not in r.stdout
        print('Publisher refuses a historical approval after withdrawal PASS')
        live.write_bytes((first/'private/catalog.json').read_bytes())
        assert check(first, True)['projection']['state']=='done'
        assert check(index/'00000002', True)['projection']['state']=='apply'
        print('Public withdrawal and idempotent completion PASS')
        for folder, action in [(first, 'approve'), (index/'00000002', 'withdraw')]:
            result = subprocess.run([shell, '-NoProfile', '-File', script, '-Revision', folder],
                                    cwd=cwd, env=env, capture_output=True, timeout=25)
            assert result.returncode == 0, (result.stderr, result.stdout)
            assert b'Offline preview' in result.stdout and action.encode() in result.stdout
            assert b'Private reason' not in result.stdout
            print(f'Packaged publisher verified {action} with native CLI PASS', flush=True)
        (first / 'public/community/sample/preview.png').write_bytes(b'changed')
        result = subprocess.run([shell, '-NoProfile', '-File', script, '-Revision', first],
                                cwd=cwd, env=env, capture_output=True, timeout=25)
        assert result.returncode != 0
        print('Changed staged bytes rejected before publication PASS', flush=True)


if __name__ == '__main__':
    test_packaged_publisher()
