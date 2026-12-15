using Microsoft.Win32;
using System.Text.Json;

namespace CodexUsageTray;

internal sealed record PanelAppearance(bool Light, int Opacity, UiLanguage Language = UiLanguage.System,
    bool DesktopCompanions = true, int IdleCompanionLimit = PanelAppearance.DefaultIdleCompanions,
    bool CompanionSounds = true)
{
    internal const int Minimum = 20;
    internal const int Maximum = 100;
    internal const int Default = 75;
    internal const int MinIdleCompanions = 1;
    internal const int MaxIdleCompanions = 30;
    internal const int DefaultIdleCompanions = 10;
}

internal sealed class PanelAppearanceStore(string? file = null)
{
    private readonly string _file = file ?? AppData.FilePath(AppData.Appearance);

    internal PanelAppearance Load()
    {
        try
        {
            if (File.Exists(_file))
            {
                PanelAppearance? saved = JsonSerializer.Deserialize<PanelAppearance>(File.ReadAllText(_file));
                if (saved is not null && saved.Opacity is >= PanelAppearance.Minimum and <= PanelAppearance.Maximum
                    && Enum.IsDefined(saved.Language))
                {
                    return saved with { IdleCompanionLimit = Math.Clamp(saved.IdleCompanionLimit,
                        PanelAppearance.MinIdleCompanions, PanelAppearance.MaxIdleCompanions) };
                }
            }
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or JsonException)
        {
        }

        bool light = true;
        try
        {
            light = Registry.GetValue(
                @"HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize",
                "AppsUseLightTheme", 1) is not 0;
        }
        catch (Exception exception) when (exception is UnauthorizedAccessException or System.Security.SecurityException)
        {
        }

        return new PanelAppearance(light, PanelAppearance.Default);
    }

    internal void Save(PanelAppearance appearance)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(_file)!);
        string temporary = _file + ".tmp";
        try
        {
            File.WriteAllText(temporary, JsonSerializer.Serialize(appearance));
            File.Move(temporary, _file, overwrite: true);
        }
        finally
        {
            File.Delete(temporary);
        }
    }
}

internal sealed record PanelPalette(Color Surface, Color Field, Color Ink, Color Muted, Color Edge,
    Color Accent, Color Selected, Color Warning)
{
    internal static PanelPalette Create(bool light, bool highContrast)
    {
        if (highContrast)
        {
            return new PanelPalette(SystemColors.Window, SystemColors.Window, SystemColors.WindowText,
                SystemColors.WindowText, SystemColors.WindowText, SystemColors.Highlight,
                SystemColors.Control, SystemColors.WindowText);
        }

        return light
            ? new PanelPalette(Color.White, Color.FromArgb(244, 249, 253), Color.FromArgb(21, 37, 51),
                Color.FromArgb(68, 83, 95), Color.FromArgb(188, 198, 206), Color.FromArgb(0, 108, 190),
                Color.FromArgb(226, 240, 252), Color.FromArgb(120, 72, 0))
            : new PanelPalette(Color.FromArgb(24, 34, 38), Color.FromArgb(14, 20, 22),
                Color.FromArgb(232, 244, 248), Color.FromArgb(169, 194, 204), Color.FromArgb(67, 98, 105),
                Color.FromArgb(79, 227, 240), Color.FromArgb(33, 61, 69), Color.FromArgb(255, 197, 107));
    }
}
