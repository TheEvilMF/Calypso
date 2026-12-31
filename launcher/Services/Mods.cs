using System.Buffers.Binary;
using System.Globalization;
using System.IO.Compression;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>
/// Mods: the folders in Root\mods (mods\README.txt says what goes into one). A .zip put there is unpacked into a folder of
/// its own when the page looks, if ModPack can use what is in it. Which ones are on is kept in mods\mods.txt, one name a line, the first wins;
/// turning one on puts it first. The game gets them as TM_MODS (twistedmetal\src\tm_mods.cpp). One from GameBanana (ModShop.cs) has a
/// gamebanana.json in its folder, and only such a folder is ever removed by us. While the game runs nothing is taken from under it: a newer one
/// waits in _next, one that is removed is off and goes when the game is closed (Settle).
/// </summary>
public static class Mods
{
    /// <summary>One mod. While one is on there is no online play.</summary>
    public sealed record Mod(string Id, string Name, string Author, string Version, string Text, int Files, int Textures, bool Balance, bool On, string? Picture)
    {
        public Origin? From { get; init; }
        /// <summary>It brings its own program and has a house of its own (ModHouse.cs): it is played by itself, never on or off.</summary>
        public ModHouse.House? House { get; init; }
        /// <summary>What the pages call it: GameBanana's number, or for a folder of his own a number made of its name.</summary>
        public int Number => From?.Mod ?? NumberOf(Id);
    }
    /// <summary>Where a mod comes from (gamebanana.json in its folder).</summary>
    public sealed record Origin(int Mod, int File, string Pack, string Choice, string Md5, string Sha256, long Size, long Date, long Taken, string Name, string Author, string Version, string Licence, string Page, string? Text = null);
    public static int NumberOf(string folder) { uint h = 2166136261; foreach (var c in folder.ToUpperInvariant()) h = (h ^ c) * 16777619; return 1_000_000_000 + (int)(h % 1_000_000_000); }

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
        ? Directory.GetDirectories(Dir).Where(d => Path.GetFileName(d) is { Length: > 0 } n && n[0] != '_' && n[0] != '.' && !n.Contains('|') && !File.Exists(Gone(n))).OrderBy(d => d, StringComparer.OrdinalIgnoreCase)
        : Array.Empty<string>();

    /// <summary>Every mod in the folder, by name: the list stays as it is when one is turned on. (Which one wins stands in mods.txt.)</summary>
    public static List<Mod> List()
    {
        lock (gate)
        {
            Settle(); LookAtFiles();
            var on = OnNames();
            return Folders().Select(d => Read(Directory.Exists(Next(Path.GetFileName(d))) ? Next(Path.GetFileName(d)) : d, on.Contains(Path.GetFileName(d), StringComparer.OrdinalIgnoreCase)))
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
            Save(names);
        }
    }
    static void Save(IEnumerable<string> names)
    {
        Directory.CreateDirectory(Dir);
        SafeFile.Write(OnFile, Encoding.UTF8.GetBytes(string.Concat(names.Prepend("# The mods that are on (Calypso writes this). The first wins when two change the same thing.").Select(n => n + Environment.NewLine))));
    }

    /// <summary>The folders that are on, the one that wins first.</summary>
    public static List<string> Order() { lock (gate) return OnNames(); }

    /// <summary>What the pages call the mod in this folder.</summary>
    public static string? Named(string id) => Directory.Exists(Path.Combine(Dir, id)) ? Read(Path.Combine(Dir, id), false).Name : null;

