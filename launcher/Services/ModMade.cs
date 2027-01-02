// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Globalization;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>
/// For which Calypso is a mod's file made? Asked of the file itself, so that nobody has to touch a table when its maker brings a newer one. The best word first:
///   1. what lies in the package: the number of a game code, or the checksum of one of our programs, that it looks for; then the version its programs, scripts and settings name; then its readme;
///   2. the file's own name and line at GameBanana ("...calypso-117.zip"), then the mod's page;
///   3. the day it was put there, against the days our versions came out.
/// Of several versions the newest counts, and none that was not out yet on that day. Where nothing asks for exactly one version, the newest with the same game code is as good, and that is mostly the one that is here. Before the package is loaded only 2 and 3 are known (ModShop.Program), after that all of it (Look).
/// </summary>
public static class ModMade
{
    /// <summary>A version of ours. Out: when everybody could have it (0: not known here). Prints: the checksums of its launcher and its game program. Cars: the checksum of its pack of new cars, and its size.</summary>
    public sealed record Row(string Version, string Id, string Cars, long CarsBytes, long Out, string[] Prints);
    static long At(string t) => DateTimeOffset.Parse(t, CultureInfo.InvariantCulture, DateTimeStyles.AssumeUniversal).ToUnixTimeSeconds();
    /// <summary>The versions that were out before this launcher was made. When the number is raised, the one that was public until then gets its line here (all of it stands in its engine\release.json, the day at its release). The one that is here, and those whose release.json is kept, are known
    /// without it: a line that was forgotten costs only the day. The release of each of them has to stay on GitHub (OldRelease.cs).</summary>
    static readonly Row[] table =
    [
        new("1.1.7", "70cea7f18fc13057", "3e3978959ccb84ec0d65f8cb858c1f455412610869b865ab8973551481cce4f1", 213_104_919, At("2026-12-28T01:00:00Z"), ["7ff9fa5ed53dafd9309c4a928e2856789f32fa1ae8ca4ff8795aa4ef2e6666c5", "a02b1c6093e4f546d9eac7b4c3173c96b85dbbdc1299cfbb45036a6a872b8eb9"]),
        new("1.1.8", "7afb424d31b9260d", "bcd2d1b52cd082cb547ee8c98bd5af494a65fdf70b5ea007437f2e4b2859df19", 503_083_054, At("2026-12-31T01:13:00Z"), ["cace8c6d415699ae55ddc370d9bf7b6f558cdbe7113b329357971031a5f9aaff", "998e1ba97ddd13883f31ad85e5da86f275f071e435d79852e5441b085e429cde"]),
        new("1.1.9", "7afb424d31b9260d", "bcd2d1b52cd082cb547ee8c98bd5af494a65fdf70b5ea007437f2e4b2859df19", 503_083_054, At("2026-12-31T11:17:00Z"), ["7274ae6f3151f9dda91d0e4f75cc9f64cc94498a2a34927339cdb55c623c88cb", "4d3f569ed550eed62a14a381717d5ff7e32dd63064a1ea82c0be376a607f0b0a"]),
        new("1.1.10", "7afb424d31b9260d", "bcd2d1b52cd082cb547ee8c98bd5af494a65fdf70b5ea007437f2e4b2859df19", 503_083_054, At("2027-01-01T03:01:00Z"), ["cbf514ab98213df682efd73a780d2762708a570478f99f2ede3754a861b050dc", "0ce98e68326e3e867f9c6e19be8ae631956a9b2b517461ac4a6b719cbf6e5f78"]),
        new("1.1.11", "7afb424d31b9260d", "bcd2d1b52cd082cb547ee8c98bd5af494a65fdf70b5ea007437f2e4b2859df19", 503_083_054, At("2027-01-01T09:42:00Z"), ["c4dfb85685440a8668bc401e70238da59a0b39073a744102d7693afd3be3bf32", "c20d6c53039b9e087d6ec608d1bf954a6a4892e909e769a484e60788f0904489"]),
        new("1.1.12", "7afb424d31b9260d", "57ce515add026826cdf3822bcd38ae2a6976ed16c1161ddd37989f9b15110ee7", 509_931_031, At("2027-01-02T01:21:00Z"), ["21843433e0eee14864420cf048a82ab6817f45eda20422172794c0d7ef97f10d", "4d7737a50c261ac920f87237de609294f81b49e3a5fadfdf686fbb77aec29a62"]),
    ];
    /// <summary>The oldest that a mod with a program can be put in for: before it there was no such mod.</summary>
    public static string Oldest => table[0].Version;
    /// <summary>The day this launcher was built: the version it came with was not out before.</summary>
    static readonly long built = DateTimeOffset.TryParse(typeof(ModMade).Assembly.GetCustomAttributes<AssemblyMetadataAttribute>().FirstOrDefault(a => a.Key == "Built")?.Value, CultureInfo.InvariantCulture, DateTimeStyles.AssumeUniversal, out var t) ? t.ToUnixTimeSeconds() : 0;

