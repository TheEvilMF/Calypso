using System.Globalization;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace Calypso;

/// <summary>
/// Before a mod's program is started: what Calypso is, and what is the player's, is written down and copied to a place outside its folder (%LOCALAPPDATA%\Calypso\before_mod\&lt;this Calypso&gt;\&lt;time&gt;). When that program has ended, all of it is looked at
/// once more: what it changed of Calypso's own (the program, the settings, the keys on the buttons, the list of mods, the player's key file, the paint jobs) is put back; the save is only compared, the player is asked. The last three are kept, and what was
/// put back lies in "changed" there, too: nothing is lost. What is too big for a copy is known by its size and time: what a mod has changed of the game's own files is taken away and made or copied anew by the setup, of the Evil HD pack and of the other mods the player is told.
/// The bytes of the player's key lie there only as long as the mod runs (NoKey). What the launcher itself writes meanwhile (Wrote) counts as his.
/// </summary>
public sealed class ModSafe
{
    /// <summary>Files: name -> checksum, a copy lies in files\. Seen: name -> size and time, too big for a copy. Around: what lay beside the program (a DLL that is new there would be loaded by our game). Disc: the files
    /// of the disc and of the game's update as in Seen, by their names below game\disc. Others: the same for the Evil HD pack and the other mods.</summary>
    sealed record Note(string Root, int Mod, SortedDictionary<string, string> Files, SortedDictionary<string, string> Seen, List<string> Around, SortedDictionary<string, string> Disc, SortedDictionary<string, string> Others);
    readonly Note note; readonly string dir; readonly object gate = new();
    ModSafe(Note n, string d) { note = n; dir = d; }

