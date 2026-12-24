using System.Buffers.Binary;
using System.Globalization;
using System.IO.Compression;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>
/// Mods: the folders in Root\mods (mods\README.txt says what goes into one). A .zip put there is unpacked into a folder of
/// its own when the page looks. Which ones are on is kept in mods\mods.txt, one name a line, the first wins; turning one on puts it
/// first. The game gets them as TM_MODS (twistedmetal\src\tm_mods.cpp).
/// </summary>
public static class Mods
{
    /// <summary>One mod. While one is on there is no online play.</summary>
    public sealed record Mod(string Id, string Name, string Author, string Version, string Text, int Files, int Textures, bool Balance, bool On, string? Picture);

    const long MaxUnpacked = 20L << 30; const int MaxEntries = 100_000;
    static readonly object gate = new();
    static readonly Regex TextureName = new("^[0-9A-Fa-f]{16}_[0-9]{1,5}x[0-9]{1,5}$", RegexOptions.CultureInvariant);

    public static string Dir => Path.Combine(Paths.Root, "mods");
    static string OnFile => Path.Combine(Dir, "mods.txt");

    /// <summary>The files in the folder that are of no use as they are, one line for each, from the last look.</summary>
    public static IReadOnlyList<string> Problems { get; private set; } = Array.Empty<string>();

    static List<string> OnNames()
    {
        try { return File.Exists(OnFile) ? File.ReadAllLines(OnFile).Select(l => l.Trim()).Where(l => l.Length > 0 && l[0] != '#').Distinct(StringComparer.OrdinalIgnoreCase).ToList() : new(); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return new(); }
    }

    static IEnumerable<string> Folders() => Directory.Exists(Dir)
        ? Directory.GetDirectories(Dir).Where(d => Path.GetFileName(d) is { Length: > 0 } n && n[0] != '_' && n[0] != '.' && !n.Contains('|')).OrderBy(d => d, StringComparer.OrdinalIgnoreCase)
        : Array.Empty<string>();

    /// <summary>Every mod in the folder, by name: the list stays as it is when one is turned on. (Which one wins stands in mods.txt.)</summary>
    public static List<Mod> List()
    {
        lock (gate)
        {
            LookAtFiles();
            var on = OnNames();
            return Folders().Select(d => Read(d, on.Contains(Path.GetFileName(d), StringComparer.OrdinalIgnoreCase)))
                .OrderBy(m => m.Name, StringComparer.CurrentCultureIgnoreCase).ThenBy(m => m.Id, StringComparer.OrdinalIgnoreCase).ToList();
        }
    }

    public static void Set(string id, bool on)
    {
        lock (gate)
        {
            var dir = Folders().FirstOrDefault(d => Path.GetFileName(d).Equals(id, StringComparison.OrdinalIgnoreCase)) ?? throw new IOException("There is no mod \"" + id + "\" in the mods folder.");
            var names = OnNames();
            names.RemoveAll(n => n.Equals(id, StringComparison.OrdinalIgnoreCase));
            if (on) names.Insert(0, Path.GetFileName(dir));
            SafeFile.Write(OnFile, Encoding.UTF8.GetBytes(string.Concat(names.Prepend("# The mods that are on (Calypso writes this). The first wins when two change the same thing.").Select(n => n + Environment.NewLine))));
        }
    }

