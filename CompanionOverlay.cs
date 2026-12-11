using System.Runtime.InteropServices;
using System.Windows.Interop;
using System.Windows.Media;
using Wpf = System.Windows;
using Input = System.Windows.Input;

namespace CodexUsageTray;

/// <summary>A small non-activating window. Only opaque pixels of a landed companion accept input.</summary>
internal sealed class CompanionOverlay : Wpf.Window
{
    private readonly Scene _scene;
    private readonly bool _passThrough;
    private nint _handle;
    private Point? _pressed;
    private bool _dragging;

    internal Action<Point>? Dragged { get; set; }
    internal Action? Dropped { get; set; }
    internal Action? Clicked { get; set; }
    internal Func<Drawing, Wpf.Point, Wpf.Rect?>? SpriteAt { get; init; }
    internal Action<Wpf.Rect?>? SpriteHovered { get; init; }
    internal bool Held => _pressed.HasValue;

    internal CompanionOverlay(int width, int height, Action<DrawingContext> draw, bool passThrough = false)
    {
        _scene = new Scene(width, height, draw);
        _passThrough = passThrough;
        WindowStyle = Wpf.WindowStyle.None;
        ResizeMode = Wpf.ResizeMode.NoResize;
        AllowsTransparency = true;
        Background = System.Windows.Media.Brushes.Transparent;
        ShowInTaskbar = false;
        ShowActivated = false;
        Focusable = false;
        Topmost = true;
        Width = width;
        Height = height;
        Content = _scene;
        RenderOptions.SetBitmapScalingMode(_scene, BitmapScalingMode.Linear);
    }

    protected override void OnSourceInitialized(EventArgs e)
    {
        base.OnSourceInitialized(e);
        _handle = new WindowInteropHelper(this).Handle;
        const int exStyle = -20, toolWindow = 0x80, noActivate = 0x08000000, transparent = 0x20;
        int style = GetWindowLongW(_handle, exStyle) | toolWindow | noActivate;
        SetWindowLongW(_handle, exStyle, _passThrough ? style | transparent : style);
        HwndSource.FromHwnd(_handle)?.AddHook(KeepFocus);
    }

    private static nint KeepFocus(nint window, int message, nint wParam, nint lParam, ref bool handled)
    {
        if (message != 0x21) return 0; // WM_MOUSEACTIVATE
        handled = true;
        return 3; // MA_NOACTIVATE
    }

    internal void Present(Rectangle bounds, bool raise = false)
    {
        if (_handle == 0) new WindowInteropHelper(this).EnsureHandle();
        const int noActivate = 0x10, noZOrder = 0x4;
        SetWindowPos(_handle, 0, bounds.Left, bounds.Top, bounds.Width, bounds.Height, noActivate | noZOrder);
        _scene.InvalidateVisual();
        if (!IsVisible) Show();
        if (raise) Raise();
    }

    internal void Raise()
    {
        const int noActivateNoMoveNoSize = 0x10 | 0x2 | 0x1;
        if (IsVisible) SetWindowPos(_handle, -1, 0, 0, 0, 0, noActivateNoMoveNoSize);
    }

    internal void Redraw() => _scene.InvalidateVisual();

    protected override void OnMouseLeftButtonDown(Input.MouseButtonEventArgs e)
    {
        SpriteHovered?.Invoke(null);
        _pressed = CursorPosition();
        CaptureMouse();
        _dragging = false;
        e.Handled = true;
    }

    protected override void OnMouseMove(Input.MouseEventArgs e)
    {
        if (_pressed is not Point previous || !IsMouseCaptured)
        {
            UpdateHover(e);
            return;
        }
        Point current = CursorPosition();
        Point delta = new(current.X - previous.X, current.Y - previous.Y);
        if (!_dragging && Math.Abs(delta.X) + Math.Abs(delta.Y) < 5) return;
        _dragging = true;
        _pressed = current;
        Dragged?.Invoke(delta);
    }

    protected override void OnLostMouseCapture(Input.MouseEventArgs e)
    {
        _pressed = null;
        base.OnLostMouseCapture(e);
    }

    protected override void OnMouseLeave(Input.MouseEventArgs e)
    {
        SpriteHovered?.Invoke(null);
        if (!IsMouseCaptured) _pressed = null;
        base.OnMouseLeave(e);
    }

    protected override void OnMouseEnter(Input.MouseEventArgs e)
    {
        base.OnMouseEnter(e);
        if (!Held) UpdateHover(e);
    }

    private void UpdateHover(Input.MouseEventArgs e)
    {
        if (SpriteAt == null || SpriteHovered == null || _scene.ActualWidth <= 0 || _scene.ActualHeight <= 0) return;
        var drawing = VisualTreeHelper.GetDrawing(_scene);
        var hit = drawing == null ? null : SpriteAt(drawing, e.GetPosition(_scene));
        if (hit is Wpf.Rect bounds)
        {
            bounds.Scale(_scene.LogicalWidth / _scene.ActualWidth, _scene.LogicalHeight / _scene.ActualHeight);
            hit = bounds;
        }
        SpriteHovered(hit);
    }

    protected override void OnMouseLeftButtonUp(Input.MouseButtonEventArgs e)
    {
        if (!_pressed.HasValue) return;
        _pressed = null;
        if (IsMouseCaptured) ReleaseMouseCapture();
        if (_dragging) Dropped?.Invoke();
        else Clicked?.Invoke();
        e.Handled = true;
    }

    private static Point CursorPosition() => System.Windows.Forms.Cursor.Position;

    private sealed class Scene(int width, int height, Action<DrawingContext> draw) : Wpf.FrameworkElement
    {
        internal int LogicalWidth => width;
        internal int LogicalHeight => height;
        protected override void OnRender(DrawingContext drawingContext)
        {
            drawingContext.PushTransform(new ScaleTransform(ActualWidth / width, ActualHeight / height));
            draw(drawingContext);
            drawingContext.Pop();
        }
    }

    [DllImport("user32.dll", ExactSpelling = true)]
    private static extern int GetWindowLongW(nint window, int index);

    [DllImport("user32.dll", ExactSpelling = true)]
    private static extern int SetWindowLongW(nint window, int index, int value);

    [DllImport("user32.dll")]
    private static extern bool SetWindowPos(nint window, nint insertAfter, int x, int y, int cx, int cy, int flags);
}
