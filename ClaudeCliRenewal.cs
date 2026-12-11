using System.ComponentModel;
using System.Diagnostics;

namespace CodexUsageTray;

/// <summary>
/// Lets the Claude Code CLI renew its own saved sign-in, as AI Monitor already does for
/// Codex through its app-server. "/usage" in print mode is a local command: it starts the
/// CLI, which renews an expiring sign-in, and returns without calling the model, so it
/// costs no tokens. AI Monitor never writes the credentials file itself.
/// </summary>
internal static class ClaudeCliRenewal
{
    private static readonly TimeSpan Timeout = TimeSpan.FromSeconds(45);

    /// <summary>Runs the CLI once; returns whether it finished successfully.</summary>
    internal static async Task<bool> RunAsync(CancellationToken cancellationToken)
    {
        if (FindExecutable() is not string executable) return false;

        ProcessStartInfo start = new()
        {
            CreateNoWindow = true,
            UseShellExecute = false,
            RedirectStandardInput = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            // A neutral folder keeps project settings, hooks and trust prompts out of the run.
            WorkingDirectory = Path.GetTempPath(),
        };
        if (executable.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
        {
            start.FileName = executable;
        }
        else
        {
            // npm installs a claude.cmd shim, which needs the command interpreter.
            start.FileName = Path.Combine(Environment.SystemDirectory, "cmd.exe");
            start.ArgumentList.Add("/d");
            start.ArgumentList.Add("/c");
            start.ArgumentList.Add(executable);
        }
        // Without --no-session-persistence every run leaves a transcript under projects,
        // which the live activity monitor would read as a new Claude task.
        foreach (string argument in new[] { "-p", "/usage", "--output-format", "json", "--no-session-persistence" })
            start.ArgumentList.Add(argument);

        using CancellationTokenSource timeout = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        timeout.CancelAfter(Timeout);
        Process? process = null;
        try
        {
            process = Process.Start(start);
            if (process == null) return false;
            process.StandardInput.Close();
            // Drain both streams so a full pipe cannot stall the CLI.
            Task<string> output = process.StandardOutput.ReadToEndAsync(timeout.Token);
            Task<string> error = process.StandardError.ReadToEndAsync(timeout.Token);
            await process.WaitForExitAsync(timeout.Token).ConfigureAwait(false);
            await Task.WhenAll(output, error).ConfigureAwait(false);
            return process.ExitCode == 0;
        }
        catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested)
        {
            return false;
        }
        catch (Exception exception) when (exception is Win32Exception or InvalidOperationException or IOException)
        {
            return false;
        }
        finally
        {
            if (process != null)
            {
                try
                {
                    if (!process.HasExited) process.Kill(entireProcessTree: true);
                }
                catch (Exception exception) when (exception is Win32Exception or InvalidOperationException)
                {
                }
                process.Dispose();
            }
        }
    }

    /// <summary>The native installer's location first, then claude.exe or claude.cmd on PATH.</summary>
    internal static string? FindExecutable()
    {
        string native = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
            ".local", "bin", "claude.exe");
        if (File.Exists(native)) return native;

        foreach (string directory in (Environment.GetEnvironmentVariable("PATH") ?? string.Empty)
            .Split(Path.PathSeparator, StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
        {
            foreach (string name in new[] { "claude.exe", "claude.cmd" })
            {
                try
                {
                    string candidate = Path.Combine(directory.Trim('"'), name);
                    if (File.Exists(candidate)) return candidate;
                }
                catch (ArgumentException)
                {
                    // Skip malformed PATH entries.
                }
            }
        }
        return null;
    }
}
