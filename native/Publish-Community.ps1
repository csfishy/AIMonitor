#Requires -Version 7.4
<#
.SYNOPSIS
Check one private AIMonitor review decision. Only -Publish contacts GitHub.
.DESCRIPTION
Run a trusted copy of this script beside the matching AIMonitor-win-x64.exe.
The default is a fully offline plan. Publish approved revisions in order with
-Publish using a maintainer's GitHub CLI session. Declined work, reasons,
private records and ZIPs are never added to GitHub.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory, Position=0)] [string] $Revision,
    [switch] $Publish,
    [ValidatePattern('^[0-9a-f]{40}$')][string] $ExpectedHead,
    [ValidatePattern('^[0-9a-f]{64}$')][string] $ExpectedHistory
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
# Native JSON is UTF-8 even when CREATE_NO_WINDOW selects a legacy code page.
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$OutputEncoding = [Console]::OutputEncoding
$repository = 'csfishy/AIMonitor-Gallery'
$catalogPath = 'community/catalog-v1.json'
$ghPath = Join-Path ([Environment]::GetFolderPath('ProgramFiles')) 'GitHub CLI/gh.exe'
if ($ExpectedHead) {
    $env:GH_PROMPT_DISABLED='1'
    $env:GH_NO_UPDATE_NOTIFIER='1'
}

function Get-ReviewReport([string]$Directory, [string]$Live) {
    $app = Join-Path $PSScriptRoot 'AIMonitor-win-x64.exe'
    $arguments = @('--validate-revision', $Directory)
    $temp = $null
    try {
        if ($Live) {
            $temp = [IO.Directory]::CreateTempSubdirectory('AIMonitor-Catalog-')
            $file = Join-Path $temp.FullName 'catalog.json'
            [IO.File]::WriteAllText($file,$Live,[Text.UTF8Encoding]::new($false,$true))
            $arguments += @('--against',$file)
        }
        $json = & $app @arguments | Out-String
        if ($LASTEXITCODE -ne 0) { throw 'Invalid decision, changed files, or incompatible live catalog. Check publication order.' }
        return ($json | ConvertFrom-Json -AsHashtable)
    } finally {
        if ($temp) { $temp.Delete($true) }
    }
}

function Read-VerifiedFile([string]$Path, [string]$Digest, [int]$Limit) {
    $file = Get-Item -LiteralPath $Path -Force
    if ($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $file.Length -lt 1 -or $file.Length -gt $Limit) { throw 'Invalid revision file.' }
    $data = [IO.File]::ReadAllBytes($file.FullName)
    if ($data.Length -gt $Limit -or [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($data)) -ne $Digest) {
        throw 'Revision changed after validation. Check the decision again.'
    }
    return ,$data
}

