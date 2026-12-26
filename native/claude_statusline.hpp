#pragma once
void refresh(int who);
// Optional source of the Claude limits: the status line of Claude Code. The user
// adds one command to Claude Code's settings. Claude Code then passes its limits
// to the script below after each reply, and AI Monitor reads only what the script
// keeps. This source needs neither the sign-in token nor the usage endpoint.
namespace statusLine {
// Kept in plain ASCII: Windows PowerShell reads other scripts in the system code
// page. It decodes the input in that code page too, so the limits are matched as
// text. A garbled folder name elsewhere in the input then does no harm.
constexpr char script[] = R"ps(# Status line command for Claude Code, written by AI Monitor.
# Claude Code passes session details on standard input. Only the usage limits
# are kept, in a file next to this one. The output shows how much is left.
$text = @($input) -join "`n"
$file = Join-Path $PSScriptRoot 'claude-statusline.json'
$last = try { [IO.File]::ReadAllText($file) } catch { '' }
$kept = @()
$left = @()
$new = $false
foreach ($name in 'five_hour', 'seven_day') {
    if ($text -match ('"' + $name + '"\s*:\s*\{[^{}]*"used_percentage"\s*:\s*([0-9.]+)[^{}]*\}')) {
        $used = [double]$Matches[1]
        $kept += $Matches[0]
        $left += ('5h ', 'Week ')[$name -eq 'seven_day'] + [math]::Max(0, [math]::Floor(100 - $used)) + '%'
        if ($used -ge 100 -and -not $last.Contains($Matches[0])) { $new = $true }
    }
}
# An idle session runs this too when its mode changes or a new conversation starts.
# It repeats the limits of its last reply, and another session may know newer ones.
# Every reply adds API time, so a known time means that there was no reply since.
$replies = @(if ($last -match '"replies":\[([0-9,]+)\]') { $Matches[1] -split ',' })
if ($text -match '"total_api_duration_ms"\s*:\s*([1-9][0-9]*)' -and $Matches[1] -notin $replies) {
    $replies = @($Matches[1]) + $replies | Select-Object -First 1000
    $new = $true
}
if ($kept) {
    if ($new) {
        $report = '{"at":' + [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() + ',"rate_limits":{' + ($kept -join ',') +
            '},"replies":[' + ($replies -join ',') + ']}'
        try { [IO.File]::WriteAllText($file, $report) } catch { }
    }
    'Left: ' + ($left -join ' | ')
}
)ps";
fs::path scriptFile() { return storage / L"claude-statusline.ps1"; }
fs::path reportFile() { return storage / L"claude-statusline.json"; }
bool install() {
    return readFile(scriptFile()) == script || saveFile(scriptFile(), script);
}
// Claude Code runs the command in Git Bash, or in PowerShell without it. This
// form works in both. Git Bash would drop backslashes from the path.
W command(const fs::path &file) {
    return L"powershell -NoProfile -ExecutionPolicy Bypass -File \"" + file.generic_wstring() + L"\"";
}
// One member of the outermost object in Claude Code's settings.json.
W setting(const fs::path &file) {
    return L"\"statusLine\": " + wide(J{{"type", "command"}, {"command", utf(command(file))}}.dump(2));
}
// Claude Code reports again after its next reply, not on a schedule. After this
// long without one, the reading is shown as a cached value with its time.
constexpr LL current = 15 * 60;
Quota quota(const J &report, LL now) {
    Quota q;
    q.at = now;
    q.error = 5;
    const LL at = val(report, "at");
    if (at <= 0 || at > now + 60)
        return q;
    const bool live = now - at <= current;
    for (int i = 0; i < 2; ++i) {
        auto &window = field(field(report, "rate_limits"), i ? "seven_day" : "five_hour");
        auto &used = field(window, "used_percentage");
        auto &v = q.period[i];
        const LL reset = val(window, "resets_at");
        // Claude Code leaves out a window that has ended or does not apply.
        if (!used.is_number() || reset <= now) {
            if (live)
                v.state = LimitState::NotReported;
            continue;
        }
        const double raw = used.get<double>();
        v = {int(floor(100 - clamp(raw, 0., 100.))), reset, live ? LimitState::Value : LimitState::Cached, at,
             LimitSource::StatusLine};
        v.roundedToZero = v.left == 0 && raw < 100.;
        if (live) {
            q.at = at;
            q.error = 0;
        }
    }
    return q;
}
Quota read(LL now) {
    auto report = loadShared(reportFile(), 64 * 1024);
    if (!report.is_object()) {
        Sleep(100); // The script may be writing it right now.
        report = loadShared(reportFile(), 64 * 1024);
    }
    return quota(report, now);
}
// True once after each new report.
bool changed() {
    static fs::file_time_type seen{};
    error_code ec;
    const auto at = fs::last_write_time(reportFile(), ec);
    if (ec || at == seen)
        return false;
    seen = at;
    return true;
}
// Explains the change and copies the setting. Pasting it is up to the user:
// AI Monitor never edits the files of Claude Code.
void setup() {
    const W title = tr(L"Read limits from the Claude Code status line", L"改讀 Claude Code 狀態列回報的額度");
    const W file = (claudeRoot / L"settings.json").wstring();
    const W text =
        tr(L"AI Monitor will use the limits that Claude Code reports. It will no longer read the Claude Code sign-in "
           L"token or query the usage endpoint.\n\n1. Select Copy setting and switch.\n2. Paste it inside the outermost "
           L"braces of this file, separated from other settings by a comma. Create the file with {} if it does not "
           L"exist.\n",
           L"AI Monitor 會改用 Claude Code 回報的額度，不再讀取 Claude Code 的登入權杖，也不再連線查詢用量。\n\n"
           L"1. 按「複製設定並啟用」。\n2. 貼到下列檔案最外層的大括號內，並用逗號和其他設定分開。"
           L"檔案不存在時，請先建立並輸入 {}。\n") +
        file +
        tr(L"\n3. Use Claude Code in a terminal. The limits appear after its next reply.\n\nRequires a Pro, Max or "
           L"Ultra subscription. Claude Desktop does not run the status line. If you already use a custom one, see the "
           L"README first. You can switch back from the same menu.",
           L"\n3. 在終端機使用 Claude Code，收到回覆後就會更新額度。\n\n需要 Pro、Max 或 Ultra 訂閱。"
           L"Claude Desktop 不會執行狀態列。如果已有自訂的狀態列，請先參考 README。之後可從同一個選單切換回來。");
    const W accept = tr(L"Copy setting and switch", L"複製設定並啟用"), cancel = tr(L"Cancel", L"取消");
    const TASKDIALOG_BUTTON buttons[] = {{101, accept.c_str()}, {IDCANCEL, cancel.c_str()}};
    TASKDIALOGCONFIG cfg{sizeof(cfg)};
    cfg.hwndParent = host;
    cfg.pszWindowTitle = L"AI Monitor";
    cfg.pszMainInstruction = title.c_str();
    cfg.pszContent = text.c_str();
    cfg.cButtons = 2;
    cfg.pButtons = buttons;
    cfg.nDefaultButton = 101;
    cfg.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
    int clicked = 0;
    if (FAILED(TaskDialogIndirect(&cfg, &clicked, nullptr, nullptr)) || clicked != 101)
        return;
    if (!install() || !copyText(setting(scriptFile()))) {
        alert(L"AI Monitor", tr(L"Could not prepare the status line setting.", L"無法準備狀態列設定，請再試一次。"));
        return;
    }
    pref.claudeStatusLine = true;
    savePrefs();
    refresh(1);
}
} // namespace statusLine
