// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>
/// What lies in an archive somebody else made, and whether Calypso can use it: judged by the names alone (GameBanana shows them before anything
/// is loaded), and again by the real archive. A mod is data: files of the game's own kinds, textures, balance.csv. One that brings its own program
/// (Run) is another thing: it is known by how it lies in the archive, taken out whole and unchanged into a place of its own (ModHouse.cs), and only
/// from GameBanana, after a question. Any other archive with a program in it is refused as a whole. Nothing in here runs or opens what it finds, and
/// what is taken lands in the one folder it is given or not at all. Tests: launcher\tests\test_mods.py, test_programs.py.
/// </summary>
public static class ModPack
{
    public enum No { None, Program, Unknown, Place, Ps3, Big, Evil, Room, Broken, Locked, Packed, Start, Links, Long, Taken, Old, Setup, Changed, Make, Memory }

    /// <summary>Dll: a file that the game's program loads by itself from its own folder. Game: a whole program with a file "Play ..." that starts it. Tool: a program that makes the mod's files (a settings window), and the game plays them as with any other mod.</summary>
    public enum Kind { Dll, Game, Tool }
    /// <summary>A mod with a program. Play: the file to start ("" for a Dll: the game itself is), its folder is where it works. Mods: the folders in mods/ the game is told of. Both, and Part.To, count from the folder that is a Calypso of its own for it.</summary>
    public sealed record Run(Kind Kind, string Play, IReadOnlyList<string> Mods, Choice? Data = null);

    /// <summary>One file: its name in the archive, where it goes in the mod's folder ('/' between folders), its size if known.</summary>
    public sealed record Part(string From, string To, long Size);
    /// <summary>One mod in the archive. Several: the player is asked which one.</summary>
    public sealed record Choice(string Name, IReadOnlyList<Part> Parts)
    {
        public int Files => Parts.Count(p => p.To.StartsWith("files/", StringComparison.Ordinal));
        public int Textures => Parts.Count(p => p.To.StartsWith("textures/", StringComparison.Ordinal));
        public bool Balance => Parts.Any(p => p.To == "balance.csv");
        public Run? Program { get; init; }
        public IEnumerable<string> Changes => Parts.Where(p => p.To.StartsWith("files/", StringComparison.Ordinal)).Select(p => p.To[6..].ToLowerInvariant());
    }
    public sealed record Verdict(No Why, IReadOnlyList<Choice> Choices, string Which = "")
    {
        public bool Yes => Why == No.None;
    }

    /// <summary>Own: an archive the player has put into the folder himself (somebody's whole texture pack can be that big).</summary>
    public const long MostPacked = 2L << 30, MostUnpacked = 4L << 30, OwnUnpacked = 20L << 30, Spare = 2L << 30; public const int MostFiles = 20_000, MostNames = 100_000, MostTimes = 200, MostName = 180;

    /// <summary>A sentence for the launcher's page and the log; the game has the short ones (tm_mods_page.cpp).</summary>
    public static string Words(No n) => n switch
    {
        No.Program => "Has a program in it. Cannot be installed here.", No.Ps3 => "Made for the PS3, not for Calypso.", No.Big => "Too big for a mod.", No.Evil => "A file in it would go where it must not. Calypso does not touch it.",
        No.Room => "Not enough room on the drive.", No.Broken => "The archive is damaged.", No.Locked => "Locked with a password.", No.Packed => "Packed as .7z or .rar. Calypso opens .zip only.",
        No.Start => "Calypso does not know how this starts.", No.Links => "This drive can not do that. It needs NTFS.", No.Long => "Calypso\u2019s folder has too long a name for it.", No.Taken => "Windows took a file of this mod away.",
        No.Old => "Made for a Calypso that is not here any more.", No.Setup => "Set up the game first.", No.Changed => "Its files were changed. Remove it and get it again.",
        No.Make => "The older game it needs could not be built. Try again.", No.Memory => "Not enough memory. Close other programs, then try again.", No.None => "", _ => "Calypso does not know where this belongs.",
    };