function Get-ReviewPlan([string]$Directory) {
    $root = (Get-Item -LiteralPath $Directory -Force).FullName
    $report = Get-ReviewReport $root
    if ($report.valid -isnot [bool] -or !$report.valid -or $report.action -cnotin 'approve','withdraw' -or
        $report.id -cnotmatch '^community\.[a-z0-9](?:[a-z0-9-]|\.[a-z0-9-])*\z') {
        throw 'Only validated approvals or withdrawals can be published.'
    }
    if ($report.publishable -isnot [bool] -or !$report.publishable -or $report.historyHead -cnotmatch '^[a-f0-9]{64}\z') {
        throw 'Superseded or withdrawn. Select the current decision in History.'
    }
    # Bind the bytes to this history head and recheck it before committing.
    $utf8 = [Text.UTF8Encoding]::new($false, $true)
    $base = Read-VerifiedFile (Join-Path $root 'private/base.json') $report.baseSha256 1MB
    $next = Read-VerifiedFile (Join-Path $root "public/$catalogPath") $report.sha256 1MB
    $before = [Text.Json.Nodes.JsonNode]::Parse($utf8.GetString($base))
    $after = [Text.Json.Nodes.JsonNode]::Parse($utf8.GetString($next))
    if ($after['catalogVersion'].GetValue[int]() -ne $report.catalogVersion -or
        $before['catalogVersion'].GetValue[int]() + 1 -ne $report.catalogVersion) {
        throw 'Catalog version must advance by one.'
    }
    $plan = @{
        root = $root
        history = $report.historyHead
        action = $report.action
        id = $report.id
        catalogVersion = $report.catalogVersion
        before = $before
        after = $after
        additions = @(@{ path = $catalogPath; contents = [Convert]::ToBase64String($next) })
        asset = $null
    }
    if ($report.action -ceq 'approve') {
        $item = @(($utf8.GetString($next) | ConvertFrom-Json -AsHashtable).companions |
            Where-Object { $_.id -ceq $report.id })
        if ($item.Count -ne 1) { throw 'Missing approved listing.' }
        $item = $item[0]
        $slug = $report.id.Substring('community.'.Length)
        if ($item.version -cnotmatch '^\d+\.\d+\.\d+\z' -or $item.release -cne "community-$slug-v$($item.version)" -or
            $item.file -cne "$slug.aimon-pet" -or $item.preview -cne "community/$slug/preview.png" -or
            !$item.approved -or $item.official -or $item.builtin) { throw 'Unexpected publication target.' }
        $image = Read-VerifiedFile (Join-Path $root "public/$($item.preview)") $item.previewSha256 2MB
        $pack = Read-VerifiedFile (Join-Path $root "release/$($item.release)/$($item.file)") $item.sha256 32MB
        if ($pack.Length -ne $item.size) { throw 'Pack size mismatch.' }
        $plan.additions += @{ path = $item.preview; contents = [Convert]::ToBase64String($image) }
        $plan.asset = @{ tag = $item.release; file = $item.file; bytes = $pack; digest = $item.sha256 }
    }
    return $plan
}

# The transport functions below are the only points that use GitHub CLI.
function Invoke-GalleryApi([string]$Endpoint, [hashtable]$Data, [string]$Method='POST') {
    $arguments = @('api','--hostname','github.com',$Endpoint)
    if ($Data) {
        $json = $Data | ConvertTo-Json -Depth 15 -Compress
        $response = $json | & $ghPath @arguments --method $Method --input -
    } else {
        $response = & $ghPath @arguments --method GET
    }
    if ($LASTEXITCODE -ne 0) { throw "GitHub request failed for $Endpoint." }
    $result = ($response | Out-String) | ConvertFrom-Json -AsHashtable
    if ($result -is [System.Collections.IDictionary] -and $result.Contains('errors')) { throw 'GitHub refused the request. Check repository access and branch state.' }
    if ($null -ne $result) { return $result }
}

function Send-GalleryAsset($Asset, [string]$File, [long]$ReleaseId) {
    # Bind the upload to this exact draft, never to a second lookup by tag.
    $url = "https://uploads.github.com/repos/$repository/releases/$ReleaseId/assets?name=$($Asset.file)"
    & $ghPath api --hostname github.com $url --method POST -H 'Content-Type: application/octet-stream' --input $File | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Upload failed. Verify the release and retry this revision.' }
}

function Receive-GalleryAsset([long]$Id, [string]$File) {
    # PowerShell 7.4 preserves bytes redirected from native commands.
    & $ghPath api --hostname github.com "repos/$repository/releases/assets/$Id" -H 'Accept: application/octet-stream' > $File
    if ($LASTEXITCODE -ne 0) { throw 'Cannot verify the release asset.' }
}