    static readonly object gate = new(); static List<Row> known = []; static string knownFor = ""; static long knownAt; static readonly Dictionary<int, Found> found = new();
    /// <summary>All that are known here, up to the one that is here, the oldest first. What a release.json on this PC says goes before the table.</summary>
    public static IReadOnlyList<Row> Known()
    {
        var here = Updater.Installed ?? ""; lock (gate) if (knownFor == here && known.Count > 0 && Environment.TickCount64 - knownAt < 5000) return known;
        var all = table.ToDictionary(r => r.Version); foreach (var r in ModHouse.Releases()) all[r.Version] = r with { Out = all.TryGetValue(r.Version, out var was) ? was.Out : r.Version == here ? built : 0 };
        var l = all.Values.Where(r => UpdateList.Number(r.Version) != null && !UpdateList.Newer(r.Version, here) && !UpdateList.Newer(Oldest, r.Version)).OrderBy(r => UpdateList.Number(r.Version)!.Value).ToList(); lock (gate) { known = l; knownFor = here; knownAt = Environment.TickCount64; } return l;
    }
    public static Row? Of(string version) => Known().LastOrDefault(r => r.Version == version);
    /// <summary>The first version with that game code, "" for one that is not ours.</summary>
    public static string First(string id) => Known().FirstOrDefault(r => r.Id.Equals(id, StringComparison.OrdinalIgnoreCase))?.Version ?? "";

    /// <summary>What was found. Ids, Prints: game codes, and versions by the checksum of their programs. Runs: versions that something names which runs or is read by a program. Says: those in words for people.</summary>
    sealed class Found { public readonly HashSet<string> Ids = [], Prints = [], Runs = [], Says = []; }