    // programs and scripts of Windows, Linux and the console: one of these anywhere and the archive is refused
    static readonly HashSet<string> programs = new(StringComparer.OrdinalIgnoreCase)
    {
        ".exe", ".dll", ".com", ".scr", ".pif", ".cpl", ".msi", ".msix", ".bat", ".cmd", ".ps1", ".psm1", ".vbs", ".vbe", ".js", ".jse", ".wsf", ".wsh", ".hta", ".lnk", ".url", ".reg", ".jar", ".sys", ".ocx", ".chm", ".inf", ".appref-ms",
        ".py", ".pyc", ".pyd", ".pyw", ".sh", ".so", ".dylib", ".elf", ".self", ".sprx", ".prx", ".asi", ".run", ".appimage", ".desktop", ".sdat",
    };
    public static bool IsProgram(string name) => programs.Contains(Path.GetExtension(name));

    static readonly string[] archives = { ".zip", ".7z", ".rar", ".tar", ".gz", ".tgz", ".xz", ".bz2", ".zst", ".cab", ".iso" };
    // the folders of the game a mod may have something for, and the kinds of file the game reads there
    static readonly HashSet<string> tops = new(StringComparer.OrdinalIgnoreCase) { "audio", "cars", "chars", "globals", "levels", "movies", "mplevels", "pts", "rcars", "tea", "ui" };
    static readonly HashSet<string> kinds = new(StringComparer.OrdinalIgnoreCase) { ".avi", ".bnk", ".dat", ".dds", ".fnt", ".fpt", ".gfx", ".gps", ".ini", ".loc", ".ltn", ".pkp", ".psarc", ".pts", ".rpp", ".rtt", ".stt", ".tvm3", ".txt", ".xfx", ".xvag" };
    // of these a name alone says which file of the game is meant
    static readonly HashSet<string> single = new(StringComparer.OrdinalIgnoreCase) { ".avi", ".bnk", ".fnt", ".gfx", ".ltn", ".psarc", ".rtt", ".tvm3", ".xvag" };
    static readonly Regex texture = new(@"\A[0-9A-Fa-f]{16}_[0-9]{1,5}x[0-9]{1,5}\.(?:dds|png)\z", RegexOptions.CultureInvariant | RegexOptions.IgnoreCase);
    static readonly Regex device = new(@"\A(?:con|prn|aux|nul|conin\$|conout\$|com[0-9]|lpt[0-9])(?:\..*)?\z", RegexOptions.CultureInvariant | RegexOptions.IgnoreCase);