function Get-Snapshot([string]$Head) {
    if ($Head -cnotmatch '^[0-9a-f]{40}\z') { throw 'Invalid GitHub commit.' }
    $query = @'
query($path:String!, $owners:String!) {
  repository(owner:"csfishy",name:"AIMonitor-Gallery") {
    object(expression:$path) { ... on Blob { text isTruncated } }
    owners: object(expression:$owners) { ... on Blob { text isTruncated } }
  }
}
'@
    $result = Invoke-GalleryApi 'graphql' @{
        query=$query; variables=@{path="$Head`:$catalogPath";owners="$Head`:community-owners-v1.json"}
    }
    $repo = $result.data.repository
    foreach ($blob in @($repo.object,$repo.owners)) {
        if ($null -ne $blob -and ($blob.isTruncated -or !$blob.text)) { throw 'Unreadable gallery metadata.' }
    }
    return $repo
}

function Set-Owner($Registry, $Item, [bool]$NewEdition) {
    $id = $Item['id'].GetValue[string]()
    $credit = $Item['author'].GetValue[string]()
    $version = $Item['version'].GetValue[string]()
    if ($id -cnotmatch '^community\.[a-z0-9.-]+\z' -or !$credit -or $version -cnotmatch '^\d+\.\d+\.\d+\z') {
        throw 'Invalid public ownership record.'
    }
    $old = $Registry['owners'][$id]
    if ($old) {
        $prior = $old['version'].GetValue[string]()
        if (![string]::Equals($old['author'].GetValue[string](),$credit,[StringComparison]::Ordinal) -or
            [version]$version -lt [version]$prior -or ($NewEdition -and [version]$version -eq [version]$prior)) {
            throw 'Community ID reserved by a previous creator or version.'
        }
    }
    $record = [Text.Json.Nodes.JsonObject]::new()
    $record['author'] = [Text.Json.Nodes.JsonValue]::Create($credit)
    $record['version'] = [Text.Json.Nodes.JsonValue]::Create($version)
    $Registry['owners'][$id] = $record
}

function Get-CatalogHash([string]$Text) {
    return [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes($Text))).ToLowerInvariant()
}

function Get-Registry($Repo, [string]$Head) {
    # The registry travels with the public catalog. It contains no pending or
    # rejected names, private decision numbers, reviewer details or reasons.
    $current = $null
    if ($Repo.object) { $current = [Text.Json.Nodes.JsonNode]::Parse([string]$Repo.object.text) }
    if ($Repo.owners) {
        $registry = [Text.Json.Nodes.JsonNode]::Parse([string]$Repo.owners.text)
        if (!$current -or $registry['schemaVersion'].GetValue[int]() -ne 1 -or
            $registry['owners'] -isnot [Text.Json.Nodes.JsonObject] -or
            $registry['catalogSha256'].GetValue[string]() -cne (Get-CatalogHash $Repo.object.text)) {
            throw 'The public catalog and its ownership registry do not match.'
        }
        foreach ($row in $current['companions'].AsArray()) {
            $known = $registry['owners'][$row['id'].GetValue[string]()]
            if (!$known -or ![Text.Json.Nodes.JsonNode]::DeepEquals($known['author'],$row['author']) -or
                    ![Text.Json.Nodes.JsonNode]::DeepEquals($known['version'],$row['version'])) {
                throw 'An active companion has no matching creator record.'
            }
        }
        return ,$registry
    }
    # One-time upgrade of pre-registry galleries. Reconstruct from immutable
    # main history, including removed listings. Refuse a partial legacy history.
    $registry = [Text.Json.Nodes.JsonNode]::Parse('{"schemaVersion":1,"owners":{}}')
    $history = [Collections.Generic.List[string]]::new()
    for ($page=1; ; $page++) {
        $commits = @(Invoke-GalleryApi "repos/$repository/commits?sha=$Head&path=$catalogPath&per_page=100&page=$page")
        foreach ($commit in $commits) { $history.Add($commit.sha) }
        if ($commits.Count -lt 100) { break }
    }
    $history.Reverse()
    $counter = 0
    $previous = $null
    foreach ($sha in $history) {
        $snapshot = Get-Snapshot $sha
        if (!$snapshot.object -or $snapshot.owners) { throw 'Restore the missing ownership registry from Git history.' }
        $doc = [Text.Json.Nodes.JsonNode]::Parse([string]$snapshot.object.text)
        if ([Text.Json.Nodes.JsonNode]::DeepEquals($doc,$previous)) { continue }
        $counter++
        if ($doc['catalogVersion'].GetValue[int]() -ne $counter -or $doc['collection'].GetValue[string]() -cne 'community') {
            throw 'Incomplete legacy gallery history. Recover the ownership registry before publishing.'
        }
        foreach ($row in $doc['companions'].AsArray()) { Set-Owner $registry $row $false }
        $previous = $doc
    }
    if (![Text.Json.Nodes.JsonNode]::DeepEquals($current,$previous)) { throw 'Missing legacy catalog history.' }
    return ,$registry
}