    static string WasFile => Path.Combine(Dir, "_hand", "was_on.txt");
    static List<string> Was() { try { return File.Exists(WasFile) ? File.ReadAllLines(WasFile).Where(l => l.Length > 0).ToList() : new(); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return new(); } }
    /// <summary>All off, for online play. Which ones were on is kept.</summary>
    public static void AllOff()
    {
        lock (gate) { var on = OnNames(); if (on.Count == 0) return; Directory.CreateDirectory(Path.GetDirectoryName(WasFile)!); SafeFile.Write(WasFile, Encoding.UTF8.GetBytes(string.Concat(on.Select(n => n + "\n")))); Save([]); }
        Log.Write("mods: all off");
    }
    /// <summary>How many "turn them on again" would turn on: none while one is on.</summary>
    public static int CanTurnBack() { lock (gate) { if (OnNames().Count > 0) return 0; var there = Folders().Select(Path.GetFileName).ToHashSet(StringComparer.OrdinalIgnoreCase); return Was().Count(there.Contains); } }
    public static void BackOn()
    {
        lock (gate) { if (OnNames().Count > 0) return; var there = Folders().Select(Path.GetFileName).ToHashSet(StringComparer.OrdinalIgnoreCase); Save(Was().Where(there.Contains)); try { File.Delete(WasFile); } catch (IOException) { } }
        Log.Write("mods: on again");
    }

    // ------------------------------------------------------------------------------------------------------------- those from GameBanana
    const string OriginFile = "gamebanana.json";
    static string Next(string id) => Path.Combine(Dir, "_next", id);
    static string Gone(string id) => Path.Combine(Dir, "_next", id + ".gone");

    static Origin? Where(string dir)
    {
        try
        {
            var f = new FileInfo(Path.Combine(dir, OriginFile)); if (!f.Exists || f.Length > 1 << 20) return null;
            return JsonSerializer.Deserialize<Origin>(File.ReadAllText(f.FullName), json) is { Mod: > 0 and < 1_000_000_000 } o ? o : null;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException or NotSupportedException) { return null; }
    }
    static readonly JsonSerializerOptions json = new() { PropertyNamingPolicy = JsonNamingPolicy.CamelCase, WriteIndented = true };

    /// <summary>A mod that was taken out of its archive into `from` gets its place: whole, or not at all. The folder's name.</summary>
    public static string Put(string from, Origin o)
    {
        File.WriteAllText(Path.Combine(from, OriginFile), JsonSerializer.Serialize(o, json));
        lock (gate)
        {
            Settle(); Directory.CreateDirectory(Dir);
            var there = Directory.GetDirectories(Dir).FirstOrDefault(d => Path.GetFileName(d)[0] is not ('_' or '.') && Where(d)?.Mod == o.Mod);
            var plain = string.Join(' ', string.Concat(o.Name.Select(c => char.IsAsciiLetterOrDigit(c) ? c : c is '\'' or '\u2019' ? '\0' : ' ').Where(c => c != '\0')).Split(' ', StringSplitOptions.RemoveEmptyEntries));
            var id = there != null ? Path.GetFileName(there) : ("gb" + o.Mod.ToString(CultureInfo.InvariantCulture) + " " + (plain.Length > 40 ? plain[..40] : plain)).Trim();
            var to = Path.Combine(Dir, id); if (there == null && Directory.Exists(to)) throw new IOException(to + " is there already");      // (a folder of his own with our name: left alone)
            if (File.Exists(Gone(id))) File.Delete(Gone(id));
            if (there == null) Directory.Move(from, to);
            else { Directory.CreateDirectory(Path.Combine(Dir, "_next")); if (Directory.Exists(Next(id))) Directory.Delete(Next(id), true); Directory.Move(from, Next(id)); Settle(); }
            Log.Write("mods: " + id + " is here" + (Directory.Exists(Next(id)) ? ", in place when the game is closed" : "")); return id;
        }
    }

    /// <summary>Takes one from GameBanana away. A folder without our gamebanana.json is never touched.</summary>
    public static void Remove(string id)
    {
        lock (gate)
        {
            var dir = Folders().FirstOrDefault(d => Path.GetFileName(d).Equals(id, StringComparison.OrdinalIgnoreCase)) ?? throw new IOException("There is no mod \"" + id + "\" in the mods folder.");
            if (Where(dir) == null) throw new IOException("\"" + id + "\" is not from GameBanana."); id = Path.GetFileName(dir);
            var names = OnNames(); if (names.RemoveAll(n => n.Equals(id, StringComparison.OrdinalIgnoreCase)) > 0) Save(names);
            Directory.CreateDirectory(Path.Combine(Dir, "_next")); File.WriteAllText(Gone(id), ""); Log.Write("mods: " + id + " goes"); Settle();
        }
    }

