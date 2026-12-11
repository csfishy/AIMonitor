using System.Globalization;

namespace CodexUsageTray;

internal enum UiLanguage { System, English, TraditionalChinese }

internal readonly record struct UiText(UiLanguage Language)
{
    internal bool Chinese => Language == UiLanguage.TraditionalChinese
        || Language == UiLanguage.System && CultureInfo.CurrentUICulture.Name is "zh-TW" or "zh-Hant" or "zh-HK" or "zh-MO";

    internal string Pick(string english, string chinese) => Chinese ? chinese : english;

    internal string QuotaError(string error)
    {
        if (!Chinese) return error;
        const string retryAfter = "Claude is rate-limiting quota checks. Retry after ";
        const string httpFailure = "Claude quota request failed (HTTP ";
        if (error.StartsWith(retryAfter, StringComparison.Ordinal))
        {
            return $"Claude 暫時限制查詢額度，請在 {error[retryAfter.Length..].TrimEnd('.')} 後重試。";
        }

        if (error.StartsWith(httpFailure, StringComparison.Ordinal))
        {
            return $"無法取得 Claude 額度（HTTP {error[httpFailure.Length..].TrimEnd(')', '.')}）。";
        }

        return error switch
        {
            "Sign in again in Claude Code, then refresh." => "請在 Claude Code 重新登入，再更新額度。",
            ClaudeUsageReader.ExpiredMessage => "授權已到期，請開啟 Claude Code 更新授權，再按「重試」。",
            ClaudeDesktopUsageReader.FallbackMessage => "取自 Claude 桌面版。開啟 Claude Code 可更新完整額度。",
            "Sign in to Claude Code to show Claude quota." => "請先登入 Claude Code，即可查看 Claude 額度。",
            "Claude Code sign-in could not be read. Try refreshing." => "無法讀取 Claude Code 的登入資訊，請重試。",
            "Claude did not report subscription quota." => "Claude 未提供訂閱額度資訊。",
            "Claude quota request timed out." => "Claude 額度查詢逾時，請稍後重試。",
            "Claude quota could not be read. Try refreshing later." => "無法讀取 Claude 額度，請稍後重試。",
            "Codex usage request timed out. Check that the Codex CLI is installed and signed in." =>
                "Codex 額度查詢逾時。請確認已安裝並登入 Codex CLI。",
            "Could not start Codex. Open Codex Desktop or check your Codex CLI installation, then refresh." or
            "Could not start the Codex CLI." or
            "Codex executable was not found. Open Codex Desktop or install the Codex CLI, then refresh." =>
                "無法啟動 Codex。請開啟 ChatGPT 桌面版或確認已安裝 Codex CLI，再重試。",
            "Codex closed before returning usage. Ensure it is installed and signed in with 'codex login'." =>
                "Codex 在回傳額度前已關閉。請確認已安裝 Codex，並以 codex login 登入。",
            "Could not communicate with Codex. Restart the Codex CLI and try again." =>
                "無法連線至 Codex。請重新啟動 Codex CLI 再重試。",
            "Codex returned invalid protocol data. Update the Codex CLI and try again." or
            "Codex returned an unsupported usage response. Update AI Monitor or the Codex CLI." =>
                "無法辨識 Codex 回傳的額度資料。請更新 AI Monitor 或 Codex CLI。",
            "Codex did not return a general usage bucket." => "Codex 未提供一般訂閱額度資訊。",
            _ when error.StartsWith("Codex could not return usage:", StringComparison.Ordinal) =>
                "Codex 無法回傳額度。請確認已使用 ChatGPT 帳號登入，再重試。",
            _ => "無法讀取額度。請確認登入及網路連線後再試一次。",
        };
    }
}
