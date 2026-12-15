namespace CodexUsageTray;

/// <summary>Exactly one sprite in the family can hold its closed-eye pose at a time.</summary>
internal sealed class HoverBlink
{
    internal bool IsClosed { get; private set; }

    internal static bool Switch(ref HoverBlink? current, HoverBlink? next)
    {
        if (current == next) return false;
        if (current != null) current.IsClosed = false;
        current = next;
        if (current != null) current.IsClosed = true;
        return true;
    }
}