function Assert-CurrentDecision($Plan, [string]$Live) {
    $check = Get-ReviewReport $Plan.root $Live
    if ($check.valid -ne $true -or $check.publishable -ne $true -or $check.historyHead -cne $Plan.history -or
        $check.action -cne $Plan.action -or $check.id -cne $Plan.id -or $check.catalogVersion -ne $Plan.catalogVersion) {
        throw 'Review history changed. Run the offline preview again.'
    }
    return $check
}

function Get-MainHead {
    $head = (Invoke-GalleryApi "repos/$repository/git/ref/heads/main").object.sha
    if ($head -cnotmatch '^[0-9a-f]{40}\z') { throw 'Invalid main branch reference.' }
    return $head
}

function Get-GalleryState($Plan) {
    $head = Get-MainHead
    $repo = Get-Snapshot $head
    $live = if ($repo.object) { [string]$repo.object.text } else { 'null' }
    $projection = (Assert-CurrentDecision $Plan $live).projection
    $state = @{head=$head;done=$projection.state -ceq 'done';cancelled=$projection.state -ceq 'cancelled'}
    if ($state.cancelled) {
        if ($Plan.asset) { throw 'Unexpected cancelled approval.' }
        return $state
    }
    if ($projection.state -cnotin 'apply','done') { throw 'Invalid catalog projection.' }
    $text = [string]$projection.catalogText
    if ((Get-CatalogHash $text) -cne $projection.catalogSha256) { throw 'Catalog encoding mismatch.' }
    $catalog = [Text.Json.Nodes.JsonNode]::Parse($text)
    $registry = Get-Registry $repo $head
    if ($Plan.asset) {
        $rows = @($catalog['companions'].AsArray() | Where-Object { $_['id'].GetValue[string]() -ceq $Plan.id })
        if ($rows.Count -ne 1 -or $rows[0]['sha256'].GetValue[string]() -cne $Plan.asset.digest) {
            throw 'Approved edition missing from projected catalog.'
        }
        if (!$state.done) { Set-Owner $registry $rows[0] $true }
    }
    if ($state.done -and $Plan.asset) {
        $query = @'
query($preview:String!) {
  repository(owner:"csfishy",name:"AIMonitor-Gallery") { preview: object(expression:$preview) { oid } }
}
'@
        $check = Invoke-GalleryApi 'graphql' @{query=$query;variables=@{preview="$head`:$($Plan.additions[1].path)"}}
        $oid = $check.data.repository.preview.oid
        if ($oid -cnotmatch '^[0-9a-f]{40}\z') { throw 'Missing published preview.' }
        $blob = Invoke-GalleryApi "repos/$repository/git/blobs/$oid"
        if ($blob.encoding -cne 'base64' -or ($blob.content -replace '\s','') -cne $Plan.additions[1].contents) {
            throw 'Published preview differs from the approved image.'
        }
    }
    $registry['catalogSha256'] = [Text.Json.Nodes.JsonValue]::Create((Get-CatalogHash $text))
    $ownerBytes = [Text.Encoding]::UTF8.GetBytes($registry.ToJsonString())
    if ($ownerBytes.Length -gt 1MB) { throw 'Ownership registry exceeds the publication limit.' }
    $state.files = @(@{path=$catalogPath;contents=[Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($text))})
    if ($Plan.asset) { $state.files += $Plan.additions[1] }
    $state.files += @{path='community-owners-v1.json';contents=[Convert]::ToBase64String($ownerBytes)}
    return $state
}

