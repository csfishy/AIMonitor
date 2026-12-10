using System.Runtime.InteropServices;

namespace CodexUsageTray;

internal static class CodexDesktopInstallation
{
    private const string PackageFamily = "OpenAI.Codex_2p2nqsd0c76g0";
    private const int InsufficientBuffer = 122;

    internal static string? FindCli()
    {
        uint count = 0;
        uint length = 0;
        if (GetPackagesByPackageFamily(PackageFamily, ref count, IntPtr.Zero, ref length, IntPtr.Zero)
            != InsufficientBuffer)
        {
            return null;
        }

        IntPtr names = Marshal.AllocHGlobal(checked((int)count * IntPtr.Size));
        IntPtr buffer = Marshal.AllocHGlobal(checked((int)length * sizeof(char)));
        try
        {
            if (GetPackagesByPackageFamily(PackageFamily, ref count, names, ref length, buffer) != 0)
            {
                return null;
            }

            for (int index = 0; index < count; index++)
            {
                string? fullName = Marshal.PtrToStringUni(Marshal.ReadIntPtr(names, index * IntPtr.Size));
                if (fullName is not null && FindCliInPackage(fullName) is string cli)
                {
                    return cli;
                }
            }

            return null;
        }
        finally
        {
            Marshal.FreeHGlobal(buffer);
            Marshal.FreeHGlobal(names);
        }
    }

    private static string? FindCliInPackage(string fullName)
    {
        uint length = 0;
        if (GetPackagePathByFullName(fullName, ref length, null) != InsufficientBuffer)
        {
            return null;
        }

        char[] path = new char[length];
        if (GetPackagePathByFullName(fullName, ref length, path) != 0 || length <= 1)
        {
            return null;
        }

        string cli = Path.Combine(new string(path, 0, (int)length - 1), "app", "resources", "codex.exe");
        return File.Exists(cli) ? cli : null;
    }

    [DllImport("kernel32.dll", ExactSpelling = true, CharSet = CharSet.Unicode)]
    private static extern int GetPackagesByPackageFamily(string family, ref uint count,
        IntPtr names, ref uint length, IntPtr buffer);

    [DllImport("kernel32.dll", ExactSpelling = true, CharSet = CharSet.Unicode)]
    private static extern int GetPackagePathByFullName(string fullName, ref uint length, [Out] char[]? path);
}