    /// <summary>Where the game's own files lie: "levels/suburbs.psarc" and so on, small letters; from the disc and the updates. Empty before the setup.</summary>
    public sealed class Game
    {
        public readonly HashSet<string> Paths = new(StringComparer.Ordinal); readonly Dictionary<string, List<string>> names = new(StringComparer.Ordinal);
        public Game(IEnumerable<string> paths) { foreach (var p in paths.Select(p => p.Replace('\\', '/').ToLowerInvariant())) if (Paths.Add(p)) { var n = p[(p.LastIndexOf('/') + 1)..]; if (!names.TryGetValue(n, out var l)) names[n] = l = new(); l.Add(p); } }
        public IReadOnlyList<string> Places(string name) => names.GetValueOrDefault(name.ToLowerInvariant()) ?? (IReadOnlyList<string>)Array.Empty<string>();
    }
    static Game? his; static DateTime hisAt;
    public static Game Here()
    {
        lock (programs)
        {
            if (his != null && (his.Paths.Count > 0 || DateTime.UtcNow - hisAt < TimeSpan.FromSeconds(20))) return his;
            var all = new List<string>();
            try
            {
                foreach (var dir in new[] { Paths.DiscRoot is { } d ? Path.Combine(d, "USRDIR") : null, Path.Combine(Paths.VfsRoot, "game", "BCUS98106", "USRDIR") })
                    if (dir != null && Directory.Exists(dir)) foreach (var top in Directory.GetDirectories(dir).Where(t => tops.Contains(Path.GetFileName(t)))) all.AddRange(Directory.EnumerateFiles(top, "*", SearchOption.AllDirectories).Select(f => Path.GetRelativePath(dir, f)));
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: the game's files: " + e.Message); }
            hisAt = DateTime.UtcNow; return his = new Game(all);
        }
    }

    // ------------------------------------------------------------------------------------------------------------- the judge
    /// <summary>GameBanana's list and the archive itself give the same names; a file inside an inner archive counts as that archive.</summary>
    public static Verdict Judge(IEnumerable<(string Name, long Size)> list, Game game, bool own = false)
    {
        var all = new List<(string Raw, string[] Way, long Size)>(); var inner = new HashSet<string>(StringComparer.Ordinal); int names = 0;
        foreach (var (raw, size) in list)
        {
            if (++names > MostNames) return new(No.Big, []);
            if (raw.Length == 0) continue; var n = raw.Replace('\\', '/'); if (n.EndsWith('/')) { if (Outside(n.TrimEnd('/'))) return new(No.Evil, [], raw); continue; }
            if (Outside(n)) return new(No.Evil, [], raw);
            var way = n.Split('/'); var box = Array.FindIndex(way, 0, way.Length - 1, IsArchive);
            if (box >= 0) { inner.Add(string.Join('/', way[..(box + 1)])); continue; }      // (what is in an archive inside this one: never opened, never taken)
            all.Add((raw, way, size));
        }
        if (all.Count == 0) return new(inner.Count > 0 ? No.Unknown : No.Broken, []);

        // 1. a program or a script anywhere
        if (all.FirstOrDefault(f => IsProgram(f.Way[^1]) || f.Way.Length > 1 && f.Way[0].Equals("engine", StringComparison.OrdinalIgnoreCase)) is { Raw: not null } one)
            return own ? new(No.Program, [], string.Join('/', one.Way)) : Programs(all.Concat(inner.Select(i => (i, i.Split('/'), -1L))).ToList(), game);

        // 2. a mod as mods\README.txt describes it: <anything>/files, /textures or /balance.csv
        var homes = new Dictionary<string, List<(string Raw, string[] Tail, long Size)>>(StringComparer.OrdinalIgnoreCase);
        foreach (var f in all) if (Home(f.Way) is >= 0 and var at) homes.TryAdd(string.Join('/', f.Way[..at]), new());
        foreach (var h in homes.Keys.ToList()) if (homes.Keys.Any(o => o != h && (o.Length == 0 ? Within(h, "files") || Within(h, "textures") : h.StartsWith(o + "/files/", StringComparison.OrdinalIgnoreCase) || h.Equals(o + "/files", StringComparison.OrdinalIgnoreCase) || h.StartsWith(o + "/textures", StringComparison.OrdinalIgnoreCase)))) homes.Remove(h);
        if (homes.Count > 0)
        {
            foreach (var f in all)
            {
                var full = string.Join('/', f.Way); var h = homes.Keys.Where(k => k.Length == 0 || full.StartsWith(k + "/", StringComparison.OrdinalIgnoreCase)).MaxBy(k => k.Length); if (h == null) continue;
                homes[h].Add((f.Raw, f.Way[(h.Length == 0 ? 0 : h.Count(c => c == '/') + 1)..], f.Size));
            }
            return Make(own, homes.Select(h => (h.Key.Length == 0 ? "" : h.Key[(h.Key.LastIndexOf('/') + 1)..], h.Value.Select(f => (f.Raw, To: ForMod(f.Tail, f.Size), f.Size)))));
        }

        // 3. files of the game without a mod around them: all behind USRDIR/, or folders of the game's own names with at least one file it has
        var under = all.Select(f => (f, At: Array.FindIndex(f.Way, w => w.Equals("USRDIR", StringComparison.OrdinalIgnoreCase)))).Where(x => x.At >= 0 && x.At < x.f.Way.Length - 1 && GameFile(x.f.Way[(x.At + 1)..]) != null).ToList();
        if (under.Count > 0) return Make(own, under.GroupBy(x => string.Join('/', x.f.Way[..x.At]), StringComparer.OrdinalIgnoreCase).Select(g => (g.Key[(g.Key.LastIndexOf('/') + 1)..], g.Select(x => (x.f.Raw, To: GameFile(x.f.Way[(x.At + 1)..]), x.f.Size)))));
        var loose = new Dictionary<string, List<(string Raw, string? To, long Size)>>(StringComparer.OrdinalIgnoreCase); var known = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var f in all)
        {
            var at = Array.FindIndex(f.Way, 0, f.Way.Length - 1, tops.Contains); if (at < 0 || GameFile(f.Way[at..]) is not { } to) continue; var before = string.Join('/', f.Way[..at]);
            if (!loose.TryGetValue(before, out var l)) loose[before] = l = new(); l.Add((f.Raw, to, f.Size)); if (game.Paths.Contains(to[6..].ToLowerInvariant())) known.Add(before);
        }
        if (known.Count > 0) return Make(own, known.Select(k => (k[(k.LastIndexOf('/') + 1)..], loose[k].AsEnumerable())));

        // 4. single files of the game, when it has that name exactly once
        var ones = all.Where(f => single.Contains(Path.GetExtension(f.Way[^1]))).Select(f => (f, Places: game.Places(f.Way[^1]))).ToList();
        if (ones.Any(o => o.Places.Count > 1)) return new(No.Place, [], ones.First(o => o.Places.Count > 1).f.Way[^1]);
        if (ones.Any(o => o.Places.Count == 1)) return Make(own, [("", ones.Where(o => o.Places.Count == 1).Select(o => (o.f.Raw, (string?)("files/" + o.Places[0]), o.f.Size)))]);

        // 5. textures by the game's own numbers, in whatever folder
        var tex = all.Where(f => texture.IsMatch(f.Way[^1])).ToList(); if (tex.Count > 0) return Make(own, [("", tex.Select(f => (f.Raw, (string?)("textures/" + f.Way[^1]), f.Size)))]);

        // 6. for the console or its emulator
        if (all.Any(f => Path.GetExtension(f.Way[^1]).ToLowerInvariant() is ".pkg" or ".rap" or ".edat" || f.Way[^1].ToLowerInvariant() is "patch.yml" or "param.sfo" or "eboot.bin")) return new(No.Ps3, []);
        return new(No.Unknown, []);
    }