function Find-Release($Asset) {
    # A GET by tag alone can miss drafts. Enumerate as the maintainer.
    $found = $null
    for ($page=1; ; $page++) {
        $list = @(Invoke-GalleryApi "repos/$repository/releases?per_page=100&page=$page")
        foreach ($release in $list) {
            if ($release.tag_name -ceq $Asset.tag) {
                if ($found) { throw 'Ambiguous draft or release. Reconcile before retrying.' }
                $found = $release
            }
        }
        if ($list.Count -lt 100) { return $found }
    }
}

function Confirm-GalleryAsset($Plan, $State) {
    $asset = $Plan.asset
    $title = "$($Plan.id) - $($asset.tag)"
    $marker = "Reviewed companion for AIMonitor. SHA-256: $($asset.digest)"
    $release = Find-Release $asset
    if (!$release) {
        if ($State.done) { throw 'Published catalog is missing its release. Reconcile the gallery.' }
        $release = Invoke-GalleryApi "repos/$repository/releases" @{
            tag_name=$asset.tag; target_commitish=$State.head; name=$title; make_latest='false'
            body=$marker; draft=$true
        }
    }
    if ($release.name -cne $title -or $release.body -cne $marker -or $release.prerelease -or
        $release.tag_name -cne $asset.tag -or $release.id -notmatch '^[1-9]\d*\z' -or $release.draft -isnot [bool]) {
        throw 'The release tag is already in use.'
    }
    $temp = [IO.Directory]::CreateTempSubdirectory('AIMonitor-Approved-')
    try {
        if ($release.assets.Count -eq 0 -and $release.draft -and !$State.done) {
            $source = Join-Path $temp.FullName $asset.file
            [IO.File]::WriteAllBytes($source, $asset.bytes)
            Send-GalleryAsset $asset $source $release.id
        }
        $verified = Invoke-GalleryApi "repos/$repository/releases/$($release.id)"
        if ($verified.tag_name -cne $asset.tag -or $verified.body -cne $marker -or $verified.name -cne $title -or
            $verified.draft -ne $release.draft -or $verified.prerelease -or $verified.assets.Count -ne 1 -or
            $verified.assets[0].name -cne $asset.file -or $verified.assets[0].size -ne $asset.bytes.Length -or
            $verified.assets[0].state -cne 'uploaded' -or $verified.assets[0].id -notmatch '^[1-9]\d*\z') {
            throw 'Conflicting release assets. No files were overwritten.'
        }
        $copy = Join-Path $temp.FullName 'verified.bin'
        Receive-GalleryAsset $verified.assets[0].id $copy
        $null = Read-VerifiedFile $copy $asset.digest 32MB
        return $verified
    } finally {
        $temp.Delete($true)
    }
}