    /// <summary>What had to wait for the end of the game: newer ones get their place, those that were removed go. Under the lock; nothing happens while a game runs.</summary>
    static void Settle()
    {
        var next = Path.Combine(Dir, "_next"); if (!Directory.Exists(next)) return;
        try
        {
            if (GameLauncher.RunningGamePid() != 0) return; var old = Path.Combine(Dir, "_old");
            foreach (var g in Directory.GetFiles(next, "*.gone"))
            {
                var id = Path.GetFileNameWithoutExtension(g); var dir = Path.Combine(Dir, id); if (Directory.Exists(Next(id))) Directory.Delete(Next(id), true);
                if (Directory.Exists(dir) && Where(dir) != null) Aside(dir, old); File.Delete(g);
            }
            foreach (var n in Directory.GetDirectories(next)) { var dir = Path.Combine(Dir, Path.GetFileName(n)); if (Directory.Exists(dir)) { if (Where(dir) == null) continue; Aside(dir, old); } Directory.Move(n, dir); }
            Directory.Delete(next); if (Directory.Exists(old)) Directory.Delete(old, true);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: later: " + e.Message); }
    }
    /// <summary>Out of the way in one step first, then away: cut off in between there is no half a mod.</summary>
    static void Aside(string dir, string old) { ModProgram.Wrote(dir); Directory.CreateDirectory(old); Directory.Move(dir, Path.Combine(old, Path.GetFileName(dir) + " " + Environment.TickCount64.ToString(CultureInfo.InvariantCulture))); }

    /// <summary>What a mod changes: the game's files (small letters), its textures by their numbers, "balance". Two that share one of these: the one further up wins there.</summary>
    public static HashSet<string> Changes(string id)
    {
        var s = new HashSet<string>(StringComparer.Ordinal); var dir = Directory.Exists(Next(id)) ? Next(id) : Path.Combine(Dir, id);
        try
        {
            var f = Path.Combine(dir, "files"); if (Directory.Exists(f)) foreach (var x in Directory.EnumerateFiles(f, "*", SearchOption.AllDirectories)) s.Add(Path.GetRelativePath(f, x).Replace('\\', '/').ToLowerInvariant());
            var t = Path.Combine(dir, "textures"); if (Directory.Exists(t)) foreach (var x in Directory.EnumerateFiles(t).Where(IsTexture)) s.Add(Path.GetFileNameWithoutExtension(x).ToLowerInvariant());
            if (File.Exists(Path.Combine(dir, "balance.csv"))) s.Add("balance");
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + id + ": " + e.Message); }
        return s;
    }

    static Mod Read(string dir, bool on)
    {
        string id = Path.GetFileName(dir), name = id, author = "", version = "", text = ""; var from = Where(dir);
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
        if (from != null) { name = from.Name; author = from.Author; if (from.Version.Length > 0) version = from.Version; }      // (as the page it was taken from says)
        return new Mod(id, name, author, version, text, files, textures, balance, on, picture) { From = from };
    }

    static bool IsTexture(string p) => Path.GetExtension(p).ToLowerInvariant() is ".dds" or ".png" && TextureName.IsMatch(Path.GetFileNameWithoutExtension(p));

    // ------------------------------------------------------------------------------------------------------------- zips
    /// <summary>Unpacks the zips somebody put into the folder; what cannot be used gets a line.</summary>
    static void LookAtFiles()
    {
        var wrong = new List<string>(); if (!Directory.Exists(Dir)) { Problems = wrong; return; }
        IDisposable? one = null; if (Directory.EnumerateFiles(Dir, "*.zip").Any() && (one = Lock("zip")) == null) return;      // (another Calypso is at it: ModsHand.cs)
        using (one)
            foreach (var f in Directory.GetFiles(Dir).OrderBy(f => f, StringComparer.OrdinalIgnoreCase))
            {
                var why = Path.GetExtension(f).ToLowerInvariant() switch { ".zip" => TakeZip(f), ".rar" or ".7z" => ": unpack it first, then put its folder here.", _ => null };
                if (why != null) wrong.Add(Path.GetFileName(f) + why);
            }
        Problems = wrong;
    }