    static string Home
    {
        get
        {
            var at = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
#if UPDATE_TEST
            if (Environment.GetEnvironmentVariable("CALYPSO_SAFE") is { Length: > 0 } t) at = t;
#endif
            var root = Path.GetFullPath(Paths.Root); return Path.Combine(at, "Calypso", "before_mod", Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(Os.Linux ? root : root.ToUpperInvariant())))[..8]);
        }
    }
    static string Copies => Path.Combine(Home, "files");
    static string Full(string p) => Path.Combine(Paths.Root, Os.Native(p));
    static readonly JsonSerializerOptions json = new() { WriteIndented = true };

    // the player's own, by name; saves/ and designs/ as a whole
    static readonly string[] his = ["Calypso.json", "input.cfg", "setup.json", "calypso.key", "mods/mods.txt", "mods/balance_names.csv"];
    static bool Save(string p) => p.StartsWith("saves/", StringComparison.Ordinal);
    /// <summary>Of Calypso's own files those with a copy: all but what nobody can do harm with, or what is too big (the compiler, the pack of cars, the upscalers).</summary>
    static bool Copied(string p, long bytes) => bytes < 45 << 20 && !p.StartsWith("engine/kit/rust/", StringComparison.Ordinal) && !p.StartsWith("engine/kit/clang/", StringComparison.Ordinal) && !p.StartsWith("engine/kit/own/", StringComparison.Ordinal) && !p.StartsWith("licenses/", StringComparison.Ordinal);
    static string Mark(FileInfo f) => f.Exists ? f.Length + ":" + f.LastWriteTimeUtc.Ticks : "";
    static IEnumerable<string> Beside()
    {
        foreach (var f in Directory.GetFiles(Paths.Root)) if (ModPack.IsProgram(f)) yield return Path.GetFileName(f);
        foreach (var d in new[] { "engine", "ui" }) if (Directory.Exists(Full(d))) foreach (var f in Directory.GetFiles(Full(d))) yield return d + "/" + Path.GetFileName(f);
    }
    /// <summary>What the setup has copied from the disc, and the game's update. (Our game itself writes nothing in there; folders with other names may be the work of a game that runs.)</summary>
    static IEnumerable<(string Name, FileInfo File)> Disc()
    {
        var at = new DirectoryInfo(Paths.VfsRoot); if (!at.Exists) yield break;
        foreach (var f in at.EnumerateFiles("PS3_*")) yield return (f.Name, f);
        foreach (var d in at.EnumerateDirectories("PS3_*")) if (!Links.Is(d.FullName)) foreach (var x in Links.Below(d.FullName, d.Name + "/")) yield return x;
        foreach (var x in Links.Below(Path.Combine(at.FullName, "game", "BCUS98106"), "game/BCUS98106/")) yield return x;
    }
    static IEnumerable<(string Name, FileInfo File)> Others()
    {
        foreach (var x in Links.Below(Paths.EvilHdPack, "evilhd/pack/")) yield return x; if (!Directory.Exists(Mods.Dir)) yield break;
        foreach (var d in Directory.GetDirectories(Mods.Dir)) if (Path.GetFileName(d) is var n && n[0] is not ('_' or '.') && !Links.Is(d)) foreach (var x in Links.Below(d, "mods/" + n + "/")) if (!x.Name.Contains("/.calypso/", StringComparison.Ordinal)) yield return x;
    }
    static SortedDictionary<string, string> Marks(IEnumerable<(string Name, FileInfo File)> l) { var d = new SortedDictionary<string, string>(StringComparer.Ordinal); foreach (var (n, f) in l) d[n] = Mark(f); return d; }

    /// <summary>Everything is written down and copied. Its place: what Again() needs after a new start of the launcher.</summary>
    public static ModSafe Make(int mod, Action<long, long> step, CancellationToken c)
    {
        Directory.CreateDirectory(Copies); var files = new SortedDictionary<string, string>(StringComparer.Ordinal); var seen = new SortedDictionary<string, string>(StringComparer.Ordinal);
        var ours = UpdateFiles(); long all = ours.Sum(o => Copied(o.Name, o.Bytes) ? o.Bytes : 0), done = 0;
        void Take(string p) { var f = new FileInfo(Full(p)); if (!f.Exists) return; var sha = Updater.Sha(f.FullName); files[p] = sha; Store(f.FullName, sha); }
        foreach (var (p, bytes) in ours) { c.ThrowIfCancellationRequested(); if (Copied(p, bytes)) { Take(p); step(done += bytes, all); } else seen[p] = Mark(new FileInfo(Full(p))); }
        Take("engine/release.json"); foreach (var p in his) Take(p); foreach (var d in new[] { "saves", "designs" }) foreach (var (n, _) in Links.Below(Full(d))) { c.ThrowIfCancellationRequested(); Take(d + "/" + n); }
        foreach (var d in new[] { "newcars", "othercars", "game/code", "game/program" }) foreach (var (n, f) in Links.Below(Full(d))) if (n != ".lock") seen[d + "/" + n] = Mark(f);
        var at = Path.Combine(Home, DateTime.Now.ToString("yyyy-MM-dd HH-mm-ss", CultureInfo.InvariantCulture) + " " + mod); var s = new ModSafe(new(Paths.Root, mod, files, seen, Beside().ToList(), Marks(Disc()), Marks(Others())), at); Directory.CreateDirectory(at); s.Keep(); Less(); return s;
    }
    static List<(string Name, long Bytes)> UpdateFiles()
    {
        try { return System.Text.Json.Nodes.JsonNode.Parse(File.ReadAllText(Full("engine/release.json")))!["files"]!.AsObject().Where(f => UpdateList.Ours(f.Key)).Select(f => (f.Key, f.Value![0]!.GetValue<long>())).ToList(); }
        catch (Exception e) when (e is JsonException or InvalidOperationException or NullReferenceException) { throw new IOException("engine/release.json cannot be read"); }
    }
    static void Store(string from, string sha) { var to = Path.Combine(Copies, sha); if (File.Exists(to)) return; File.Copy(from, to + ".new", true); if (!Os.Linux) File.SetAttributes(to + ".new", FileAttributes.Normal); File.Move(to + ".new", to, true); }
    void Keep() => SafeFile.Put(Path.Combine(dir, "list.json"), Encoding.UTF8.GetBytes(JsonSerializer.Serialize(note, json)));
    /// <summary>Only the last three stay, and the copies they name.</summary>
    static void Less()
    {
        try
        {
            var all = Directory.GetDirectories(Home).Where(d => File.Exists(Path.Combine(d, "list.json"))).OrderDescending(StringComparer.Ordinal).ToList(); foreach (var d in all.Skip(3)) Links.Gone(d);
            var used = all.Take(3).SelectMany(d => Read(d)?.Files.Values.ToList() ?? []).ToHashSet(); foreach (var f in Directory.GetFiles(Copies)) if (!used.Contains(Path.GetFileName(f))) File.Delete(f);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + e.Message); }
    }
    static Note? Read(string d) { try { return JsonSerializer.Deserialize<Note>(File.ReadAllText(Path.Combine(d, "list.json"))); } catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException) { return null; } }
    public string Place => Path.GetFileName(dir);
    /// <summary>One that was made before the launcher was closed.</summary>
    public static ModSafe? Again(string place) => place.Length is > 0 and < 60 && place.IndexOfAny(['/', '\\', ':']) < 0 && Read(Path.Combine(Home, place)) is { } n && n.Root.Equals(Paths.Root, Os.Linux ? StringComparison.Ordinal : StringComparison.OrdinalIgnoreCase) ? new(n, Path.Combine(Home, place)) : null;

    /// <summary>The launcher itself has written (or taken away) one of these while the mod runs: from now on this is how it has to be.</summary>
    public void Wrote(string path)
    {
        var p = Path.GetRelativePath(Paths.Root, path).Replace('\\', '/'); if (p.StartsWith("mods/", StringComparison.OrdinalIgnoreCase) && !File.Exists(path)) lock (gate) foreach (var n in note.Others.Keys.Where(n => n.StartsWith(p + "/", StringComparison.OrdinalIgnoreCase)).ToList()) note.Others.Remove(n);      // (a mod's folder that he has taken away, or that a newer one replaces)
        if (!his.Contains(p, StringComparer.OrdinalIgnoreCase) && !p.StartsWith("designs/", StringComparison.OrdinalIgnoreCase)) return;
        lock (gate) try { if (File.Exists(path)) { var sha = Updater.Sha(path); Store(path, sha); note.Files[p] = sha; } else note.Files.Remove(p); Keep(); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + e.Message); }
    }

    /// <summary>What is different now. Back: names of Calypso's own files that were put back. Parts: one that has no copy was changed or taken away. Game: the disc's files, the game's code or the cars: the setup makes them anew (Disc: from his own disc). Save: the player is asked. Others: what else, in words.</summary>
    public sealed record Found(List<string> Back, bool Parts, bool Game, bool Disc, bool Save, string Others);
    public Found Compare()
    {
        var back = new List<string>(); bool parts = false, game = false, disc = false, save = false; var others = new List<string>();
        lock (gate)
        {
            foreach (var (p, sha) in note.Files.ToList())
            {
                var f = Full(p); string now; try { now = File.Exists(f) ? Updater.Sha(f) : ""; } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + p + ": " + e.Message); continue; }
                if (now == sha) continue; if (Save(p)) { save = true; continue; }
                try { Aside(p, false); Put(p, sha); back.Add(p); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + p + " could not be put back: " + e.Message); parts = true; }
            }
            foreach (var p in his) if (!note.Files.ContainsKey(p) && p is not ("mods/balance_names.csv" or "calypso.key") && File.Exists(Full(p))) { Aside(p); back.Add(p); }      // (one there was none of before)
            foreach (var p in Beside().Except(note.Around, StringComparer.OrdinalIgnoreCase).ToList()) { Aside(p); back.Add(p); }                                                                      // (a new DLL beside our game)
            if (!save) save = Links.Below(Full("saves")).Any(x => !note.Files.ContainsKey("saves/" + x.Name));
            foreach (var (p, mark) in note.Seen)
            {
                if (Mark(new FileInfo(Full(p))) == mark) continue; Log.Write("mods: " + p + " is different"); if (!p.StartsWith("newcars/", StringComparison.Ordinal) && !p.StartsWith("othercars/", StringComparison.Ordinal) && !p.StartsWith("game/", StringComparison.Ordinal)) { parts = true; continue; }
                game = true; try { File.Delete(Full(p)); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + e.Message); }      // (made here: what is missing is made anew, of one that is there and as long as before the setup would not see it)
            }
            var now2 = Marks(Disc()); var lost = note.Disc.Where(d => !now2.TryGetValue(d.Key, out var m) || m != d.Value).Select(d => d.Key).ToList(); var more = now2.Keys.Where(n => !note.Disc.ContainsKey(n)).ToList();
            foreach (var p in lost.Take(20)) Log.Write("mods: of the disc: " + p + " is different"); foreach (var p in more) Foreign(p);
            if (lost.Count > 0) { game = true; disc = PlayerSetup.Struck(lost); }
            var now3 = Marks(Others()); var changed = note.Others.Where(o => !now3.TryGetValue(o.Key, out var m) || m != o.Value).Select(o => o.Key).ToList(); foreach (var p in changed.Take(20)) Log.Write("mods: " + p + " is different");
            if (changed.Count(p => p.StartsWith("evilhd/", StringComparison.Ordinal)) is > 0 and var hd) others.Add(hd == 1 ? "1 texture of Evil HD" : hd.ToString("N0", CultureInfo.InvariantCulture) + " textures of Evil HD");
            others.AddRange(changed.Where(p => p.StartsWith("mods/", StringComparison.Ordinal)).Select(p => p.Split('/')[1]).Distinct().Take(4).Select(m => "the mod " + (Mods.Named(m) ?? m)));
        }
        foreach (var p in back) Log.Write("mods: put back: " + p); if (save) Log.Write("mods: the save is different"); return new(back, parts, game, disc, save, string.Join(", ", others));
    }
    /// <summary>A file that was not among the disc's: out of there, it is not the player's.</summary>
    void Foreign(string p)
    {
        try { var to = Path.Combine(dir, "changed", "game", "disc", Os.Native(p)); Directory.CreateDirectory(Path.GetDirectoryName(to)!); File.Move(Path.Combine(Paths.VfsRoot, Os.Native(p)), to, true); Log.Write("mods: not of the disc, taken out: " + p); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + p + ": " + e.Message); }
    }
    /// <summary>The bytes of the player's key are not kept: they lie in the safe place only while a mod runs.</summary>
    public static void NoKey()
    {
        try
        {
            if (!Directory.Exists(Home)) return; if (File.Exists(Full("calypso.key"))) File.Delete(Path.Combine(Copies, Updater.Sha(Full("calypso.key"))));
            foreach (var d in Directory.GetDirectories(Home)) File.Delete(Path.Combine(d, "changed", "calypso.key"));
        }
        catch (DirectoryNotFoundException) { }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + e.Message); }
    }
    /// <summary>As the mod left it, out of the way: into the safe place.</summary>
    void Aside(string p, bool away = true) { var f = Full(p); if (!File.Exists(f)) return; var to = Path.Combine(dir, "changed", Os.Native(p)); Directory.CreateDirectory(Path.GetDirectoryName(to)!); File.Copy(f, to, true); if (away) File.Delete(f); }
    void Put(string p, string sha) { var from = Path.Combine(Copies, sha); if (Updater.Sha(from) != sha) throw new IOException("the copy is not as it was"); var to = Full(p); Directory.CreateDirectory(Path.GetDirectoryName(to)!); File.Copy(from, to + ".back", true); File.Move(to + ".back", to, true); }

    /// <summary>YES: the save is again as it was before the mod. What the mod made of it lies in "changed" of the safe place.</summary>
    public void SaveBack()
    {
        lock (gate)
        {
            foreach (var (n, _) in Links.Below(Full("saves")).ToList()) if (!note.Files.TryGetValue("saves/" + n, out var sha) || Updater.Sha(Full("saves/" + n)) != sha) Aside("saves/" + n);
            foreach (var (p, sha) in note.Files.Where(f => Save(f.Key))) if (!File.Exists(Full(p))) Put(p, sha);
        }
        Log.Write("mods: the save from before is back");
    }
}