    /// <summary>The version, and what says so (for the log).</summary>
    public static (string Version, string Why) For(ModPack.Kind kind, GameBanana.Entry m, GameBanana.Pack f, IEnumerable<string> names)
    {
        var k = Known(); if (k.Count == 0) return (Updater.Installed ?? Oldest, "nothing else is known"); Found? inside; lock (gate) inside = found.GetValueOrDefault(f.Id); bool own = kind != ModPack.Kind.Dll;      // own: a program of the maker's, that may look at everything. A DLL is loaded by our game, and one with the same game code is as good
        Row Newest(string id) => k.Last(r => r.Id == id); bool Out(Row r) => r.Out <= f.Date;
        string[] mine = [f.Version, m.Version]; var file = new HashSet<string>(); var page = new HashSet<string>(); Name(f.Name, k, mine, file); foreach (var n in names) if (ModPack.IsProgram(n)) Name(Path.GetFileName(n), k, mine, file); Numbers(f.Text, true, k, mine, file); Numbers(m.Name + ".\n" + m.Full, true, k, mine, page);
        if (inside != null)
        {
            if (k.LastOrDefault(r => inside.Prints.Contains(r.Version) || inside.Ids.Contains(r.Id)) is { } c)
            {
                var same = k.Where(r => r.Id == c.Id).ToList(); if (same.LastOrDefault(r => inside.Prints.Contains(r.Version)) is { } p) return (p.Version, "it looks for that one's programs");
                if ((same.LastOrDefault(r => inside.Runs.Contains(r.Version)) ?? (own ? same.LastOrDefault(r => inside.Says.Contains(r.Version) || file.Contains(r.Version) || page.Contains(r.Version)) : null)) is { } n) return (n.Version, "its game code is in the package, and " + n.Version + " is named"); return (Newest(c.Id).Version, "its game code is in the package");
            }
            if (k.LastOrDefault(r => inside.Runs.Contains(r.Version) && Out(r)) is { } a) return (a.Version, "its programs name it"); if (k.LastOrDefault(r => inside.Says.Contains(r.Version) && Out(r)) is { } b) return (own ? b.Version : Newest(b.Id).Version, "its readme names " + b.Version);
        }
        if (k.LastOrDefault(r => file.Contains(r.Version) && Out(r)) is { } x) return (own ? x.Version : Newest(x.Id).Version, "its name says " + x.Version); if (k.LastOrDefault(r => page.Contains(r.Version) && Out(r)) is { } y) return (own ? y.Version : Newest(y.Id).Version, "its page says " + y.Version);
        int i = Math.Max(0, k.ToList().FindLastIndex(r => r.Out > 0 && r.Out <= f.Date)); while (i + 1 < k.Count && k[i + 1].Out == 0) i++; return (Newest(k[i].Id).Version, "it was put up when " + k[i].Version + " was the newest");
    }

