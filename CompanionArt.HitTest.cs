using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using Point = System.Windows.Point;

namespace CodexUsageTray;

internal sealed partial class CompanionArt
{
    private readonly Dictionary<BitmapSource, BitmapSource> _hitSources = [];
    private readonly byte[] _hitPixel = new byte[4];

    // Read the actual painted frame so mirrors, animated poses, mini helpers and
    // overlapping sprites all use the same placement as the image on screen.
    internal Rect? SpriteAt(Drawing drawing, Point pointer)
    {
        if (drawing is DrawingGroup group)
        {
            var transform = group.Transform;
            if (transform != null)
            {
                if (transform.Inverse is not { } inverse) return null;
                pointer = inverse.Transform(pointer);
            }
            if (group.Opacity <= 0 || group.ClipGeometry?.FillContains(pointer) == false) return null;
            for (int i = group.Children.Count - 1; i >= 0; i--)
            {
                if (SpriteAt(group.Children[i], pointer) is Rect hit)
                    return transform?.TransformBounds(hit) ?? hit;
            }
            return null;
        }
        if (drawing is not ImageDrawing { ImageSource: BitmapSource image, Rect: var rect }
            || rect.Width <= 0 || rect.Height <= 0 || !rect.Contains(pointer)) return null;
        if (!_hitSources.TryGetValue(image, out var source))
        {
            if (!_frames.Contains(image) && !_workFrames.Contains(image) && !_hobbyFrames.Contains(image)) return null;
            source = new FormatConvertedBitmap(image, PixelFormats.Bgra32, null, 0);
            source.Freeze();
            _hitSources.Add(image, source);
        }
        int x = Math.Min(source.PixelWidth - 1, (int)((pointer.X - rect.X) / rect.Width * source.PixelWidth));
        int y = Math.Min(source.PixelHeight - 1, (int)((pointer.Y - rect.Y) / rect.Height * source.PixelHeight));
        source.CopyPixels(new Int32Rect(x, y, 1, 1), _hitPixel, 4, 0);
        return _hitPixel[3] >= 48 ? rect : null;
    }
}
