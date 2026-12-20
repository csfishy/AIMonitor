#Requires -Version 7.4
# Offline tests. Load only the business logic; the real EXE and GitHub CLI
# transport functions are deliberately excluded from this process.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$repository = 'csfishy/AIMonitor-Gallery'
$catalogPath = 'community/catalog-v1.json'
$source = Join-Path $PSScriptRoot 'Publish-Community.ps1'
$errors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile($source, [ref]$null, [ref]$errors)
if ($errors) { throw $errors[0] }
foreach ($fn in $ast.EndBlock.Statements) {
    if ($fn -is [System.Management.Automation.Language.FunctionDefinitionAst] -and
        $fn.Name -in 'Read-VerifiedFile','Get-ReviewPlan','Get-GalleryState','Confirm-GalleryAsset','Publish-ReviewPlan',
                     'Get-MainHead','Get-Snapshot','Set-Owner','Get-CatalogHash','Get-Registry','Assert-CurrentDecision','Find-Release') {
        . ([scriptblock]::Create($fn.Extent.Text))
    }
}

function Assert-Result([bool]$Condition, [string]$Message) {
    if (!$Condition) { throw $Message }
    Write-Output "$Message PASS"
}
function Assert-Rejected([scriptblock]$Run, [string]$Message) {
    $rejected = $false
    try { $null = & $Run } catch { $rejected = $true }
    Assert-Result $rejected $Message
}
function Get-Digest([byte[]]$Data) {
    return [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($Data)).ToLowerInvariant()
}
function Get-ReviewReport([string]$Directory,[string]$Live) {
    if ($Directory -ne $root) { throw "Unexpected revision path." }
    $report=$mock.report.Clone()
    if ($Live) {
        $target=[IO.File]::ReadAllText("$Directory/public/community/catalog-v1.json")
        $state=if ($mock.cancelled) { 'cancelled' } elseif ($Live -ceq $target) { 'done' } else { 'apply' }
        if ($Live -notin 'null',$target,[IO.File]::ReadAllText("$Directory/private/base.json")) { throw 'Conflict' }
        $report.projection=@{state=$state;catalogText=$target;catalogSha256=(Get-CatalogHash $target)}
    }
    return $report
}
function Send-GalleryAsset($Asset, [string]$File,[long]$ReleaseId) {
    if ($ReleaseId -ne 42) { throw 'Missing exact draft ID' }
    if (!$mock.release.draft) { throw 'Upload to non-draft forbidden' }
    if ($mock.failUpload) { throw 'Simulated network loss.' }
    if ($mock.uploaded -or [IO.Path]::GetFileName($File) -cne 'sample.aimon-pet') { throw 'Invalid upload.' }
    $mock.uploaded = [IO.File]::ReadAllBytes($File)
    $mock.release.assets = @(@{name=$Asset.file; size=$mock.uploaded.Length; id=43;state='uploaded'})
}
function Receive-GalleryAsset([long]$AssetID, [string]$File) {
    if ($AssetID -ne 43) { throw 'Unverified download' }
    if ($mock.corrupt) { [IO.File]::WriteAllText($File,'corrupted') }
    else { [IO.File]::WriteAllBytes($File, $mock.uploaded) }
    if ($mock.withdraw) { $mock.report.publishable=$false }
    $mock.downloads++
}
function Invoke-GalleryApi([string]$Endpoint, [hashtable]$Data,[string]$Method='POST') {
    $mock.calls++
    if ($Endpoint -ceq "repos/$repository/git/ref/heads/main") { return @{object=@{sha=$mock.head}} }
    if ($Endpoint -like "repos/$repository/commits?*") { return $mock.legacy }
    if ($Endpoint -like "repos/$repository/releases?per_page*") { if ($mock.release) {return $mock.release}; return }
    if ($Endpoint -ceq "repos/$repository/releases/42") {
        if ($Method -eq 'PATCH') {
            if (!$mock.commits -or $Data.draft -ne $false) { throw 'Premature release' }
            if ($mock.failPatch) { throw 'Lost connection' }
            $mock.release.draft=$false
        }
        return $mock.release
    }
    if ($Endpoint -ceq "repos/$repository/releases") {
        if ($mock.release -or $Data.tag_name -cne $tag -or $Data.target_commitish -cne $mock.head -or
            $Data.make_latest -cne 'false' -or $Data.draft -ne $true -or ($Data | ConvertTo-Json) -match 'SECRET') { throw 'Bad release.' }
        $mock.release = @{id=42;tag_name=$tag;name=$Data.name;body=$Data.body;draft=$true;prerelease=$false;assets=@()}
        return $mock.release
    }
    if ($Endpoint -ceq "repos/$repository/git/blobs/$('3'*40)") {
        return @{encoding='base64';content=$mock.files[1].contents}
    }
    if ($Endpoint -cne 'graphql') { throw 'Unexpected endpoint.' }
    if ($Data.query.StartsWith('query')) {
        if ($Data.variables.Contains('preview')) { return @{data=@{repository=@{preview=@{oid='3'*40}}}} }
        if ($mock.past.Contains($Data.variables.path)) { return @{data=@{repository=$mock.past[$Data.variables.path]}} }
        if ($Data.variables.path -cne "$($mock.head):$catalogPath") { throw 'Wrong catalog location.' }
        return @{data=@{repository=@{object=$mock.live;owners=$mock.owners}}}
    }
    $commit = $Data.variables.input
    if ($commit.branch.repositoryNameWithOwner -cne $repository -or $commit.branch.branchName -cne 'main' -or
        $commit.expectedHeadOid -cne $mock.head -or ($commit | ConvertTo-Json -Depth 10) -match 'SECRET') {
        throw 'Unpinned or unsafe commit.'
    }
    if ($mock.race) { throw 'Simulated stale head.' }
    $mock.commits++
    $mock.files = $commit.fileChanges.additions.Clone()
    $mock.live = @{text=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($mock.files[0].contents)); isTruncated=$false}
    $mock.owners = @{text=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($mock.files[-1].contents)); isTruncated=$false}
    $mock.head = ('2' * 39) + $mock.commits
    return @{data=@{createCommitOnBranch=@{commit=@{oid=$mock.head}}}}
}

