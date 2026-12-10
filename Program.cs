namespace CodexUsageTray;

internal static class Program
{
    private const string MutexName = "Local\\CodexMonitor.SingleInstance";

    /// <summary>
    /// Starts the tray application or runs its package-free self-tests.
    /// </summary>
    /// <param name="args">Command-line arguments.</param>
    /// <returns>The process exit code.</returns>
    [STAThread]
    private static int Main(string[] args)
    {
        ApplicationConfiguration.Initialize();
        bool liveTest = args.Contains("--live-test", StringComparer.OrdinalIgnoreCase);
        if (liveTest || args.Contains("--self-test", StringComparer.OrdinalIgnoreCase))
        {
            return SelfTests.RunAsync(liveTest).GetAwaiter().GetResult();
        }

        using Mutex mutex = new(true, MutexName, out bool createdNew);
        if (!createdNew)
        {
            return 0;
        }

        AppData.MigrateLegacyFiles();
        Application.Run(new TrayApplicationContext());
        GC.KeepAlive(mutex);
        return 0;
    }
}
