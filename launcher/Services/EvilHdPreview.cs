// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
namespace Calypso;

/// <summary>
/// The before/after pair on the Evil HD page, made at run time from the player's own Evil HD pack (evilhd\pack, made on
/// this PC from their disc; nothing is bundled): one texture of the pack, the most detailed 128 x 128 part of it.
///   https://disc.calypso/evilhd/after.png    that part as Evil HD has it (2x or 4x: the name says how wide the original is)
///   https://disc.calypso/evilhd/before.png   the same part at the original's resolution (half: the pack's own next mip
///                                            level, a 2 x 2 average), drawn back up to the same size (bilinear)
/// The pack keeps no originals (evilhd.exe deletes them once made), so "before" is the HD texture brought down to the
/// original's size: it shows what the extra resolution adds, not the upscaler's clean-up. Thread-safe; cached until the
/// pack changes.
/// </summary>
public static class EvilHdPreview
{
    /// <summary>Textures tried first, by name in the pack: the default car's paint (the mockup showed a car).</summary>
    static readonly string[] Preferred = { "E7409F3DA4C37792_1024x1024.dds" };
    const int Size = 128;   // the HD crop, in pixels (shown about 1.7 times bigger on the page, so the difference shows)

    static readonly object gate = new();
    static (string Key, byte[] Before, byte[] After)? cache;

    /// <summary>/evilhd/before.png or /evilhd/after.png. False (404) when there is no pack or nothing in it can be read.</summary>
    public static bool TryServe(string path, out byte[] png)
    {
        png = Array.Empty<byte>();
        bool before = path.Equals("/evilhd/before.png", StringComparison.OrdinalIgnoreCase);
        if (!before && !path.Equals("/evilhd/after.png", StringComparison.OrdinalIgnoreCase)) return false;
        var pair = Get();
        if (pair == null) return false;
        png = before ? pair.Value.Before : pair.Value.After;
        return true;
    }

    static (string Key, byte[] Before, byte[] After)? Get()
    {
        var pack = Paths.EvilHdPack;
        if (!Directory.Exists(pack)) return null;
        string? file = null;
        foreach (var p in Preferred)
            if (File.Exists(Path.Combine(pack, p))) { file = Path.Combine(pack, p); break; }
        if (file == null)
        {
            // the biggest texture (the most to look at), by name for the same pick every time
            try
            {
                file = new DirectoryInfo(pack).EnumerateFiles("*.dds").OrderByDescending(f => f.Length).ThenBy(f => f.Name, StringComparer.Ordinal)
                                              .FirstOrDefault(IsColour)?.FullName;
            }
            catch (Exception) { }
        }
        if (file == null) return null;
        string key;
        try { key = file + "|" + File.GetLastWriteTimeUtc(file).Ticks; } catch (Exception) { return null; }
        lock (gate)
        {
            if (cache is { } c && c.Key == key) return c;
            try
            {
                var (w, h, rgba) = Dds.Decode(File.ReadAllBytes(file));
                cache = Make(key, w, h, rgba, int.TryParse(Path.GetFileName(file).Split('_', 'x')[1], out var was) && was > 0 && w > was ? w / was : 2);
                Log.Write("Evil HD preview: " + Path.GetFileName(file));
                return cache;
            }
            catch (Exception e)
            {
                Log.Write("Evil HD preview (" + Path.GetFileName(file) + "): " + e.Message);
                return null;
            }
        }
    }

    /// <summary>Not a normal map (BC5).</summary>
    static bool IsColour(FileInfo f)
    {
        using var s = f.OpenRead(); var h = new byte[132];
        return s.ReadAtLeast(h, 132, false) == 132 && BitConverter.ToUInt32(h, 128) != 83;
    }

    static (string, byte[], byte[]) Make(string key, int w, int h, byte[] rgba, int k)
    {
        for (int i = 3; i < rgba.Length; i += 4) rgba[i] = 255;   // (the alpha of a game texture is data, not see-through)
        int cw = Math.Min(Size, w) / k * k, ch = Math.Min(Size, h) / k * k;
        var (x0, y0) = Busiest(w, h, rgba, cw, ch);

        var after = new byte[cw * ch * 4];
        for (int y = 0; y < ch; y++) Buffer.BlockCopy(rgba, ((y0 + y) * w + x0) * 4, after, y * cw * 4, cw * 4);

        // the original's size: k x k average (as the pack's own smaller level), then back up with bilinear filtering
        int sw = cw / k, sh = ch / k;
        var small = new byte[sw * sh * 4];
        for (int y = 0; y < sh; y++)
            for (int x = 0; x < sw; x++)
                for (int c = 0; c < 4; c++)
                {
                    int sum = k * k / 2;
                    for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) sum += after[((k * y + j) * cw + k * x + i) * 4 + c];
                    small[(y * sw + x) * 4 + c] = (byte)(sum / (k * k));
                }
        var before = new byte[cw * ch * 4];
        for (int y = 0; y < ch; y++)
        {
            double fy = Math.Clamp((y + 0.5) / k - 0.5, 0, sh - 1);
            int ya = (int)fy, yb = Math.Min(ya + 1, sh - 1); double ty = fy - ya;
            for (int x = 0; x < cw; x++)
            {
                double fx = Math.Clamp((x + 0.5) / k - 0.5, 0, sw - 1);
                int xa = (int)fx, xb = Math.Min(xa + 1, sw - 1); double tx = fx - xa;
                for (int c = 0; c < 4; c++)
                {
                    double top = small[(ya * sw + xa) * 4 + c] * (1 - tx) + small[(ya * sw + xb) * 4 + c] * tx;
                    double bot = small[(yb * sw + xa) * 4 + c] * (1 - tx) + small[(yb * sw + xb) * 4 + c] * tx;
                    before[(y * cw + x) * 4 + c] = (byte)Math.Clamp((int)Math.Round(top * (1 - ty) + bot * ty), 0, 255);
                }
            }
        }
        return (key, Png.Encode(cw, ch, before), Png.Encode(cw, ch, after));
    }

    /// <summary>The cw x ch window with the most fine detail (summed brightness differences), on a 16-pixel grid.</summary>
    static (int, int) Busiest(int w, int h, byte[] rgba, int cw, int ch)
    {
        const int cell = 16;
        int gw = w / cell, gh = h / cell;
        if (gw == 0 || gh == 0) return (0, 0);
        var energy = new double[gw * gh];
        for (int y = 0; y < gh * cell - 1; y++)
            for (int x = 0; x < gw * cell - 1; x++)
            {
                int o = (y * w + x) * 4;
                int l = Luma(rgba, o), r = Luma(rgba, o + 4), d = Luma(rgba, o + w * 4);
                energy[(y / cell) * gw + x / cell] += Math.Abs(l - r) + Math.Abs(l - d);
            }
        int nx = Math.Max(1, cw / cell), ny = Math.Max(1, ch / cell);
        double best = -1; int bx = 0, by = 0;
        for (int gy = 0; gy + ny <= gh; gy++)
            for (int gx = 0; gx + nx <= gw; gx++)
            {
                double sum = 0;
                for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) sum += energy[(gy + j) * gw + gx + i];
                if (sum > best) { best = sum; bx = gx; by = gy; }
            }
        return (Math.Min(bx * cell, w - cw), Math.Min(by * cell, h - ch));
    }

    static int Luma(byte[] p, int o) => (p[o] * 54 + p[o + 1] * 183 + p[o + 2] * 19) >> 8;
}