    // ------------------------------------------------------------------------------------------------------------- those with a program of their own
    /// <summary>DLLs of Windows that a program takes from its own folder first: what a mod for a finished program comes as.</summary>
    public static readonly HashSet<string> Loaded = new(StringComparer.OrdinalIgnoreCase) { "winmm.dll", "version.dll", "dxgi.dll", "dinput8.dll", "dsound.dll", "xinput1_4.dll", "xinput9_1_0.dll", "winhttp.dll" };
    /// <summary>What Calypso itself has in its folder: nothing of a package may lie over it (game/disc in such a house is a link to the player's own).</summary>
    static readonly HashSet<string> taken = new(StringComparer.OrdinalIgnoreCase) { "calypso.exe", "calypso.json", "calypso.key", "input.cfg", "input.cfg.example", "setup.json", "house.json", "ui", "game", "newcars", "othercars", "saves", "designs", "cache", "logs", "evilhd", "setup", "licenses", "updates", "calypso-update", "twistedmetal", "play.bat", "wine", "house.jpg", "house.png", ".saves" };
    static readonly Regex plays = new(@"\Aplay(?![a-z]).*\.(?:cmd|bat|exe)\z", RegexOptions.CultureInvariant | RegexOptions.IgnoreCase), notTools = new(@"\A(?:un)?(?:install|setup|restore|remove|check|update)(?![a-z])", RegexOptions.CultureInvariant | RegexOptions.IgnoreCase), tools = new("config|setting|option|edit|tool", RegexOptions.CultureInvariant | RegexOptions.IgnoreCase);
    public static bool Starts(string name) => Path.GetExtension(name).ToLowerInvariant() is ".cmd" or ".bat" or ".exe";

