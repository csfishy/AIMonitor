namespace CodexUsageTray;

internal static class AppData
{
    private const string FolderName = "AiMonitor";
    private const string LegacyFolderName = "CodexMonitor";

    internal const string Appearance = "panel-appearance.json";
    internal const string CodexHistory = "usage-history.json";
    internal const string ClaudeHistory = "claude-usage-history.json";
    internal const string Alerts = "alerts.json";

    internal static string FilePath(string fileName) => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), FolderName, fileName);

    internal static void MigrateLegacyFiles(string? localAppData = null)
    {
        string root = localAppData ?? Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        string previous = Path.Combine(root, LegacyFolderName);
        string current = Path.Combine(root, FolderName);
        if (!Directory.Exists(previous))
        {
            return;
        }

        foreach (string fileName in new[] { Appearance, CodexHistory, ClaudeHistory, Alerts })
        {
            string source = Path.Combine(previous, fileName);
            string destination = Path.Combine(current, fileName);
            if (!File.Exists(source) || File.Exists(destination))
            {
                continue;
            }

            string temporary = destination + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                Directory.CreateDirectory(current);
                File.Copy(source, temporary);
                File.Move(temporary, destination);
            }
            catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
            {
                // Keep startup usable and retry any missing file on the next launch.
            }
            finally
            {
                try
                {
                    File.Delete(temporary);
                }
                catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
                {
                }
            }
        }
    }
}