    // ------------------------------------------------------------------------------------------------------------- looking into it
    static readonly HashSet<string> binary = new(StringComparer.OrdinalIgnoreCase) { ".exe", ".dll", ".pyd", ".com", ".scr", ".so", ".ocx", ".pyc", ".elf", ".asi" }, settings = new(StringComparer.OrdinalIgnoreCase) { ".json", ".ini", ".cfg", ".toml", ".yml", ".yaml", ".xml" }, words = new(StringComparer.OrdinalIgnoreCase) { ".txt", ".md", "" };
    const int MostBinary = 128 << 20, MostText = 4 << 20; const long MostAll = 512 << 20;
    /// <summary>Reads what may say it in the unpacked package (nothing of it is started or changed). names count from `dir`. Kept for this file as long as the launcher runs.</summary>
    public static void Look(GameBanana.Entry? m, int file, string dir, IEnumerable<string> names)
    {
        var k = Known(); var o = new Found(); var l = names.Where(n => !foreign.IsMatch(n)).ToList(); var mine = new List<string>(); if (m != null) mine.AddRange(m.Files.Where(f => f.Id == file).Select(f => f.Version).Append(m.Version)); long all = 0;
        foreach (var n in l.Where(n => Path.GetFileName(n).Equals("mod.json", StringComparison.OrdinalIgnoreCase))) if (Text(dir, n, MostText) is { } j && Regex.Match(j, "\"version\"\\s*:\\s*\"([^\"]{1,40})\"", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant) is { Success: true } v) mine.Add(v.Groups[1].Value);
        foreach (var n in l)
        {
            var e = Path.GetExtension(n); bool bin = binary.Contains(e), run = bin || ModPack.IsProgram(n) || settings.Contains(e) && !Path.GetFileName(n).Equals("mod.json", StringComparison.OrdinalIgnoreCase); if (!run && !settings.Contains(e) && !words.Contains(e)) continue;
            if (Text(dir, n, bin ? MostBinary : MostText) is not { } s) continue; if ((all += s.Length) > MostAll) break; if (!bin) s = s.Replace("\0", "");
            foreach (var r in k)
            {
                if (r.Id.Length > 0 && Has(s, r.Id, bin)) o.Ids.Add(r.Id); if (r.Prints.Any(p => Has(s, p, bin) || Has(s, p.ToUpperInvariant(), bin))) o.Prints.Add(r.Version);
                if (bin && !mine.Any(x => x.Contains(r.Version, StringComparison.Ordinal)) && Wide(s, r.Version)) o.Runs.Add(r.Version);
            }
            Numbers(s, !run, k, mine, run ? o.Runs : o.Says);
        }
        lock (gate) found[file] = o;
    }
    /// <summary>Licences of others and lists of their parts: full of numbers of other things.</summary>
    static readonly Regex foreign = new(@"(?:\A|/)[^/]*(?:licen[cs]e|credits|third.?party)[^/]*(?:/|\z)", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
    static string? Text(string dir, string name, int most) { try { var f = new FileInfo(Path.Combine(dir, Os.Native(name))); return f.Exists && f.Length > 0 && f.Length <= most ? Encoding.Latin1.GetString(File.ReadAllBytes(f.FullName)) : null; } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + name + ": " + e.Message); return null; } }
    static string Spread(string s) => string.Concat(s.Select(c => c + "\0"));      // (how Windows' programs keep words)
    static bool Has(string s, string what, bool bin) => s.Contains(what, StringComparison.Ordinal) || bin && s.Contains(Spread(what), StringComparison.Ordinal);
    static bool Wide(string s, string version)
    {
        var w = Spread(version); for (int i = s.IndexOf(w, StringComparison.Ordinal); i >= 0; i = s.IndexOf(w, i + 1, StringComparison.Ordinal)) if (!(i > 1 && (char.IsAsciiDigit(s[i - 2]) || s[i - 2] == '.')) && !(i + w.Length < s.Length && char.IsAsciiDigit(s[i + w.Length]))) return true; return false;
    }

    static readonly Regex ours = new(@"calypso[^0-9\n]{0,24}\z", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant), not = new(@"\b(?:not|never|cannot|no longer|(?:ca|do|does|wo|is)n['\u2019]?t)\b[^.,:!?;\n]{0,40}\z", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant), notAfter = new(@"\A[^.!?;\n]{0,12}\b(?:(?:is|are|was|does|will|can) ?not|(?:ca|do|does|wo|is)n['\u2019]?t)\b", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
    /// <summary>The numbers of ours in a text. Not: a part of a longer number, the mod's own version (unless Calypso stands before it), a part of something else ("either-1.1.7"), and in words for people one that it is not for.</summary>
    static void Numbers(string s, bool people, IReadOnlyList<Row> k, IReadOnlyList<string> mine, HashSet<string> to)
    {
        foreach (var v in k.Select(r => r.Version))
            for (int i = s.IndexOf(v, StringComparison.Ordinal); i >= 0; i = s.IndexOf(v, i + 1, StringComparison.Ordinal))
            {
                int end = i + v.Length; if (i > 0 && (char.IsAsciiDigit(s[i - 1]) || s[i - 1] == '.') || end < s.Length && (char.IsAsciiDigit(s[end]) || s[end] == '.' && end + 1 < s.Length && char.IsAsciiDigit(s[end + 1]))) continue;
                var before = s[Math.Max(0, i - 60)..i]; if (!ours.IsMatch(before) && (i > 1 && s[i - 1] == '-' && char.IsAsciiLetterOrDigit(s[i - 2]) || mine.Any(x => x.Contains(v, StringComparison.Ordinal)))) continue;
                if (people && (not.IsMatch(before) || notAfter.IsMatch(s[end..Math.Min(s.Length, end + 40)]))) continue; to.Add(v); break;
            }
    }
    /// <summary>In the name of a file the points may be missing: "...117.zip", "Cars1_1_8.exe".</summary>
    static void Name(string name, IReadOnlyList<Row> k, IReadOnlyList<string> mine, HashSet<string> to)
    {
        foreach (var v in k.Select(r => r.Version))
            foreach (Match x in Regex.Matches(name, "(?<![0-9])" + v.Replace(".", "[._-]?") + "(?![0-9])", RegexOptions.CultureInvariant)) if (ours.IsMatch(name[..x.Index]) || !mine.Any(y => y.Contains(v, StringComparison.Ordinal))) to.Add(v);
    }
}