$temp = [IO.Directory]::CreateTempSubdirectory('AIMonitor-PublishTest-')
try {
    $tag = 'community-sample-v1.0.0'
    $id = 'community.sample'
    $pack = [Text.Encoding]::UTF8.GetBytes('verified pack')
    $cover = [Text.Encoding]::UTF8.GetBytes('verified preview')
    $row = @{
        id=$id; version='1.0.0'; approved=$true; official=$false; builtin=$false
        author='測試作者'; file='sample.aimon-pet'; release=$tag; size=$pack.Length
        preview='community/sample/preview.png'; sha256=Get-Digest $pack; previewSha256=Get-Digest $cover
    }
    $base = '{"schemaVersion":1,"collection":"community","catalogVersion":0,"companions":[]}'
    $catalog = @{schemaVersion=1;collection='community';catalogVersion=1;companions=@($row)} | ConvertTo-Json -Depth 6
    $root = [IO.Directory]::CreateDirectory((Join-Path $temp.FullName '.aimonitor-review/00000001')).FullName
    foreach ($folder in 'private','public/community/sample',"release/$tag") {
        $null = [IO.Directory]::CreateDirectory((Join-Path $root $folder))
    }
    [IO.File]::WriteAllBytes("$root/release/$tag/sample.aimon-pet",$pack)
    [IO.File]::WriteAllBytes("$root/public/community/sample/preview.png",$cover)
    [IO.File]::WriteAllText("$root/private/decision.json",'SECRET')
    [IO.File]::WriteAllText("$root/private/base.json",$base)
    [IO.File]::WriteAllText("$root/public/$catalogPath",$catalog)
    $mock = @{
        head='1'*40; calls=0; commits=0; downloads=0; live=$null; release=$null; uploaded=$null
        race=$false; corrupt=$false; failUpload=$false; failPatch=$false; withdraw=$false
        owners=$null; legacy=@(); past=@{}; cancelled=$false
        report=@{
            valid=$true; publishable=$true; historyHead='b'*64; action='approve'; id=$id; catalogVersion=1
            baseSha256=Get-Digest ([Text.Encoding]::UTF8.GetBytes($base))
            sha256=Get-Digest ([Text.Encoding]::UTF8.GetBytes($catalog))
        }
    }
    $plan = Get-ReviewPlan $root
    $output = Publish-ReviewPlan $plan $false
    Assert-Result ($mock.calls -eq 0 -and $output.status -eq 'Offline preview') 'Offline plan performs no network operations'
    Assert-Rejected { Publish-ReviewPlan $plan $true ('1'*40) ('c'*64) } 'Preview history mismatch blocked'
    Assert-Rejected { Publish-ReviewPlan $plan $true ('2'*40) ('b'*64) } 'Preview Git head mismatch blocked'
    Assert-Result (!$mock.release -and !$mock.commits) 'Preview mismatch creates no draft or commit'
    $mock.report.publishable=$false
    Assert-Rejected { Get-ReviewPlan $root } 'Superseded approval blocked offline'
    $mock.report.publishable=$true
    $mock.report.action = 'reject'
    Assert-Rejected { Get-ReviewPlan $root } 'Declined revision blocked'
    $mock.report.action = 'approve'
    [IO.File]::AppendAllText("$root/public/$catalogPath", ' ')
    Assert-Rejected { Get-ReviewPlan $root } 'Changed catalog blocked'
    [IO.File]::WriteAllText("$root/public/$catalogPath",$catalog)
    [IO.File]::AppendAllText("$root/release/$tag/sample.aimon-pet",'SECRET')
    Assert-Rejected { Get-ReviewPlan $root } 'Changed release blocked'
    $mock.report.historyHead = 'c'*64
    Assert-Rejected { Publish-ReviewPlan $plan $true } 'A new local decision invalidates an existing plan'
    $mock.report.historyHead = 'b'*64
    $mock.live = @{text='{"catalogVersion":99}'; isTruncated=$false}
    Assert-Rejected { Publish-ReviewPlan $plan $true } 'Stale remote catalog blocked'
    Assert-Result (!$mock.release -and !$mock.commits) 'No write on catalog conflict'
    $mock.live = $null
    $mock.failUpload = $true
    Assert-Rejected { Publish-ReviewPlan $plan $true } 'Interrupted release stops before catalog change'
    $mock.failUpload = $false
    $mock.corrupt = $true
    Assert-Rejected { Publish-ReviewPlan $plan $true } 'Corrupt download stops before catalog change'
    Assert-Result (!$mock.commits -and $mock.downloads -eq 1) 'Release verified before publication'
    Assert-Result ($mock.release.draft -and !$mock.commits) 'Failed checks leave private draft only'
    $mock.corrupt = $false
    $mock.withdraw=$true
    Assert-Rejected { Publish-ReviewPlan $plan $true } 'Approval revoked during verification'
    Assert-Result ($mock.release.draft -and !$mock.commits) 'Revoked approval cannot create a public listing'
    $mock.report.publishable=$true
    $mock.withdraw=$false
    $mock.race = $true
    Assert-Rejected { Publish-ReviewPlan $plan $true } 'Concurrent push aborts atomic commit'
    Assert-Result ($mock.release.draft -and !$mock.commits) 'Commit race leaves the release private'
    $mock.race = $false
    $mock.failPatch = $true
    Assert-Rejected { Publish-ReviewPlan $plan $true } 'Publish interruption after successful commit'
    Assert-Result ($mock.release.draft -and $mock.commits -eq 1) 'Final release can be resumed after commit'
    $mock.failPatch=$false
    $output = Publish-ReviewPlan $plan $true
    Assert-Result ($output.status -ceq 'Published' -and $mock.commits -eq 1 -and
        !$mock.release.draft -and $mock.files.Count -eq 3 -and $mock.files[0].path -ceq $catalogPath -and
        $mock.files[1].path -ceq $row.preview -and $mock.live.text -ceq $catalog -and
        (Get-Digest $mock.uploaded) -ceq $row.sha256) 'Retry publishes only the verified pack, preview and catalog'
    $output = Publish-ReviewPlan $plan $true
    Assert-Result ($mock.commits -eq 1 -and $output.status -eq 'Already published') 'Repeated operation is idempotent'
    $mock.files[1] = @{contents='different'}
    Assert-Rejected { Publish-ReviewPlan $plan $true } 'Published preview must match on retries'
    $mock.files[1] = @{contents=[Convert]::ToBase64String($cover)}
    $mock.release.assets += @(@{id=99})
    Assert-Rejected { Publish-ReviewPlan $plan $true } 'Conflicting assets blocked'
    $withdrawn = '{"schemaVersion":1,"collection":"community","catalogVersion":2,"companions":[]}'
    $mock.report.baseSha256 = $mock.report.sha256
    $mock.report.sha256 = Get-Digest ([Text.Encoding]::UTF8.GetBytes($withdrawn))
    $mock.report.action = 'withdraw'
    $mock.report.catalogVersion = 2
    [IO.File]::WriteAllText("$root/private/base.json",$catalog)
    [IO.File]::WriteAllText("$root/public/$catalogPath",$withdrawn)
    $plan = Get-ReviewPlan $root
    $mock.cancelled=$true
    $output=Publish-ReviewPlan $plan $true
    Assert-Result ($output.status.StartsWith('Cancelled') -and $mock.commits -eq 1) 'Local cancellation makes no public change'
    $mock.cancelled=$false
    $output = Publish-ReviewPlan $plan $true
    Assert-Result ($mock.commits -eq 2 -and $mock.files.Count -eq 2 -and
        $mock.files[0].path -ceq $catalogPath -and $mock.live.text -ceq $withdrawn) 'Withdrawal updates catalog and preserves ownership'
    $registry = Get-Registry @{object=$mock.live;owners=$mock.owners} $mock.head
    $new=[Text.Json.Nodes.JsonNode]::Parse('{"id":"community.sample","author":"Else","version":"2.0.0"}')
    Assert-Rejected { Set-Owner $registry $new $true } 'A removed ID cannot be transferred to someone else'
    $new['author']=[Text.Json.Nodes.JsonValue]::Create('測試作者')
    Set-Owner $registry $new $true
    Assert-Rejected { Set-Owner $registry $new $true } 'A removed edition cannot be silently reissued'
    Assert-Rejected { Get-Registry @{object=@{text='{}'};owners=$mock.owners} $mock.head } 'Registry binding blocks a changed catalog'
    $mock.legacy=@(@{sha='a'*40},@{sha='b'*40})
    $mock.past["$('a'*40):$catalogPath"]=@{object=$mock.live;owners=$null}
    $mock.past["$('b'*40):$catalogPath"]=@{object=@{text=$catalog;isTruncated=$false};owners=$null}
    $registry=Get-Registry @{object=$mock.live;owners=$null} $mock.head
    Assert-Result ($registry['owners'][$id]['author'].GetValue[string]() -ceq $row.author) 'Restore historical credits from public Git history'
    $mock.legacy=@(@{sha='a'*40})
    Assert-Rejected { Get-Registry @{object=$mock.live;owners=$null} $mock.head } 'Incomplete legacy history fails closed'
} finally {
    $temp.Delete($true)
}
