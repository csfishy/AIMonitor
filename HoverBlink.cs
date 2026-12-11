namespace CodexUsageTray;

internal sealed class HoverBlink
{
    private bool _hovered;
    private long _closedUntil, _readyAt;

    internal void SetHovered(bool hovered, long now)
    {
        if (_hovered == hovered) return;
        _hovered = hovered;
        if (!hovered) _closedUntil = 0;
        else if (now >= _readyAt)
        {
            _closedUntil = now + 160;
            _readyAt = now + 350;
        }
    }

    internal bool IsClosed(long now) => _hovered && now < _closedUntil;
}
