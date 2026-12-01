using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;

public static class NppAiToolbarIconGenerator
{
    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool DestroyIcon(IntPtr hIcon);

    private static Color C(int r, int g, int b)
    {
        return Color.FromArgb(255, r, g, b);
    }

    private static void DrawArtwork(Graphics g, bool dark, float scale, bool antialias)
    {
        g.SmoothingMode = antialias ? SmoothingMode.AntiAlias : SmoothingMode.None;
        g.PixelOffsetMode = antialias ? PixelOffsetMode.HighQuality : PixelOffsetMode.Half;
        g.ScaleTransform(scale, scale);

        Color outline = dark ? C(220, 231, 238) : C(76, 96, 112);
        Color paper = dark ? C(39, 54, 66) : C(249, 252, 254);
        Color fold = dark ? C(65, 85, 100) : C(222, 233, 240);
        Color text = dark ? C(191, 208, 218) : C(88, 109, 126);
        Color accent = dark ? C(91, 207, 222) : C(0, 132, 181);

        using (GraphicsPath page = new GraphicsPath())
        {
            PointF[] points = new PointF[] {
                new PointF(2.0f, 1.0f),
                new PointF(8.5f, 1.0f),
                new PointF(11.5f, 4.0f),
                new PointF(11.5f, 14.0f),
                new PointF(2.0f, 14.0f)
            };
            page.AddPolygon(points);
            using (SolidBrush paperBrush = new SolidBrush(paper))
                g.FillPath(paperBrush, page);
            using (Pen outlinePen = new Pen(outline, 1.0f))
                g.DrawPath(outlinePen, page);
        }

        using (SolidBrush foldBrush = new SolidBrush(fold))
        {
            PointF[] foldPoints = new PointF[] {
                new PointF(8.5f, 1.4f),
                new PointF(8.5f, 4.0f),
                new PointF(11.1f, 4.0f)
            };
            g.FillPolygon(foldBrush, foldPoints);
        }
        using (Pen outlinePen = new Pen(outline, 0.9f))
        {
            g.DrawLine(outlinePen, 8.5f, 1.4f, 8.5f, 4.0f);
            g.DrawLine(outlinePen, 8.5f, 4.0f, 11.1f, 4.0f);
        }

        using (Pen textPen = new Pen(text, 0.9f))
        {
            g.DrawLine(textPen, 4.0f, 6.5f, 9.2f, 6.5f);
            g.DrawLine(textPen, 4.0f, 8.5f, 8.7f, 8.5f);
            g.DrawLine(textPen, 4.0f, 10.5f, 7.3f, 10.5f);
        }

        using (Pen linkPen = new Pen(accent, 1.65f))
        {
            linkPen.StartCap = LineCap.Round;
            linkPen.EndCap = LineCap.Round;
            linkPen.LineJoin = LineJoin.Round;
            g.DrawLine(linkPen, 8.6f, 12.0f, 14.2f, 6.2f);
            g.DrawLine(linkPen, 10.3f, 6.2f, 14.2f, 6.2f);
            g.DrawLine(linkPen, 14.2f, 6.2f, 14.2f, 10.1f);
        }
    }

    public static void Generate(string outputDirectory)
    {
        Directory.CreateDirectory(outputDirectory);

        using (Bitmap bmp = new Bitmap(16, 16, PixelFormat.Format24bppRgb))
        {
            using (Graphics g = Graphics.FromImage(bmp))
            {
                g.Clear(Color.Magenta);
                DrawArtwork(g, false, 1.0f, false);
            }
            bmp.Save(Path.Combine(outputDirectory, "NppAIAssistantToolbar.bmp"), ImageFormat.Bmp);
        }

        GenerateIcon(outputDirectory, "NppAIAssistantToolbar.ico", false);
        GenerateIcon(outputDirectory, "NppAIAssistantToolbarDark.ico", true);
    }

    private static void GenerateIcon(string outputDirectory, string fileName, bool dark)
    {
        using (Bitmap large = new Bitmap(64, 64, PixelFormat.Format32bppArgb))
        {
            using (Graphics g = Graphics.FromImage(large))
            {
                g.Clear(Color.Transparent);
                DrawArtwork(g, dark, 4.0f, true);
            }

            using (Bitmap small = new Bitmap(16, 16, PixelFormat.Format32bppArgb))
            {
                using (Graphics g = Graphics.FromImage(small))
                {
                    g.Clear(Color.Transparent);
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.SmoothingMode = SmoothingMode.HighQuality;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    g.DrawImage(large, new Rectangle(0, 0, 16, 16),
                        new Rectangle(0, 0, 64, 64), GraphicsUnit.Pixel);
                }

                IntPtr hIcon = small.GetHicon();
                try
                {
                    using (Icon icon = Icon.FromHandle(hIcon))
                    using (FileStream stream = new FileStream(
                        Path.Combine(outputDirectory, fileName), FileMode.Create, FileAccess.Write))
                    {
                        icon.Save(stream);
                    }
                }
                finally
                {
                    DestroyIcon(hIcon);
                }
            }
        }
    }
}