function Publish-ReviewPlan($Plan, [bool]$Apply, [string]$PinnedHead="", [string]$PinnedHistory="") {
    if ($PinnedHistory -and $PinnedHistory -cne $Plan.history) { throw "Review changed after preview." }
    $summary = [ordered]@{
        repository=$repository; action=$Plan.action; id=$Plan.id; catalogVersion=$Plan.catalogVersion
        paths=@($Plan.additions.path) + @('community-owners-v1.json'); release=if ($Plan.asset) { $Plan.asset.tag } else { $null }
        status='Offline preview'
    }
    if (!$Apply) { return [pscustomobject]$summary }
    $state = Get-GalleryState $Plan
    if ($PinnedHead -and $PinnedHead -cne $state.head) { throw "Gallery changed after preview." }
    if ($state.cancelled) {
        $summary.status = 'Cancelled locally. No public listing to remove.'
        return [pscustomobject]$summary
    }
    $desk = [IO.Directory]::GetParent($Plan.root).Parent.FullName
    $lock = [IO.FileStream]::new((Join-Path $desk '.publish.lock'),'CreateNew','Write','None',4096,[IO.FileOptions]::DeleteOnClose)
    try {
        $null = Assert-CurrentDecision $Plan
        if ((Get-MainHead) -cne $state.head) { throw 'Remote branch changed during verification. Retry this decision.' }
        $release = if ($Plan.asset) { Confirm-GalleryAsset $Plan $state }
        $pendingDraft = $release -and $release.draft
        $null = Assert-CurrentDecision $Plan
        if (!$state.done) {
            # Keep new assets private until the conditional catalog commit succeeds.
            $mutation = @'
mutation($input:CreateCommitOnBranchInput!) {
  createCommitOnBranch(input:$input) { commit { oid } }
}
'@
            $payload = @{
                branch=@{repositoryNameWithOwner=$repository; branchName='main'}
                expectedHeadOid=$state.head
                message=@{headline="Community catalog $($Plan.catalogVersion) - $($Plan.action) $($Plan.id)"}
                fileChanges=@{additions=$state.files}
            }
            $result = Invoke-GalleryApi 'graphql' @{query=$mutation; variables=@{input=$payload}}
            $summary.commit = $result.data.createCommitOnBranch.commit.oid
            if ($summary.commit -cnotmatch '^[a-f0-9]{40}\z') { throw 'Commit was not confirmed. Check the remote and retry.' }
            $state.head = $summary.commit
        }
        if ($pendingDraft) {
            try {
                if ((Get-MainHead) -cne $state.head) { throw 'Branch moved.' }
                $null = Assert-CurrentDecision $Plan
                $check = Invoke-GalleryApi "repos/$repository/releases/$($release.id)"
                if (!$check.draft -or $check.tag_name -cne $Plan.asset.tag -or $check.assets.Count -ne 1 -or
                    $check.assets[0].id -ne $release.assets[0].id -or $check.assets[0].name -cne $Plan.asset.file -or
                    $check.body -cne $release.body -or $check.name -cne $release.name -or $check.prerelease) {
                    throw 'Draft changed.'
                }
                $public = Invoke-GalleryApi "repos/$repository/releases/$($release.id)" @{draft=$false;make_latest='false'} 'PATCH'
                if ($public.draft -or $public.id -ne $release.id) { throw 'Publication not confirmed.' }
            } catch {
                throw 'Catalog committed. Release not confirmed. Check the remote and retry this same decision before continuing.'
            }
        }
        $summary.status = if ($state.done -and !$pendingDraft) { 'Already published' } else { 'Published' }
        return [pscustomobject]$summary
    } finally {
        $lock.Dispose()
    }
}

# Only the current user's private review desk can authorize a live change.
# Never trust an incoming ZIP's parent folder or a directory sent by a creator.
if ($Publish) {
    $desk = Join-Path $env:LOCALAPPDATA 'AiMonitorNative/CommunityReview'
    $index = Join-Path $desk '.aimonitor-review'
    $selection = Get-Item -LiteralPath $Revision -Force
    if (!$selection.PSIsContainer -or $selection.Name -cnotmatch '^[0-9]{8}\z' -or
        $selection.Parent.FullName -ine [IO.Path]::GetFullPath($index)) {
        throw 'Publish from your local Review center history only.'
    }
    foreach ($folder in @($desk, $index, $selection.FullName)) {
        if ((Get-Item -LiteralPath $folder -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw 'Linked review directories cannot be published.'
        }
    }
    $Revision = $selection.FullName
}
Publish-ReviewPlan (Get-ReviewPlan $Revision) $Publish.IsPresent $ExpectedHead $ExpectedHistory