    /// <summary>One at a time over all of Calypso's processes; null: another one has it. It goes with the process, however that ends.</summary>
    public static IDisposable? Lock(string what)
    {
        try { var d = Path.Combine(Dir, "_hand"); Directory.CreateDirectory(d); return new FileStream(Path.Combine(d, what + ".lock"), FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None, 1); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return null; }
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
            var v = ModPack.Look(zip, ModPack.Here(), own: true); if (v.Choices.Count > 1) return " has " + v.Choices.Count + " mods in it: unpack it and put the one you want here.";
            if (!v.Yes) { Log.Write("mods: " + Path.GetFileName(zip) + ": " + v.Why + (v.Which.Length > 0 ? ", " + v.Which : "")); return Wrong(v.Why); }
            part = Path.Combine(Dir, "_unpacking"); if (Directory.Exists(part)) Directory.Delete(part, true);
            ModPack.Unpack(zip, v.Choices[0], part, own: true);
            Directory.Move(part, to);
            var kept = Path.Combine(Dir, "_zips"); Directory.CreateDirectory(kept);
            File.Move(zip, Path.Combine(kept, Path.GetFileName(zip)), overwrite: true);
            Log.Write("mods: " + Path.GetFileName(zip) + " -> " + to);
            return null;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or InvalidDataException or NotSupportedException or ArgumentException)
        {
            Log.Write("mods: " + Path.GetFileName(zip) + ": " + e.Message);
            try { if (part.Length > 0 && Directory.Exists(part)) Directory.Delete(part, true); } catch (Exception x) when (x is IOException or UnauthorizedAccessException) { }
            return e is ModPack.Refused r ? Wrong(r.Why) : DiscFull(e) ? " could not be unpacked: the drive is full."
                : e is InvalidDataException or EndOfStreamException or NotSupportedException ? " cannot be read." : " could not be unpacked. Is another program using it?";
        }
    }

    /// <summary>What is wrong with a zip; it goes on after its name.</summary>
    static string Wrong(ModPack.No why) => why switch
    {
        ModPack.No.Program => " has a program in it. Get it in Mods: what comes from there was looked at by GameBanana\u2019s virus scan.", ModPack.No.Ps3 => " is made for the PS3, not for Calypso.", ModPack.No.Big => " is too big for a mod.", ModPack.No.Locked => " is locked with a password.",
        ModPack.No.Evil => " cannot be used: a file in it has a name that leads out of its folder, or one Calypso cannot open.", ModPack.No.Room => " could not be unpacked: the drive is full.", ModPack.No.Broken => " cannot be read.",
        ModPack.No.Place => " cannot be used: the game has that file in more than one place. Put it into files\\ as README.txt says.", _ => " has nothing in it that Calypso knows (files, textures or balance.csv).",
    };
    static bool DiscFull(Exception e) => e.HResult is unchecked((int)0x80070070) or unchecked((int)0x80070027);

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
        List<string> on; lock (gate) { Settle(); on = OnNames(); }
        Prepare(on.Select(n => Path.Combine(Dir, n)), step, stop);
    }
    /// <summary>The same for one that is being installed.</summary>
    public static void Prepare(IEnumerable<string> dirs, Action<int, int>? step = null, CancellationToken stop = default)
    {
        var todo = new List<(string Png, string Dds)>();
        foreach (var dir in dirs)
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
            catch (Exception e) when (e is not OperationCanceledException) { Log.Write("mods: " + t.Png + ": " + e.Message); }      // (a stranger's file: whatever is wrong with it, it is this one picture)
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
