using System.Runtime.InteropServices;

namespace CodexUsageTray;

internal static class TrayIconRenderer
{
    private const int IconSize = 32;
    private static readonly Color CodexColor = Color.FromArgb(66, 216, 184);
    private static readonly Color ClaudeColor = Color.FromArgb(250, 157, 107);

    internal static Icon Render(LimitReading codex, LimitReading claude)
    {
        using Bitmap bitmap = DrawBars(codex, claude);
        IntPtr handle = bitmap.GetHicon();
        try
        {
            using Icon temporary = Icon.FromHandle(handle);
            return (Icon)temporary.Clone();
        }
        finally
        {
            DestroyIcon(handle);
        }
    }

    internal static Bitmap DrawBars(LimitReading codex, LimitReading claude)
    {
        Bitmap bitmap = new(IconSize, IconSize);
        using Graphics graphics = Graphics.FromImage(bitmap);
        DrawBar(graphics, top: 4, codex, CodexColor);
        DrawBar(graphics, top: 18, claude, ClaudeColor);
        return bitmap;
    }

    private static void DrawBar(Graphics graphics, int top, LimitReading reading, Color color)
    {
        const int barWidth = 24;
        const int barStart = 4;
        using SolidBrush outline = new(Color.FromArgb(135, 143, 158));
        using SolidBrush track = new(Color.FromArgb(42, 49, 62));
        graphics.FillRectangle(outline, 2, top, 28, 10);
        graphics.FillRectangle(track, barStart, top + 2, barWidth, 6);
        if (reading.State == LimitState.Available && reading.RemainingPercent is int remaining)
        {
            int width = remaining > 0 ? Math.Max(2, (barWidth * Math.Clamp(remaining, 0, 100) + 50) / 100) : 0;
            using SolidBrush fill = new(color);
            graphics.FillRectangle(fill, barStart, top + 2, width, 6);
            return;
        }

        using SolidBrush unavailable = new(Color.FromArgb(140, 150, 164));
        for (int left = 6; left <= 22; left += 8)
        {
            graphics.FillRectangle(unavailable, left, top + 4, 4, 2);
        }
    }

    /// <summary>
    /// Releases a native icon handle created from a bitmap.
    /// </summary>
    /// <param name="handle">The native icon handle.</param>
    /// <returns><see langword="true"/> when the handle was released.</returns>
    [DllImport("user32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool DestroyIcon(IntPtr handle);
}