    static Verdict Programs(List<(string Raw, string[] Way, long Size)> all, Game game)
    {
        // whole and unchanged, or not at all
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase); var folders = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var f in all) { if (!Fine(string.Join('/', f.Way)) || !seen.Add(string.Join('/', f.Way))) return new(No.Evil, [], f.Raw); for (int i = 1; i < f.Way.Length; i++) folders.Add(string.Join('/', f.Way[..i])); }
        if (all.FirstOrDefault(f => folders.Contains(string.Join('/', f.Way))) is { Raw: not null } both) return new(No.Evil, [], both.Raw);
        if (all.Count > MostFiles || all.Sum(f => Math.Max(0, f.Size)) > MostUnpacked) return new(No.Big, []);
        bool Is(string a, string b) => a.Equals(b, StringComparison.OrdinalIgnoreCase); static string Plain(string s) => string.Concat(s.Where(char.IsLetterOrDigit)).ToLowerInvariant();
        // laid over a Calypso: only what lies beside its own files
        bool Beside() => all.All(f => !taken.Contains(f.Way[0]) && (!Is(f.Way[0], "engine") || f.Way.Length == 2 && (Loaded.Contains(f.Way[1]) || !IsProgram(f.Way[1]))) && (!Is(f.Way[0], "mods") || f.Way.Length > 2 && f.Way[1][0] is not ('_' or '.') && !f.Way[1].Contains('|') || f.Way.Length == 2 && f.Way[1].ToLowerInvariant() is not ("mods.txt" or "balance_names.csv")));
        List<Part> Parts(string before) => all.Select(f => new Part(f.Raw, before + string.Join('/', f.Way), f.Size)).ToList();
        var folder = all.Where(f => Is(f.Way[0], "mods") && f.Way.Length > 2).Select(f => f.Way[1]).Distinct(StringComparer.OrdinalIgnoreCase).ToList();

        // A. a DLL for the game's program
        if (all.Any(f => f.Way.Length == 2 && Is(f.Way[0], "engine") && Loaded.Contains(f.Way[1])))
            return Beside() ? new(No.None, [new(folder.Count == 1 ? folder[0] : "", Parts("")) { Program = new(Kind.Dll, "", folder.Select(x => "mods/" + x).ToList()) }]) : new(No.Start, []);

        // B. "Play ..." at the top, one folder down, or in mods/<its folder>
        var over = all.Any(f => f.Way.Length == 3 && Is(f.Way[0], "mods") && plays.IsMatch(f.Way[2])); var found = all.Where(f => plays.IsMatch(f.Way[^1]) && (over ? f.Way.Length == 3 && Is(f.Way[0], "mods") : f.Way.Length < 3)).ToList();
        if (found.Count > 0 && (!over || Beside()))
        {
            if (found.Any(f => !f.Way[^1].EndsWith(".exe", StringComparison.OrdinalIgnoreCase))) found.RemoveAll(f => f.Way[^1].EndsWith(".exe", StringComparison.OrdinalIgnoreCase));
            var own = found.Where(f => f.Way.Length > 1 && Plain(f.Way[^1]).Contains(Plain(f.Way[^2]))).ToList(); if (own.Count > 0) found = own;
            var before = over ? "" : "mods/";
            return new(No.None, found.OrderBy(f => f.Way[^1], StringComparer.OrdinalIgnoreCase).Take(12).Select(f => new Choice(Path.GetFileNameWithoutExtension(f.Way[^1]), Parts(before)) { Program = new(Kind.Game, before + string.Join('/', f.Way), f.Way.Length > 1 ? [before + string.Join('/', f.Way[..^1])] : []) }).ToList());
        }

        // C. a tool, and beside it a mod as every other
        var start = all.Where(f => Starts(f.Way[^1]) && !notTools.IsMatch(f.Way[^1]) && f.Way.Length < 4).ToList(); if (start.Count > 1 && start.Where(f => tools.IsMatch(f.Way[^1])).ToList() is { Count: > 0 } better) start = better;
        if (start.Count > 1 && start.Any(f => !f.Way[^1].EndsWith(".exe", StringComparison.OrdinalIgnoreCase))) start.RemoveAll(f => f.Way[^1].EndsWith(".exe", StringComparison.OrdinalIgnoreCase));
        if (start.Count == 1 && !all.Any(f => Is(f.Way[0], "engine") && f.Way.Length > 1) && Judge(all.Where(f => !IsProgram(f.Way[^1])).Select(f => (f.Raw, f.Size)), game) is { Yes: true, Choices: [var data] })
        {
            var before = Is(start[0].Way[0], "mods") ? "" : "mods/"; if (before.Length > 0 || Beside()) return new(No.None, [data with { Program = new(Kind.Tool, before + string.Join('/', start[0].Way), [], data), Parts = Parts(before) }]);
        }
        return new(No.Start, [], string.Join('/', all.First(f => IsProgram(f.Way[^1]) || Is(f.Way[0], "engine")).Way));
    }

    static bool Within(string way, string top) => way.Equals(top, StringComparison.OrdinalIgnoreCase) || way.StartsWith(top + "/", StringComparison.OrdinalIgnoreCase);
    static bool IsArchive(string n) => archives.Contains(Path.GetExtension(n).ToLowerInvariant());
    /// <summary>The place in the way where a mod begins (how many folders stand before it), or -1.</summary>
    static int Home(string[] way)
    {
        if (way[^1].Equals("balance.csv", StringComparison.OrdinalIgnoreCase)) return Array.FindIndex(way, w => w.Equals("files", StringComparison.OrdinalIgnoreCase)) < 0 ? way.Length - 1 : -1;
        for (int i = 0; i < way.Length - 1; i++)
        {
            if (way[i].Equals("files", StringComparison.OrdinalIgnoreCase) && GameFile(way[(i + 1)..]) != null) return i;
            if (way[i].Equals("textures", StringComparison.OrdinalIgnoreCase) && i == way.Length - 2 && texture.IsMatch(way[^1])) return i;
        }
        return -1;
    }
    /// <summary>"levels", "suburbs.psarc" -> "files/levels/suburbs.psarc"; null: no file a mod may bring.</summary>
    static string? GameFile(string[] way) => way.Length > 1 && tops.Contains(way[0]) && kinds.Contains(Path.GetExtension(way[^1])) && !way[^1].StartsWith("EBOOT", StringComparison.OrdinalIgnoreCase) && !way[^1].StartsWith("tmxconfig", StringComparison.OrdinalIgnoreCase) ? "files/" + string.Join('/', way) : null;
    static string? ForMod(string[] way, long size)
    {
        if (way.Length > 2 && way[0].Equals("files", StringComparison.OrdinalIgnoreCase)) return GameFile(way[1..]);
        if (way.Length == 2 && way[0].Equals("textures", StringComparison.OrdinalIgnoreCase)) return texture.IsMatch(way[1]) ? "textures/" + way[1] : null;
        if (way.Length != 1) return null; var n = way[0].ToLowerInvariant();
        return n switch { "balance.csv" or "mod.json" => size <= 1 << 20 ? n : null, "preview.jpg" or "preview.png" => size <= 8 << 20 ? n : null, _ => Path.GetExtension(n) is ".txt" or ".md" && size <= 1 << 20 && Good(way[0]) ? way[0] : null };
    }
    static Verdict Make(bool own, IEnumerable<(string Name, IEnumerable<(string Raw, string? To, long Size)> Files)> found)
    {
        var o = new List<Choice>();
        foreach (var (name, files) in found)
        {
            var parts = new List<Part>(); var seen = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var f in files)
            {
                if (f.To == null) continue; if (!Good(f.To)) return new(No.Evil, [], f.Raw);
                if (!seen.TryAdd(f.To, f.To)) return new(No.Evil, [], f.Raw);                    // twice the same, or two that differ in capitals only: on Windows one would lie over the other
                parts.Add(new(f.Raw, f.To, f.Size));
            }
            if (parts.Count > (own ? MostNames : MostFiles) || parts.Sum(p => Math.Max(0, p.Size)) > (own ? OwnUnpacked : MostUnpacked)) return new(No.Big, []);
            if (parts.Any(p => p.To.Contains('/') || p.To == "balance.csv")) o.Add(new(name, parts));
        }
        return o.Count == 0 ? new(No.Unknown, []) : new(No.None, o.OrderBy(c => c.Name, StringComparer.OrdinalIgnoreCase).Take(12).ToList());
    }

    /// <summary>A name that leads out of a folder, or could: the whole archive is refused for one.</summary>
    static bool Outside(string n) => n.Length > 1000 || n[0] == '/' || n.Contains(':') || n.Any(c => c < ' ') || n.Split('/').Any(w => w is ".." or "." or "");
    /// <summary>A name we write: plain signs only (the game cannot open others), nothing Windows reads as something else.</summary>
    static bool Good(string n) => n.Length <= MostName && n.All(c => c is >= ' ' and < (char)127 && !"<>:\"|?*\\".Contains(c)) && n.Split('/').All(w => w.Length > 0 && w[0] != ' ' && w[^1] is not (' ' or '.') && !device.IsMatch(w));

    /// <summary>A name in a package that is taken whole, with whatever letters its maker has: nothing Windows reads as something else, nothing that shows itself as another name.</summary>
    static bool Fine(string n) => n.Length <= MostName && n.All(c => c >= ' ' && !"<>:\"|?*\\\u007F".Contains(c) && char.GetUnicodeCategory(c) is not (System.Globalization.UnicodeCategory.Format or System.Globalization.UnicodeCategory.Control or System.Globalization.UnicodeCategory.PrivateUse or System.Globalization.UnicodeCategory.LineSeparator or System.Globalization.UnicodeCategory.ParagraphSeparator)) && n.Split('/').All(w => w.Length > 0 && w[0] != ' ' && w[^1] is not (' ' or '.') && !device.IsMatch(w));

    // ------------------------------------------------------------------------------------------------------------- taking it out
    public sealed class Refused(No why, string what = "", long need = 0) : IOException(why + (what.Length > 0 ? ": " + what : "")) { public readonly No Why = why; public readonly long Need = need; }

    static IEnumerable<(string, long)> Names(ZipArchive z) => z.Entries.Select(e => (e.FullName, e.Length));

    /// <summary>What the real archive holds.</summary>
    public static Verdict Look(string zip, Game game, bool own = false)
    {
        try
        {
            if (!own && new FileInfo(zip).Length > MostPacked || LongList(zip)) return new(No.Big, []);
            using var z = ZipFile.OpenRead(zip); if (z.Entries.Count > MostNames) return new(No.Big, []);
            foreach (var e in z.Entries)
            {
                var kind = e.ExternalAttributes >> 16 & 0xF000; if (kind is not (0 or 0x8000 or 0x4000)) return new(No.Evil, [], e.FullName);      // a link, a device: nothing a mod has
                if (e.IsEncrypted) return new(No.Locked, []);
            }
            return Judge(Names(z), game, own);
        }
        catch (Exception e) when (e is InvalidDataException or EndOfStreamException or NotSupportedException or ArgumentException or OverflowException) { Log.Write("mods: " + Path.GetFileName(zip) + ": " + e.Message); return new(No.Broken, []); }
    }

    /// <summary>Takes one mod out of the archive into a new folder. Throws Refused (and leaves the folder to the caller, who throws it away): what the archive says about itself is not believed.</summary>
    public static void Unpack(string zip, Choice c, string to, Action<long, long>? step = null, CancellationToken stop = default, bool own = false)
    {
        long packed = new FileInfo(zip).Length, most = Math.Min(own ? OwnUnpacked : MostUnpacked, Math.Max(16 << 20, packed * MostTimes)), all = c.Parts.Sum(p => Math.Max(0, p.Size)), done = 0;
        if (!own && packed > MostPacked || all > most || c.Parts.Count > (own ? MostNames : MostFiles)) throw new Refused(No.Big);
        var room = Free(); if (room >= 0 && room < all + Spare) throw new Refused(No.Room, "", all + Spare);
        if (Directory.Exists(to)) throw new IOException(to + " is there already"); Directory.CreateDirectory(to);
        var root = Path.GetFullPath(to) + Path.DirectorySeparatorChar; var buf = new byte[1 << 18];
        try
        {
            using var z = ZipFile.OpenRead(zip); var by = new Dictionary<string, ZipArchiveEntry>(StringComparer.Ordinal); foreach (var e in z.Entries) if (!by.TryAdd(e.FullName, e) && c.Parts.Any(p => p.From == e.FullName)) throw new Refused(No.Evil, e.FullName);
            foreach (var p in c.Parts)
            {
                stop.ThrowIfCancellationRequested(); if (!by.TryGetValue(p.From, out var e)) throw new Refused(No.Broken, p.From);
                var path = Path.GetFullPath(Path.Combine(to, p.To.Replace('/', Path.DirectorySeparatorChar))); if (!(c.Program != null ? Fine(p.To) : Good(p.To)) || !path.StartsWith(root, StringComparison.Ordinal)) throw new Refused(No.Evil, p.From);
                Directory.CreateDirectory(Path.GetDirectoryName(path)!); uint crc = 0xFFFFFFFF; long at = 0; var head = new byte[4]; int have = 0;
                using (var s = e.Open()) using (var f = new FileStream(path, Fresh()))
                    for (int n; (n = s.Read(buf)) > 0;)
                    {
                        stop.ThrowIfCancellationRequested(); if (have < 4) { for (int i = 0; i < n && have < 4;) head[have++] = buf[i++]; if (c.Program == null && Runs(head.AsSpan(0, have))) throw new Refused(No.Program, p.From); }
                        at += n; done += n; if (done > most || at > Math.Max(e.Length, 0)) throw new Refused(No.Big, p.From);
                        for (int i = 0; i < n; i++) crc = crcs[(byte)(crc ^ buf[i])] ^ crc >> 8; f.Write(buf, 0, n); step?.Invoke(done, all);
                    }
                if (at != e.Length || ~crc != e.Crc32) throw new Refused(No.Broken, p.From);
            }
        }
        catch (Exception e) when (e is InvalidDataException or EndOfStreamException or NotSupportedException) { throw new Refused(No.Broken, e.Message); }
        catch (IOException e) when (e is not Refused && Os.FullDisc(e)) { throw new Refused(No.Room, "", all + Spare); }
        catch (IOException e) when (e is not Refused && Caught(e)) { throw new Refused(No.Taken, e.Message); }
    }
    /// <summary>Windows' virus scanner has a file of it (ERROR_VIRUS_INFECTED, ERROR_VIRUS_DELETED).</summary>
    public static bool Caught(Exception e) => !Os.Linux && (e is System.ComponentModel.Win32Exception w ? w.NativeErrorCode : e.HResult & 0xFFFF) is 225 or 226;
    /// <summary>An archive whose list of names alone would fill the memory. (.NET reads the list from where the end says it begins up to the end of the file.)</summary>
    static bool LongList(string zip)
    {
        using var f = File.OpenRead(zip); var b = new byte[Math.Min(f.Length, 65557 + 20)]; f.Position = f.Length - b.Length; f.ReadExactly(b);
        for (int i = b.Length - 22; i >= 0; i--)
        {
            if (BitConverter.ToUInt32(b, i) != 0x06054B50) continue; long at = BitConverter.ToUInt32(b, i + 16);
            if (at == 0xFFFFFFFF)
            {
                if (i < 20 || BitConverter.ToUInt32(b, i - 20) != 0x07064B50) return false; var big = BitConverter.ToInt64(b, i - 12); if (big < 0 || big > f.Length - 56) return false;      // (broken: .NET says so)
                var d = new byte[56]; f.Position = big; f.ReadExactly(d); at = BitConverter.ToInt64(d, 48);
            }
            return at >= 0 && f.Length - at > 32 << 20;
        }
        return false;
    }
    static FileStreamOptions Fresh() { var o = new FileStreamOptions { Mode = FileMode.CreateNew, Access = FileAccess.Write }; if (!OperatingSystem.IsWindows()) o.UnixCreateMode = UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.GroupRead | UnixFileMode.OtherRead; return o; }
    /// <summary>The first bytes of a program or a script, whatever its name says.</summary>
    static bool Runs(ReadOnlySpan<byte> b) => b.Length > 1 && (b[0] == 'M' && b[1] == 'Z' || b[0] == '#' && b[1] == '!' || b.Length > 3 && b[0] == 0x7F && b[1] == 'E' && b[2] == 'L' && b[3] == 'F');
    /// <summary>Bytes free where this lies, -1: nobody knows (a network folder).</summary>
    public static long Free()
    {
#if UPDATE_TEST
        if (long.TryParse(Environment.GetEnvironmentVariable("CALYPSO_GB_FREE"), out var made)) return made;
#endif
        try { return Os.Drive(Paths.Root).AvailableFreeSpace; } catch (Exception) { return -1; }
    }
    static readonly uint[] crcs = Enumerable.Range(0, 256).Select(i => { var c = (uint)i; for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? 0xEDB88320 ^ c >> 1 : c >> 1; return c; }).ToArray();
}
