param(
    [string]$Source = (Join-Path $PSScriptRoot 'photo slideshow'),
    [string]$Destination = (Join-Path $PSScriptRoot 'data')
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

if (-not ('SlideshowConverter' -as [type])) {
    Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Drawing2D;

public static class SlideshowConverter {
    const int Width = 800, Height = 480;

    public static byte[] Convert(string path) {
        using (var source = Image.FromFile(path))
        using (var resized = new Bitmap(Width, Height)) {
            if (Array.IndexOf(source.PropertyIdList, 0x112) >= 0) {
                var orientation = source.GetPropertyItem(0x112).Value;
                if (orientation.Length != 0) {
                    var rotations = new[] { RotateFlipType.RotateNoneFlipNone, RotateFlipType.RotateNoneFlipX,
                        RotateFlipType.Rotate180FlipNone, RotateFlipType.Rotate180FlipX,
                        RotateFlipType.Rotate90FlipX, RotateFlipType.Rotate90FlipNone,
                        RotateFlipType.Rotate270FlipX, RotateFlipType.Rotate270FlipNone };
                    var value = orientation[0];
                    if (value >= 1 && value <= rotations.Length) source.RotateFlip(rotations[value - 1]);
                }
            }

            using (var g = Graphics.FromImage(resized)) {
                g.Clear(Color.White);
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                float scale = Math.Min((float)Width / source.Width, (float)Height / source.Height);
                float w = (float)Math.Round(source.Width * scale), h = (float)Math.Round(source.Height * scale);
                g.DrawImage(source, (Width - w) / 2, (Height - h) / 2, w, h);
            }

            byte[] output = new byte[Width * Height / 8];
            float[] current = new float[Width + 2], next = new float[Width + 2];
            for (int y = 0; y < Height; y++) {
                for (int x = 0; x < Width; x++) {
                    Color c = resized.GetPixel(x, y);
                    int p = x + 1;
                    float lum = Math.Max(0f, Math.Min(255f,
                        0.2126f * c.R + 0.7152f * c.G + 0.0722f * c.B + current[p]));
                    bool white = lum >= 128f;
                    if (white) output[(y * Width + x) / 8] |= (byte)(0x80 >> (x & 7));
                    float delta = (lum - (white ? 255f : 0f)) / 16f;
                    current[p + 1] += delta * 7;
                    next[p - 1] += delta * 3;
                    next[p] += delta * 5;
                    next[p + 1] += delta;
                }
                var swap = current;
                current = next;
                next = swap;
                Array.Clear(next, 0, next.Length);
            }
            return output;
        }
    }
}
'@
}

$photos = @(Get-ChildItem -LiteralPath $Source -File | Where-Object { $_.Extension -in '.jpg', '.jpeg', '.png' } | Sort-Object Name)
if ($photos.Count -lt 1 -or $photos.Count -gt 6) {
    throw 'Use 1-6 JPEG or PNG photos for the existing SPIFFS partition.'
}

$slides = @(foreach ($photo in $photos) { ,([SlideshowConverter]::Convert($photo.FullName)) })
$destinationPath = [IO.Path]::GetFullPath($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination))
[IO.Directory]::CreateDirectory($destinationPath) | Out-Null
for ($i = 0; $i -lt 6; $i++) {
    $path = Join-Path $destinationPath ('slide{0:D2}.bin' -f ($i + 1))
    if ($i -lt $photos.Count) {
        [IO.File]::WriteAllBytes($path, $slides[$i])
    } elseif (Test-Path -LiteralPath $path -PathType Leaf) {
        Remove-Item -LiteralPath $path
    }
}
Write-Output "Prepared $($photos.Count) slideshow files in $destinationPath."
