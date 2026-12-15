using System.Buffers;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

namespace CodexUsageTray;

internal static class LayeredPanel
{
    internal static bool Present(IntPtr window, Bitmap frame)
    {
        IntPtr dc = CreateCompatibleDC(IntPtr.Zero);
        if (dc == IntPtr.Zero)
        {
            return false;
        }

        try
        {
            BitmapHeader header = new()
            {
                Size = (uint)Marshal.SizeOf<BitmapHeader>(), Width = frame.Width, Height = -frame.Height,
                Planes = 1, BitCount = 32,
            };
            IntPtr dib = CreateDIBSection(dc, ref header, 0, out IntPtr pixels, IntPtr.Zero, 0);
            if (dib == IntPtr.Zero)
            {
                return false;
            }

            IntPtr previous = SelectObject(dc, dib);
            try
            {
                CopyPixels(frame, pixels);
                NativePoint source = default;
                NativeSize size = new(frame.Width, frame.Height);
                Blend blend = new() { ConstantAlpha = 255, AlphaFormat = 1 };
                return UpdateLayeredWindow(window, IntPtr.Zero, IntPtr.Zero, ref size,
                    dc, ref source, 0, ref blend, 2);
            }
            finally
            {
                SelectObject(dc, previous);
                DeleteObject(dib);
            }
        }
        finally
        {
            DeleteDC(dc);
        }
    }

    private static void CopyPixels(Bitmap frame, IntPtr target)
    {
        BitmapData data = frame.LockBits(new Rectangle(Point.Empty, frame.Size), ImageLockMode.ReadOnly,
            PixelFormat.Format32bppPArgb);
        int rowBytes = frame.Width * 4;
        int bytes = rowBytes * frame.Height;
        byte[] buffer = ArrayPool<byte>.Shared.Rent(bytes);
        try
        {
            if (data.Stride == rowBytes)
            {
                Marshal.Copy(data.Scan0, buffer, 0, bytes);
                Marshal.Copy(buffer, 0, target, bytes);
            }
            else
            {
                for (int row = 0; row < frame.Height; row++)
                {
                    Marshal.Copy(IntPtr.Add(data.Scan0, row * data.Stride), buffer, 0, rowBytes);
                    Marshal.Copy(buffer, 0, IntPtr.Add(target, row * rowBytes), rowBytes);
                }
            }
        }
        finally
        {
            ArrayPool<byte>.Shared.Return(buffer);
            frame.UnlockBits(data);
        }
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct BitmapHeader
    {
        internal uint Size;
        internal int Width, Height;
        internal ushort Planes, BitCount;
        internal uint Compression, ImageSize;
        internal int PixelsX, PixelsY;
        internal uint ColorsUsed, ColorsImportant;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct NativePoint { internal int X, Y; }

    [StructLayout(LayoutKind.Sequential)]
    private struct NativeSize(int width, int height) { internal int Width = width, Height = height; }

    [StructLayout(LayoutKind.Sequential)]
    private struct Blend { internal byte Operation, Flags, ConstantAlpha, AlphaFormat; }

    [DllImport("gdi32.dll")]
    private static extern IntPtr CreateCompatibleDC(IntPtr dc);

    [DllImport("gdi32.dll")]
    private static extern IntPtr CreateDIBSection(IntPtr dc, ref BitmapHeader header, uint usage,
        out IntPtr pixels, IntPtr section, uint offset);

    [DllImport("gdi32.dll")]
    private static extern IntPtr SelectObject(IntPtr dc, IntPtr obj);

    [DllImport("gdi32.dll")]
    private static extern bool DeleteObject(IntPtr obj);

    [DllImport("gdi32.dll")]
    private static extern bool DeleteDC(IntPtr dc);

    [DllImport("user32.dll")]
    private static extern bool UpdateLayeredWindow(IntPtr window, IntPtr destination, IntPtr position,
        ref NativeSize size, IntPtr source, ref NativePoint sourcePoint, uint key, ref Blend blend, uint flags);
}