    static Mod Read(string dir, bool on)
    {
        string id = Path.GetFileName(dir), name = id, author = "", version = "", text = "";
        try
        {
            var j = Path.Combine(dir, "mod.json");
            if (File.Exists(j))
            {
                using var doc = JsonDocument.Parse(File.ReadAllText(j), new JsonDocumentOptions { AllowTrailingCommas = true, CommentHandling = JsonCommentHandling.Skip });
                string Get(string k, int max) => doc.RootElement.ValueKind == JsonValueKind.Object && doc.RootElement.TryGetProperty(k, out var v) && v.ValueKind is JsonValueKind.String or JsonValueKind.Number
                    ? (v.ToString() is var s && s.Length > max ? s[..max] : s) : "";
                if (Get("name", 60) is { Length: > 0 } n) name = n;
                author = Get("author", 60); version = Get("version", 20); text = Get("description", 600);
            }
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException) { text = "This mod\u2019s description cannot be read."; Log.Write("mods: " + id + ": " + e.Message); }
        int files = 0, textures = 0; string? picture = null; var balance = false;
        try
        {
            var f = Path.Combine(dir, "files"); if (Directory.Exists(f)) files = Directory.EnumerateFiles(f, "*", SearchOption.AllDirectories).Count();
            var t = Path.Combine(dir, "textures"); if (Directory.Exists(t)) textures = Directory.EnumerateFiles(t).Where(IsTexture).Select(Path.GetFileNameWithoutExtension).Distinct(StringComparer.OrdinalIgnoreCase).Count();
            balance = File.Exists(Path.Combine(dir, "balance.csv"));
            picture = new[] { "preview.jpg", "preview.png" }.FirstOrDefault(p => File.Exists(Path.Combine(dir, p)));
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { text = "This mod\u2019s files cannot be read."; Log.Write("mods: " + id + ": " + e.Message); }
        return new Mod(id, name, author, version, text, files, textures, balance, on, picture);
    }

    static bool IsTexture(string p) => Path.GetExtension(p).ToLowerInvariant() is ".dds" or ".png" && TextureName.IsMatch(Path.GetFileNameWithoutExtension(p));

    // ------------------------------------------------------------------------------------------------------------- zips
    /// <summary>Unpacks the zips somebody put into the folder; what cannot be used gets a line.</summary>
    static void LookAtFiles()
    {
        var wrong = new List<string>();
        if (Directory.Exists(Dir))
            foreach (var f in Directory.GetFiles(Dir).OrderBy(f => f, StringComparer.OrdinalIgnoreCase))
            {
                var why = Path.GetExtension(f).ToLowerInvariant() switch { ".zip" => TakeZip(f), ".rar" or ".7z" => ": unpack it first, then put its folder here.", _ => null };
                if (why != null) wrong.Add(Path.GetFileName(f) + why);
            }
        Problems = wrong;
    }

    /// <summary>Unpacks one zip into a folder of its own and puts it aside. Null, or what is wrong with it (goes on after its name).</summary>
    static string? TakeZip(string zip)
    {
        var part = "";
        try
        {
            if (File.GetLastWriteTimeUtc(zip) > DateTime.UtcNow.AddSeconds(-2)) return " is still being copied. Look again in a moment.";
            var name = string.Concat(Path.GetFileNameWithoutExtension(zip).Where(c => c != '|' && !Path.GetInvalidFileNameChars().Contains(c))).Trim(' ', '.', '_');
            if (name.Length == 0) name = "Mod";
            var to = Path.Combine(Dir, name); for (var i = 2; Directory.Exists(to); i++) to = Path.Combine(Dir, name + " " + i.ToString(CultureInfo.InvariantCulture));
            part = Path.Combine(Dir, "_unpacking"); if (Directory.Exists(part)) Directory.Delete(part, true);
            Unpack(zip, part);
            // a zip that holds one folder with everything in it: that folder is the mod
            var inner = part; while (Directory.GetFiles(inner).Length == 0 && Directory.GetDirectories(inner) is { Length: 1 } one && !IsContent(Path.GetFileName(one[0]))) inner = one[0];
            Directory.Move(inner, to);
            if (Directory.Exists(part)) Directory.Delete(part, true);
            var kept = Path.Combine(Dir, "_zips"); Directory.CreateDirectory(kept);
            File.Move(zip, Path.Combine(kept, Path.GetFileName(zip)), overwrite: true);
            Log.Write("mods: " + Path.GetFileName(zip) + " -> " + to);
            return null;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or InvalidDataException or NotSupportedException or ArgumentException)
        {
            Log.Write("mods: " + Path.GetFileName(zip) + ": " + e.Message);
            try { if (part.Length > 0 && Directory.Exists(part)) Directory.Delete(part, true); } catch (Exception x) when (x is IOException or UnauthorizedAccessException) { }
            return e is NotAMod ? e.Message : DiscFull(e) ? " could not be unpacked: the drive is full."
                : e is InvalidDataException or EndOfStreamException or NotSupportedException ? " cannot be read." : " could not be unpacked. Is another program using it?";
        }
    }

    /// <summary>A zip that can be read and is no mod. Its message goes on after the file's name.</summary>
    sealed class NotAMod(string why) : IOException(why);
    static bool DiscFull(Exception e) => e.HResult is unchecked((int)0x80070070) or unchecked((int)0x80070027);

    static bool IsContent(string n) => n.Equals("files", StringComparison.OrdinalIgnoreCase) || n.Equals("textures", StringComparison.OrdinalIgnoreCase);
    // a mod is data: programs and scripts have no business in one and are left out
    static readonly HashSet<string> NotData = new(StringComparer.OrdinalIgnoreCase)
        { ".exe", ".dll", ".com", ".scr", ".pif", ".cpl", ".msi", ".msix", ".bat", ".cmd", ".ps1", ".psm1", ".vbs", ".vbe", ".js", ".jse", ".wsf", ".wsh", ".hta", ".lnk", ".url", ".reg", ".jar", ".sys", ".ocx", ".chm", ".inf", ".appref-ms" };

    static void Unpack(string zip, string to)
    {
        var root = Path.GetFullPath(to) + Path.DirectorySeparatorChar; Directory.CreateDirectory(to);
        using var z = ZipFile.OpenRead(zip);
        if (z.Entries.Count > MaxEntries) throw new NotAMod(" has too many files in it for a mod.");
        long left = MaxUnpacked; var buf = new byte[1 << 20];
        foreach (var e in z.Entries)
        {
            var path = Path.GetFullPath(Path.Combine(to, e.FullName.Replace('\\', '/')));
            if (!path.StartsWith(root, StringComparison.OrdinalIgnoreCase) || e.FullName.Contains(':')) throw new NotAMod(" cannot be used: a file in it would go outside its folder.");
            if (e.FullName.EndsWith('/') || e.FullName.EndsWith('\\')) { Directory.CreateDirectory(path); continue; }
            if (NotData.Contains(Path.GetExtension(path))) { Log.Write("mods: left out " + e.FullName); continue; }
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            using var from = e.Open(); using var f = File.Create(path);
            for (int n; (n = from.Read(buf)) > 0;) { if ((left -= n) < 0) throw new NotAMod(" is too big for a mod."); f.Write(buf, 0, n); }
        }
    }

    // ------------------------------------------------------------------------------------------------------------- starting the game
    /// <summary>TM_MODS and TM_MODS_DIR for the game (nothing when no mod is on).</summary>
    public static void AddTo(Dictionary<string, string> env)
    {
        List<string> on; lock (gate) on = OnNames().Where(n => Directory.Exists(Path.Combine(Dir, n)) && n.IndexOfAny(new[] { '|', '/', '\\' }) < 0 && n[0] != '.').ToList();
        if (Directory.Exists(Dir)) env["TM_MODS_DIR"] = Dir;
        if (on.Count > 0) env["TM_MODS"] = string.Join('|', on.Select(n => Path.Combine(Dir, n)));
    }

    /// <summary>The PNG textures of the mods that are on, made into .calypso\*.dds (with their smaller sizes) where the file is newer. Many of
    /// them take a while: `step` hears how many of how many are done (any thread), `stop` ends it with an OperationCanceledException and
    /// what is made stays.</summary>
    public static void Prepare(Action<int, int>? step = null, CancellationToken stop = default)
    {
        List<string> on; lock (gate) on = OnNames();
        var todo = new List<(string Png, string Dds)>();
        foreach (var dir in on.Select(n => Path.Combine(Dir, n)))
        {
            var from = Path.Combine(dir, "textures"); if (!Directory.Exists(from)) continue;
            var made = Path.Combine(dir, ".calypso");
            var pngs = Directory.GetFiles(from, "*.png").Where(IsTexture).ToList();
            if (Directory.Exists(made))      // a picture that is gone takes its texture with it
                foreach (var d in Directory.GetFiles(made, "*.dds")) if (!pngs.Any(p => Path.GetFileNameWithoutExtension(p).Equals(Path.GetFileNameWithoutExtension(d), StringComparison.OrdinalIgnoreCase))) File.Delete(d);
            if (pngs.Count == 0) continue;
            Directory.CreateDirectory(made);
            foreach (var p in pngs)
            {
                var d = Path.Combine(made, Path.GetFileNameWithoutExtension(p) + ".dds");
                if (!File.Exists(d) || File.GetLastWriteTimeUtc(d) < File.GetLastWriteTimeUtc(p)) todo.Add((p, d));
            }
        }
        if (todo.Count == 0) return;
        var done = 0; step?.Invoke(0, todo.Count);
        Parallel.ForEach(todo, new ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, Environment.ProcessorCount / 2), CancellationToken = stop }, t =>
        {
            try { var (w, h, px) = Png.Decode(File.ReadAllBytes(t.Png)); File.WriteAllBytes(t.Dds + ".tmp", MakeDds(w, h, px)); File.Move(t.Dds + ".tmp", t.Dds, overwrite: true); }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException or InvalidDataException or NotSupportedException) { Log.Write("mods: " + t.Png + ": " + e.Message); }
            step?.Invoke(Interlocked.Increment(ref done), todo.Count);
        });
    }

    /// <summary>RGBA8 with every smaller size down to 1 x 1, as the game reads the Evil HD pack.</summary>
    static byte[] MakeDds(int w, int h, byte[] px)
    {
        var levels = new List<(int w, int h, byte[] px)> { (w, h, px) };
        while ((w > 1 || h > 1) && levels.Count < 14)
        {
            var (sw, sh, s) = levels[^1]; int nw = Math.Max(1, sw / 2), nh = Math.Max(1, sh / 2), dx = sw > 1 ? 4 : 0, dy = sh > 1 ? sw * 4 : 0; var o = new byte[nw * nh * 4];
            for (var y = 0; y < nh; y++) for (var x = 0; x < nw; x++) for (var c = 0; c < 4; c++)
            { var q = y * 2 * dy + x * 2 * dx + c; o[(y * nw + x) * 4 + c] = (byte)((s[q] + s[q + dx] + s[q + dy] + s[q + dx + dy] + 2) >> 2); }
            levels.Add((nw, nh, o)); w = nw; h = nh;
        }
        var head = new byte[128]; Encoding.ASCII.GetBytes("DDS ").CopyTo(head, 0);
        void U(int at, uint v) => BinaryPrimitives.WriteUInt32LittleEndian(head.AsSpan(at), v);
        U(4, 124); U(8, 0x2100F); U(12, (uint)levels[0].h); U(16, (uint)levels[0].w); U(20, (uint)levels[0].w * 4); U(28, (uint)levels.Count);
        U(76, 32); U(80, 0x41); U(88, 32); U(92, 0xFF); U(96, 0xFF00); U(100, 0xFF0000); U(104, 0xFF000000); U(108, 0x401008);
        using var m = new MemoryStream(); m.Write(head); foreach (var l in levels) m.Write(l.px);
        return m.ToArray();
    }

    /// <summary>A mod's preview picture for the page (https://disc.calypso/mods/&lt;folder&gt;): only preview.jpg / preview.png of a mod in the folder.</summary>
    public static bool TryPicture(string id, out byte[] body, out string mime)
    {
        body = Array.Empty<byte>(); mime = "";
        var dir = Folders().FirstOrDefault(d => Path.GetFileName(d).Equals(id, StringComparison.OrdinalIgnoreCase)); if (dir == null) return false;
        foreach (var (n, m) in new[] { ("preview.jpg", "image/jpeg"), ("preview.png", "image/png") })
        {
            var f = new FileInfo(Path.Combine(dir, n));
            if (f.Exists && f.Length < 16 << 20) { body = File.ReadAllBytes(f.FullName); mime = m; return true; }
        }
        return false;
    }
}
