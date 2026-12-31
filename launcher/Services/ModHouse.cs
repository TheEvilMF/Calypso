// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Diagnostics;
using System.Globalization;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>
/// A mod that brings its own program gets a house: mods\_play\&lt;its number at GameBanana&gt;\, a small whole Calypso of its own, of the version the mod is made for, with the package lying in it exactly as its maker packed it. His program finds there
/// all it looks for (the program, the list of versions, the other cars, the disc), and what it changes is the house's and not ours. What a program may write into is copied; the big files the houses share are second names of one copy that belongs to them all
/// and never of ours (_big, Links.cs): one that writes into its own folder can not reach our game. The disc's folder and the Evil HD pack are links to ours (ModSafe.cs looks at them afterwards). It is no cage: a program can do what the player can. Nothing of a package is changed, repaired or started here (ModProgram.cs starts it when the player presses PLAY).
///   mods\_play\&lt;number&gt;\       the house, whole or not there: built as _new, then renamed; house.json says whose it is
///   mods\_play\_&lt;version&gt;\     what is kept of a version that was replaced by an update (Keep), so that mods made for exactly that one can still be put in place; no house has a second name of anything in it
///   mods\_play\_big\            the big files of the houses, each under its checksum; goes with the last house that uses it
///   mods\_play\_make\           where the game code of an older version is made, with that version's own tools (Code); it goes when it is done, or a week after it was left
///   mods\_play\_old\            what is on its way out
/// </summary>
public static class ModHouse
{
    /// <summary>Asked: when the player said yes to its program. Programs: the package's files that are one, with their sizes. Data: for a tool, which of its files are the mod in mods\, from -> to. Rule: 1, its Version comes from the file (ModMade.cs); 0, a launcher up to 1.1.8 has put it in, which gave some mods always the same version. Big: its second names of files in _big: name -> checksum, and size and time as they were then.</summary>
    public sealed record House(ModPack.Kind Kind, string Play, string[] Mods, string Version, long Asked, SortedDictionary<string, long> Programs, string[][]? Data = null, SortedDictionary<string, string[]>? Big = null, int Rule = 0);
    sealed record Note(Mods.Origin Origin, House House);
    static readonly JsonSerializerOptions json = new() { PropertyNamingPolicy = JsonNamingPolicy.CamelCase, WriteIndented = true };

    public static string Dir => Path.Combine(Mods.Dir, "_play");
    public static string Of(int mod) => Path.Combine(Dir, mod.ToString(CultureInfo.InvariantCulture));
    static string Kept(string version) => Path.Combine(Dir, "_" + version);
    static string New => Path.Combine(Dir, "_new"); static string Old => Path.Combine(Dir, "_old"); static string Big => Path.Combine(Dir, "_big"); static string Making => Path.Combine(Dir, "_make");
    static readonly object gate = new();

    // ------------------------------------------------------------------------------------------------------------- what is there
    /// <summary>Those that are here, as the pages show them.</summary>
    public static List<Mods.Mod> List()
    {
        var l = new List<Mods.Mod>(); if (!Directory.Exists(Dir)) return l;
        foreach (var d in Directory.GetDirectories(Dir))
        {
            if (!int.TryParse(Path.GetFileName(d), NumberStyles.None, CultureInfo.InvariantCulture, out var n) || n is <= 0 or > 999_999_999) continue; var picture = new[] { "house.jpg", "house.png" }.FirstOrDefault(p => File.Exists(Path.Combine(d, p)));
            if (Read(d) is { } x) l.Add(new("_play/" + n, x.Origin.Name, x.Origin.Author, x.Origin.Version, x.Origin.Text ?? "", 0, 0, false, false, picture) { From = x.Origin, House = x.House });
            else l.Add(new("_play/" + n, "Mod " + n, "", "", "", 0, 0, false, false, picture) { From = new(n, 0, "", "", "", "", 0, 0, 0, "Mod " + n, "", "", "", ""), House = new(ModPack.Kind.Game, "?", [], "", 0, new()) });      // (its note is gone: it can only be removed)
        }
        return l;
    }
    static Note? Read(string dir)
    {
        try { var f = new FileInfo(Path.Combine(dir, "house.json")); return f.Exists && f.Length < 4 << 20 && JsonSerializer.Deserialize<Note>(File.ReadAllText(f.FullName), json) is { Origin.Mod: > 0, House: not null } n ? n : null; }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException or NotSupportedException) { return null; }
    }
    /// <summary>The button to press first, as long as it was not used ("": PLAY), and whether something is missing that the game writes in its first match (ModRecipes.cs).</summary>
    public static string First(int mod) { var f = ModRecipes.Of(mod, 0).First; return f.Label.Length > 0 && !File.Exists(Path.Combine(Of(mod), Os.Native(f.Until))) ? f.Label : ""; }
    /// <summary>Where it is in the game, or what to do first; once that was done, another word.</summary>
    public static string How(int mod) { var r = ModRecipes.Of(mod, 0); return r.First.Label.Length > 0 && First(mod).Length == 0 ? $"{r.First.Label} changes it again, for the next Play." : r.How; }
    public static bool Needs(int mod) { var n = ModRecipes.Of(mod, 0).Needs; return n.Length > 0 && !File.Exists(Path.Combine(Mods.Dir, n)); }
    public static Mods.Mod? Find(int mod) => List().FirstOrDefault(m => m.Number == mod);
    /// <summary>A program of the package that is not there any more: its name.</summary>
    public static string? Missing(int mod, House h) => h.Programs.FirstOrDefault(p => !File.Exists(Path.Combine(Of(mod), Os.Native(p.Key)))).Key;

    // ------------------------------------------------------------------------------------------------------------- a version of Calypso
    /// <summary>What engine\release.json of a version says. Id: the number of its game code. Cars: the checksum of its pack of new cars.</summary>
    sealed record Release(string Version, string Id, byte[] Text, Dictionary<string, (long Bytes, string Sha)> Files) { public string Cars => Files.TryGetValue("engine/newcars.pack", out var c) ? c.Sha : ""; }
    static Release? Said(string root, string version)
    {
        try
        {
            var b = File.ReadAllBytes(Path.Combine(root, "engine", "release.json")); var o = JsonNode.Parse(b)!; if (o["version"]?.GetValue<string>() != version) return null;
            return new(version, o["id"]?.GetValue<string>() ?? "", b, o["files"]!.AsObject().ToDictionary(f => f.Key, f => (f.Value![0]!.GetValue<long>(), f.Value![1]!.GetValue<string>()), StringComparer.OrdinalIgnoreCase));
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException or InvalidOperationException or NullReferenceException or FormatException) { return null; }
    }
    static string OldFiles => Path.Combine(Updater.Dir, "old");
    /// <summary>Where files of that version may lie (two versions have most of them in common, each file is known by its checksum): what was kept, what the last update put aside, Calypso itself, the other houses.</summary>
    static IEnumerable<string> Places(string version) => new[] { Kept(version), OldFiles, Paths.Root }.Concat(Directory.Exists(Dir) ? Directory.GetDirectories(Dir).Where(d => char.IsAsciiDigit(Path.GetFileName(d)[0]) || Keeps(d) && d != Kept(version)) : []).Where(Directory.Exists);
    static bool Keeps(string dir) => Path.GetFileName(dir) is ['_', .. var v] && UpdateList.Number(v) != null;
    /// <summary>What the release.json files on this PC say: of the version that is here, and of those that were here before.</summary>
    public static IEnumerable<ModMade.Row> Releases()
    {
        var l = Directory.Exists(Dir) ? Directory.GetDirectories(Dir, "_*").Where(Keeps).Select(d => (d, Path.GetFileName(d)[1..])).ToList() : []; if (Updater.Installed is { } here) l.Add((Paths.Root, here));
        foreach (var (d, v) in l) if (Said(d, v) is { } r) yield return new(v, r.Id, r.Cars, r.Files.TryGetValue("engine/newcars.pack", out var c) ? c.Bytes : 0, 0, new[] { "Calypso.exe", "engine/TwistedMetal.exe" }.Where(r.Files.ContainsKey).Select(p => r.Files[p].Sha).ToArray());
    }
    static Release? Said(string version) => Places(version).Select(p => Said(p, version)).FirstOrDefault(r => r != null);

    /// <summary>The files of a version that a house gets: the program with what lies beside it, and for a program of the maker's own also what his checks and tools look for (the launcher with its page, our Python, our tools).</summary>
    static bool Needed(string p, ModPack.Kind k)
    {
        var w = p.Split('/'); if (w.Length == 2 && w[0] == "engine") return w[1] is not ("newcars.pack" or "maker.exe");
        return k != ModPack.Kind.Dll && (p is "Calypso.exe" or "engine/kit/kit.json" or "input.cfg.example" || w[0] == "ui" || p.StartsWith("engine/kit/python/", StringComparison.Ordinal) || p.StartsWith("engine/kit/src/", StringComparison.Ordinal));
    }
    static bool Linked(string p, long bytes) => bytes > 50 << 20 && p.EndsWith(".dll", StringComparison.OrdinalIgnoreCase);
    static bool Same(string file, long bytes) => new FileInfo(file) is { Exists: true } i && i.Length == bytes;

    static string Text(string root, string name) { try { return JsonNode.Parse(File.ReadAllText(Path.Combine(root, "setup.json")))?[name]?.GetValue<string>() ?? ""; } catch (Exception) { return ""; } }

    // ---------------- the new cars and the game code of a version: made on this PC, so nobody has a list of them. Quick (There...) for the page, and by their checksums before they are used
    static bool CarsThere(string p, string cars) => cars.Length > 0 && File.Exists(Path.Combine(p, "newcars", "newcars.stamp")) && Text(p, "cars") == cars;
    static IEnumerable<(string Name, FileInfo File)> CarFiles(string p) => new[] { "newcars", "othercars" }.SelectMany(d => Links.Below(Path.Combine(p, d), d + "/")).Where(x => !x.Name.EndsWith("/.lock", StringComparison.Ordinal));
    static string Code(string id) => "game/code/" + id + ".dat";
    static bool CodeThere(string p, string id) => id.Length > 0 && new FileInfo(Path.Combine(p, Os.Native(Code(id)))) is { Exists: true, Length: > 0 } f && (Text(p, "id") != id || Text(p, "datBytes") == f.Length.ToString(CultureInfo.InvariantCulture));

    /// <summary>What is known of the checksums in one of the places: what was noted (sums.json of what was kept, house.json), else for the new cars what their pack says.</summary>
    static Dictionary<string, string> Noted(string place, Release r)
    {
        if (File.Exists(Path.Combine(place, "house.json"))) return (Read(place)?.House.Big ?? new()).ToDictionary(x => x.Key, x => x.Value[0], StringComparer.Ordinal);
        try { if (File.Exists(SumsFile(place))) return JsonSerializer.Deserialize<Dictionary<string, string>>(File.ReadAllText(SumsFile(place))) ?? new(); } catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException) { Log.Write("mods: " + e.Message); }
        return Places(r.Version).Select(p => Path.Combine(p, "engine", "newcars.pack")).FirstOrDefault(x => r.Files.TryGetValue("engine/newcars.pack", out var c) && Same(x, c.Bytes)) is { } pack ? InPack(pack) : new();
    }
    static string SumsFile(string place) => Path.Combine(place, "sums.json");
    static void Sums(string place, Dictionary<string, string> d) => SafeFile.Put(SumsFile(place), Encoding.UTF8.GetBytes(JsonSerializer.Serialize(d, json)));
    /// <summary>The checksum of every finished file, as the pack of new cars gives it (tools\newcars_assemble.py).</summary>
    static Dictionary<string, string> InPack(string pack)
    {
        var d = new Dictionary<string, string>(StringComparer.Ordinal);
        try
        {
            using var z = System.IO.Compression.ZipFile.OpenRead(pack); JsonNode In(string n) { using var s = (z.GetEntry(n) ?? throw new InvalidDataException(n)).Open(); return JsonNode.Parse(s)!; }
            foreach (var c in In("set.json")["cars"]!.AsArray()) { var car = c!["car"]!.GetValue<string>(); foreach (var f in In(car + "/fill.json")["files"]!.AsArray()) d["newcars/" + car + "/" + f!["path"]!.GetValue<string>()] = f["sha256"]!.GetValue<string>(); }
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or InvalidDataException or JsonException or InvalidOperationException or NullReferenceException) { Log.Write("mods: the list in newcars.pack: " + e.Message); d.Clear(); }
        return d;
    }
    const int Small = 1 << 20;
    /// <summary>The cars in this place, each big file with its checksum; null: not there, or one is not as it was.</summary>
    static Dictionary<string, string>? Cars(string p, Release r)
    {
        if (!CarsThere(p, r.Cars)) return null; var noted = Noted(p, r); var d = new Dictionary<string, string>(StringComparer.Ordinal); bool house = File.Exists(Path.Combine(p, "house.json"));
        foreach (var (n, f) in CarFiles(p))
        {
            bool big = f.Length >= Small, known = noted.TryGetValue(n, out var was); if (!big && !known) continue; var sha = Updater.Sha(f.FullName);
            if (known ? was != sha : house) { Log.Write("mods: " + n + " in " + Path.GetFileName(p) + " is not as it was made"); return null; } if (big) d[n] = sha;
        }
        if (noted.Keys.FirstOrDefault(n => !n.StartsWith("game/", StringComparison.Ordinal) && n.Contains("cars/", StringComparison.Ordinal) && !File.Exists(Path.Combine(p, Os.Native(n)))) is { } lost) { Log.Write("mods: " + lost + " is not in " + Path.GetFileName(p)); return null; }
        return d;
    }
    /// <summary>The game code of that version, whole: where, and its checksum.</summary>
    static (string File, string Sha)? CodeOf(Release r)
    {
        foreach (var p in Places(r.Version).Where(p => CodeThere(p, r.Id)))
        {
            var f = Path.Combine(p, Os.Native(Code(r.Id))); var sha = Updater.Sha(f); var known = Noted(p, r).TryGetValue(Code(r.Id), out var was);
            if (known ? was == sha : !File.Exists(Path.Combine(p, "house.json"))) return (f, sha); Log.Write("mods: the game code in " + Path.GetFileName(p) + " is not as it was made");
        }
        foreach (var p in Places(r.Version)) if (Noted(p, r).TryGetValue(Code(r.Id), out var was) && File.Exists(Shared(was)) && Updater.Sha(Shared(was)) == was) return (Shared(was), was);      // (what was kept is damaged, the copy the houses share is not)
        return null;
    }

    const long LoadPrograms = 62_000_000, LoadTools = 150_000_000;
    /// <summary>What a mod of that version needs besides its package. Load: so many bytes from its release, about. Make: its game code is not here and is made first, on this PC. No: it can not be made either.</summary>
    public sealed record Lack(long Load, bool Make, bool No);
    static readonly Dictionary<(string, ModPack.Kind), (long At, Lack L)> asked = new();
    /// <summary>For the page, before he presses INSTALL.</summary>
    public static Lack Besides(string version, ModPack.Kind k)
    {
        if (version.Length == 0 || version == Updater.Installed) return new(0, false, false); lock (asked) if (asked.TryGetValue((version, k), out var a) && Environment.TickCount64 - a.At < 3000) return a.L;
        var r = Said(version); var m = ModMade.Of(version); var places = Places(version).ToList(); var id = r?.Id ?? m?.Id ?? ""; var pack = r?.Cars ?? m?.Cars ?? ""; bool code = places.Any(p => CodeThere(p, id));
        long load = (r != null && r.Files.Where(f => Needed(f.Key, k)).All(f => places.Any(p => Same(Path.Combine(p, Os.Native(f.Key)), f.Value.Bytes))) ? 0 : LoadPrograms) + (pack.Length == 0 || places.Any(p => CarsThere(p, pack)) ? 0 : r != null ? r.Files["engine/newcars.pack"].Bytes : m?.CarsBytes ?? 0);
        var l = new Lack(load + (code || r != null && r.Files.Where(f => Tools(f.Key)).All(f => places.Any(p => Same(Path.Combine(p, Os.Native(f.Key)), f.Value.Bytes))) ? 0 : LoadTools), !code, !code && !File.Exists(Boot)); lock (asked) asked[(version, k)] = (Environment.TickCount64, l); return l;
    }
    static void Asked() { lock (asked) asked.Clear(); }

    // ------------------------------------------------------------------------------------------------------------- INSTALL
    /// <summary>The package lies unpacked in `from` (its names count from the house's top). The house is built around it and gets its place: whole, or not at all. An older one of the same mod leaves its save and its settings behind.</summary>
    public static async Task Build(string from, string load, Mods.Origin o, House h, ModRecipes.Recipe recipe, Action<string, long, long> step, CancellationToken c)
    {
        if (!Paths.Player || !PlayerSetup.Done) throw new ModPack.Refused(ModPack.No.Setup); using var one = Mods.Lock("play") ?? throw new IOException("another Calypso is at it"); Tidy(true);
        Directory.CreateDirectory(Dir); if (!Links.Gone(New)) throw new IOException(New + " is held by another program"); Directory.CreateDirectory(New); var at = New;
        try
        {
            // 1. which files, and from where
            UpdateList? list = null; var r = Said(h.Version); if (r == null) { list = await OldRelease.List(h.Version, c); r = await Bring(list, load, c); } var places = Places(h.Version).ToList();
            var take = r.Files.Where(f => Needed(f.Key, h.Kind)).OrderBy(f => f.Key, StringComparer.Ordinal).ToList(); var got = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase); var lack = new Dictionary<string, long>();
            foreach (var (p, f) in take) { c.ThrowIfCancellationRequested(); if (places.Select(d => Path.Combine(d, Os.Native(p))).FirstOrDefault(x => Same(x, f.Bytes) && Updater.Sha(x) == f.Sha) is { } x) got[p] = x; else lack[f.Sha] = f.Bytes; }
            Dictionary<string, string>? sums = null; var cars = r.Cars.Length == 0 ? null : places.FirstOrDefault(p => (sums = Cars(p, r)) != null); var pack = r.Cars.Length > 0 && cars == null ? places.Select(d => Path.Combine(d, "engine", "newcars.pack")).FirstOrDefault(x => Same(x, r.Files["engine/newcars.pack"].Bytes) && Updater.Sha(x) == r.Cars) : null;
            if (r.Cars.Length > 0 && cars == null && pack == null) lack[r.Cars] = r.Files["engine/newcars.pack"].Bytes;
            var code = CodeOf(r); var tools = r.Files.Where(f => code == null && Tools(f.Key)).ToList(); if (code == null && !File.Exists(Boot)) throw new ModPack.Refused(ModPack.No.Old, "the game code " + r.Id + " is not here, nor what it is made of");
            foreach (var (p, f) in tools) { c.ThrowIfCancellationRequested(); if (got.ContainsKey(p)) continue; if (places.Append(Making).Select(d => Path.Combine(d, Os.Native(p))).FirstOrDefault(x => Same(x, f.Bytes) && Updater.Sha(x) == f.Sha) is { } x) got[p] = x; else lack[f.Sha] = f.Bytes; }

            // 2. is there room, and do the names fit?
            var parts = Links.Below(from).ToList(); long copy = take.Where(f => !Linked(f.Key, f.Value.Bytes)).Sum(f => f.Value.Bytes) + new FileInfo(Paths.Eboot).Length, all = copy + parts.Sum(p => p.File.Length);
            long share = take.Where(f => Linked(f.Key, f.Value.Bytes) && !File.Exists(Shared(f.Value.Sha))).Sum(f => f.Value.Bytes) + (code is { } q && !File.Exists(Shared(q.Sha)) ? new FileInfo(q.File).Length : 0) + (cars == null ? 0 : sums!.Where(x => !File.Exists(Shared(x.Value))).Sum(x => new FileInfo(Path.Combine(cars, Os.Native(x.Key))).Length));
            long need = copy + share + lack.Values.Sum() * 2 + (cars == null && r.Cars.Length > 0 ? 900L << 20 : 0) + (code == null ? 5L << 30 : 0) + ModPack.Spare, free = ModPack.Free();
            if (free >= 0 && free < need) throw new ModPack.Refused(ModPack.No.Room, "", need); var longest = parts.Select(p => p.Name.Length).Concat(take.Select(t => t.Key.Length)).Append(120).Max();
            if (!Os.Linux && Of(o.Mod).Length + 1 + longest > 255) throw new ModPack.Refused(ModPack.No.Long, Of(o.Mod).Length + " + " + longest);

            // 3. what is not here any more is loaded; the cars are made
            if (lack.Count > 0)
            {
                list ??= await OldRelease.List(h.Version, c); await OldRelease.Load(list, lack, load, (d, t) => step("calypso", d, t), c);
                foreach (var (p, f) in take.Concat(tools)) if (!got.ContainsKey(p)) got[p] = Path.Combine(load, f.Sha); pack ??= lack.ContainsKey(r.Cars) ? Path.Combine(load, r.Cars) : null;
            }
            if (r.Cars.Length > 0 && cars == null) { step("cars", 0, 0); cars = Path.Combine(load, "cars"); Make(pack!, Path.Combine(cars, "newcars"), c); sums = CarFiles(cars).Where(x => x.File.Length >= Small).ToDictionary(x => x.Name, x => Updater.Sha(x.File.FullName), StringComparer.Ordinal); }
            code ??= MakeCode(r, tools.ToDictionary(t => t.Key, t => got[t.Key]), step, c);

            // 4. the house
            long done = 0; var big = new SortedDictionary<string, string[]>(StringComparer.Ordinal); all += take.Where(f => Linked(f.Key, f.Value.Bytes)).Sum(f => f.Value.Bytes); step("house", 0, all); Directory.CreateDirectory(Path.Combine(at, "engine"));
            void Second(string file, string name, string sha) { c.ThrowIfCancellationRequested(); var to = Path.Combine(at, Os.Native(name)); Directory.CreateDirectory(Path.GetDirectoryName(to)!); Link(Share(file, sha), to); big[name] = [sha, Stand(to)]; }
            foreach (var (p, f) in take)
            {
                c.ThrowIfCancellationRequested(); var to = Path.Combine(at, Os.Native(p)); Directory.CreateDirectory(Path.GetDirectoryName(to)!);
                if (Linked(p, f.Bytes)) Second(got[p], p, f.Sha); else Copy(got[p], to); step("house", done += f.Bytes, all);
            }
            File.WriteAllBytes(Path.Combine(at, "engine", "release.json"), r.Text);
            foreach (var d in new[] { "game/program", "game/code", "saves", "designs", "logs", "evilhd", "cache/shaders", "mods" }) Directory.CreateDirectory(Path.Combine(at, Os.Native(d)));
            Copy(Paths.Eboot, Path.Combine(at, "game", "program", "EBOOT.ELF")); Second(code.Value.File, Code(r.Id), code.Value.Sha);
            File.WriteAllText(Path.Combine(at, "setup.json"), new JsonObject { ["version"] = "01.06", ["title"] = "BCUS98106", ["id"] = r.Id, ["datBytes"] = new FileInfo(code.Value.File).Length.ToString(CultureInfo.InvariantCulture), ["cars"] = r.Cars, ["calypso"] = h.Version, ["done"] = DateTime.Now.ToString("s", CultureInfo.InvariantCulture) }.ToJsonString());
            if (cars != null) foreach (var (n, f) in CarFiles(cars)) if (sums!.TryGetValue(n, out var sha)) Second(f.FullName, n, sha); else { var to = Path.Combine(at, Os.Native(n)); Directory.CreateDirectory(Path.GetDirectoryName(to)!); Copy(f.FullName, to); }
            Ways(at);
            if (recipe.Shaders && h.Version == Updater.Installed && new FileInfo(Path.Combine(Paths.ShaderCacheDir, "shaders.store")) is { Exists: true, Length: < 256 << 20 } store) try { Copy(store.FullName, Path.Combine(at, "cache", "shaders", store.Name)); } catch (IOException e) when (!Os.FullDisc(e)) { }      // (else the first match builds them again)

            // 5. the package, as it was packed, each program of it with Windows' own mark "from the internet"
            foreach (var (n, f) in parts)
            {
                c.ThrowIfCancellationRequested(); var to = Path.Combine(at, Os.Native(n)); if (File.Exists(to) || Directory.Exists(to)) throw new ModPack.Refused(ModPack.No.Start, n + " lies over a file of Calypso"); Directory.CreateDirectory(Path.GetDirectoryName(to)!); var bytes = f.Length;
                File.Move(f.FullName, to); if (h.Programs.ContainsKey(n)) Mark(to, o); step("house", done += bytes, all);
            }
            foreach (var (n, size) in h.Programs) if (!Same(Path.Combine(at, Os.Native(n)), size)) throw new ModPack.Refused(ModPack.No.Taken, n);
            File.WriteAllText(Path.Combine(at, "house.json"), JsonSerializer.Serialize(new Note(o, h with { Big = big }), json)); c.ThrowIfCancellationRequested();

            // 6. its place. Cut off in here: Tidy goes on
            lock (gate)
            {
                var to = Of(o.Mod); if (Directory.Exists(to)) { Directory.CreateDirectory(Old); var old = Path.Combine(Old, Path.GetFileName(to)); if (!Links.Gone(old)) throw new IOException(old + " is held by another program"); Move(to, old); }
                try { Move(at, to); } catch { if (Path.Combine(Old, Path.GetFileName(to)) is var b && Directory.Exists(b)) Move(b, to); throw; }
                Inherit(o.Mod); LessBig(); if (Directory.Exists(Old) && !Directory.EnumerateFileSystemEntries(Old).Any()) Directory.Delete(Old);
            }
            if (Directory.Exists(Making)) Links.Gone(Making);
            Log.Write("mods: " + o.Mod + " has its house, Calypso " + h.Version + ", " + h.Kind + (h.Play.Length > 0 ? ", starts with " + h.Play : ""));
        }
        catch (Exception e) when (e is IOException && e is not ModPack.Refused && ModPack.Caught(e)) { throw new ModPack.Refused(ModPack.No.Taken, e.Message); }
        finally { Links.Gone(New); Asked(); }
    }

    // ---------------- the big files the houses share
    static string Shared(string sha) => Path.Combine(Big, sha);
    static string Stand(string file) => new FileInfo(file) is { Exists: true } f ? f.Length + ":" + f.LastWriteTimeUtc.Ticks : "";
    /// <summary>The copy in _big of a file that is as its checksum says, made when it is not there or somebody has written into it.</summary>
    static string Share(string from, string sha)
    {
        var at = Shared(sha); if (File.Exists(at) && Updater.Sha(at) == sha) return at; Directory.CreateDirectory(Big); var part = at + ".new"; if (File.Exists(part)) File.Delete(part); Copy(from, part);
        if (Updater.Sha(part) != sha) { File.Delete(part); throw new IOException(from + " is not as it was"); } File.Move(part, at, true); return at;
    }
    static void Write(string dir, Note n) => SafeFile.Put(Path.Combine(dir, "house.json"), Encoding.UTF8.GetBytes(JsonSerializer.Serialize(n, json)));
    /// <summary>Before PLAY: a big file that another mod has written into (they share it) is taken anew. What this one has made of one itself is its own since it has ended (Own).</summary>
    public static void Whole(int mod)
    {
        var d = Of(mod); if (Read(d) is not { House.Big: { Count: > 0 } big } n) return; bool other = false;
        foreach (var (name, was) in big.ToList())
        {
            var f = Path.Combine(d, Os.Native(name)); if (Stand(f) == was[1]) continue; other = true;
            if (!File.Exists(f) || Updater.Sha(f) != was[0])
            {
                Log.Write("mods: " + mod + ": " + name + " is not as it was put there, it is taken anew"); var from = Places(n.House.Version).Where(p => p != d).Select(p => Path.Combine(p, Os.Native(name))).Prepend(Shared(was[0])).FirstOrDefault(x => File.Exists(x) && Updater.Sha(x) == was[0]) ?? throw new ModPack.Refused(ModPack.No.Changed, name);
                var good = Share(from, was[0]); var part = f + ".new"; if (File.Exists(part)) File.Delete(part); Directory.CreateDirectory(Path.GetDirectoryName(f)!); Link(good, part); File.Move(part, f, true);
            }
            big[name] = [was[0], Stand(f)];
        }
        if (other) Write(d, n);
    }
    /// <summary>It has ended: a big file it has written into is its own from now on, no second name any more, and stays as its program wants it. The other houses get a right one again before they are played (Whole).</summary>
    public static void Own(int mod)
    {
        var d = Of(mod); if (Read(d) is not { House.Big: { Count: > 0 } big } n) return; bool other = false;
        foreach (var (name, was) in big.ToList())
        {
            var f = Path.Combine(d, Os.Native(name)); var now = Stand(f); if (now == was[1]) continue; other = true;
            if (now.Length > 0 && Updater.Sha(f) == was[0]) { big[name] = [was[0], now]; continue; } big.Remove(name); Log.Write("mods: " + mod + " has changed its " + name); if (now.Length == 0) continue;
            var part = f + ".own"; File.Copy(f, part, true); File.Move(part, f, true);
        }
        if (other) Write(d, n);
    }
    /// <summary>What no house uses any more goes.</summary>
    static void LessBig()
    {
        if (!Directory.Exists(Big)) return; var used = Directory.GetDirectories(Dir).Where(d => char.IsAsciiDigit(Path.GetFileName(d)[0])).SelectMany(d => Read(d)?.House.Big?.Values.Select(v => v[0]) ?? []).ToHashSet();
        foreach (var f in Directory.GetFiles(Big)) if (!used.Contains(Path.GetFileName(f))) File.Delete(f); if (!Directory.EnumerateFileSystemEntries(Big).Any()) Directory.Delete(Big);
    }

    // ---------------- the game code of an older version
    /// <summary>The program of the game's update, as the setup took it out: what every game code is made of.</summary>
    static string Boot => Path.Combine(Paths.Root, "updates", "eboot", "EBOOT.BIN");
    static bool Tools(string p) => p.StartsWith("engine/kit/", StringComparison.Ordinal) || p.Split('/') is { Length: 2 } w && w[0] == "engine" && w[1] != "newcars.pack";
    /// <summary>
    /// Nobody can load the game code: it is made on every player's PC from his own disc's update. For a version that was here once it is kept (Keep); for one that never was, that version's own setup makes it here, in a folder of its own, as it did for everybody then
    /// (tools\player\setup_player.py --until build). 10 to 30 minutes, once. It stands still while a game runs; broken off, it goes on from there the next time.
    /// </summary>
    static (string File, string Sha) MakeCode(Release r, Dictionary<string, string> tools, Action<string, long, long> step, CancellationToken c)
    {
        step("code", 0, 0); if (Said(Making, r.Version) == null)
        {
            if (!Links.Gone(Making)) throw new IOException(Making + " is held by another program");
            foreach (var (p, from) in tools) { c.ThrowIfCancellationRequested(); var to = Path.Combine(Making, Os.Native(p)); Directory.CreateDirectory(Path.GetDirectoryName(to)!); try { Links.Hard(from, to); } catch (IOException e) when (!Os.FullDisc(e)) { Copy(from, to); } }      // (our own tools, and nothing of a mod is ever started in there)
            Directory.CreateDirectory(Path.Combine(Making, "updates", "eboot")); Copy(Boot, Path.Combine(Making, "updates", "eboot", "EBOOT.BIN")); Directory.CreateDirectory(Path.Combine(Making, "setup")); File.WriteAllText(Path.Combine(Making, "setup", "update.installed"), "1.06"); File.WriteAllBytes(Path.Combine(Making, "engine", "release.json"), r.Text);
        }
        var kit = Path.Combine(Making, "engine", "kit"); var p0 = Os.Program(Path.Combine(kit, "python", "python.exe")); p0.WorkingDirectory = Making; p0.UseShellExecute = false; p0.CreateNoWindow = p0.RedirectStandardInput = p0.RedirectStandardOutput = p0.RedirectStandardError = true; p0.StandardOutputEncoding = p0.StandardErrorEncoding = Encoding.UTF8;
        foreach (var a in new[] { "-I", "-X", "utf8", Path.Combine(kit, "src", "tools", "player", "setup_player.py"), "run", Paths.VfsRoot, "--home", Making, "--until", "build" }) p0.ArgumentList.Add(Os.Arg(a));
        var log = Path.Combine(Paths.Root, "logs", "older_game.txt"); Directory.CreateDirectory(Path.GetDirectoryName(log)!); var said = new object(); string stop = ""; File.WriteAllText(log, "---- " + DateTime.Now.ToString("s", CultureInfo.InvariantCulture) + " the game code of Calypso " + r.Version + "\n");
        void Keep(string l) { lock (said) try { File.AppendAllText(log, l + "\n"); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { } }
        using var q = new Process { StartInfo = p0 }; Log.Write("mods: the game code of " + r.Version + " is made");
        q.ErrorDataReceived += (_, e) => { if (e.Data is { Length: > 0 } l) Keep(l); };
        q.OutputDataReceived += (_, e) =>
        {
            var w = (e.Data ?? "").Split(' ', 4); if (w[0] == "build" && w.Length >= 3 && long.TryParse(w[1], out var d) && long.TryParse(w[2], out var t) && t > 0) step("code", d, t);
            else if (w[0] is "stop" or "note" or "ready") { Keep(e.Data!); if (w[0] == "stop") lock (said) stop = e.Data![5..]; }
        };
        q.Start(); q.BeginOutputReadLine(); q.BeginErrorReadLine(); bool rests = false;
        for (int i = 0; !q.WaitForExit(300); i++)
        {
            if (c.IsCancellationRequested) { try { q.StandardInput.Close(); } catch (IOException) { } if (!q.WaitForExit(5000)) q.Kill(true); Log.Write("mods: the game code of " + r.Version + ": broken off, it goes on from there"); c.ThrowIfCancellationRequested(); }
            if (i % 7 == 0 && (GameLauncher.RunningGamePid() != 0 || GameLauncher.HasGuest) is var plays && plays != rests) try { q.StandardInput.WriteLine(plays ? "pause" : "go"); q.StandardInput.Flush(); rests = plays; } catch (IOException) { }
        }
        q.WaitForExit(); var made = Path.Combine(Making, Os.Native(Code(r.Id))); string why; lock (said) why = stop;
        if (q.ExitCode != 0 || new FileInfo(made) is not { Exists: true, Length: > 0 }) throw new ModPack.Refused(why.StartsWith("4 ", StringComparison.Ordinal) ? ModPack.No.Room : why.StartsWith("5 ", StringComparison.Ordinal) ? ModPack.No.Memory : ModPack.No.Make, "the game code of " + r.Version + ": " + q.ExitCode + " " + why);
        return KeepCode(made, r.Version, r.Id);      // (the folder goes when the house stands: its files come out of it, too)
    }
    /// <summary>Into what is kept of that older version, with its checksum.</summary>
    static (string File, string Sha) KeepCode(string from, string version, string id)
    {
        var k = Kept(version); var to = Path.Combine(k, Os.Native(Code(id))); Directory.CreateDirectory(Path.GetDirectoryName(to)!); var sha = Updater.Sha(from); File.Move(from, to, true);
        Dictionary<string, string> d = new(); try { if (File.Exists(SumsFile(k))) d = JsonSerializer.Deserialize<Dictionary<string, string>>(File.ReadAllText(SumsFile(k))) ?? d; } catch (JsonException) { } d[Code(id)] = sha; Sums(k, d); Asked(); return (to, sha);
    }
    /// <summary>The setup clears old game code away (PlayerSetup.ClearOld): the one these mods need goes to them instead. For players who came here in whatever way, also by unzipping a newer Calypso over their folder. True: it is not there any more.</summary>
    public static bool Takes(string dat)
    {
        var id = Path.GetFileNameWithoutExtension(dat).ToLowerInvariant(); var v = ModMade.First(id); if (!Wanted || v.Length == 0 || Directory.Exists(Dir) && Directory.GetDirectories(Dir, "_*").Any(d => Keeps(d) && File.Exists(Path.Combine(d, Os.Native(Code(id)))))) return false;
        try { KeepCode(dat, v, id); Log.Write("mods: the game code of " + v + " is kept"); return true; } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: the game code of " + v + ": " + e.Message); return false; }
    }
    /// <summary>Linux: no mod with a program can be had there yet, so nothing is kept for one.</summary>
    static bool Wanted => !Os.Linux || ModRecipes.Linux;

    /// <summary>engine\release.json of a version that is nowhere on this PC: out of its release.</summary>
    static async Task<Release> Bring(UpdateList l, string load, CancellationToken c)
    {
        var f = l.Files["engine/release.json"]; await OldRelease.Load(l, new() { [f.Sha] = f.Bytes }, load, (_, _) => { }, c); var d = Path.Combine(load, "said"); Directory.CreateDirectory(Path.Combine(d, "engine")); File.Copy(Path.Combine(load, f.Sha), Path.Combine(d, "engine", "release.json"), true);
        return Said(d, l.Version) ?? throw new GameBanana.Failed("nocalypso", "its release.json");
    }
    static void Copy(string from, string to) { File.Copy(from, to, false); if (!Os.Linux) File.SetAttributes(to, FileAttributes.Normal); }
    static void Link(string from, string to) { try { Links.Hard(from, to); } catch (IOException e) when (!Os.FullDisc(e)) { throw new ModPack.Refused(ModPack.No.Links, e.Message); } }
    static void Move(string from, string to) { for (int i = 0; ; i++) try { Directory.Move(from, to); return; } catch (Exception e) when (i < 15 && e is IOException or UnauthorizedAccessException) { Thread.Sleep(200); } }      // (a virus scanner looks at what is new)

    /// <summary>The links to the player's disc and his Evil HD pack. Made again when his folder has moved.</summary>
    public static void Ways(string house)
    {
        foreach (var (name, to) in new[] { (Path.Combine("game", "disc"), Paths.VfsRoot), (Path.Combine("evilhd", "pack"), Paths.EvilHdPack) })
        {
            var at = Path.Combine(house, name); if (Links.To(at, to)) continue; if (Links.Is(at)) Directory.Delete(at); else if (Directory.Exists(at)) { if (Directory.EnumerateFileSystemEntries(at).Any()) continue; Directory.Delete(at); }
            if (Directory.Exists(to)) try { Links.Folder(at, to); } catch (IOException e) { throw new ModPack.Refused(ModPack.No.Links, e.Message); }
        }
    }
    /// <summary>As every browser marks what it loads: Windows' protection sees where it is from.</summary>
    static void Mark(string file, Mods.Origin o)
    {
        if (Os.Linux) return; try { File.WriteAllText(file + ":Zone.Identifier", "[ZoneTransfer]\r\nZoneId=3\r\nHostUrl=https://gamebanana.com/dl/" + o.File.ToString(CultureInfo.InvariantCulture) + "\r\n", Encoding.ASCII); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or NotSupportedException) { Log.Write("mods: no mark on " + Path.GetFileName(file) + ": " + e.Message); }
    }
    /// <summary>The new cars of an older version, made of its pack and the player's disc with our own tool, as the setup does it (about two minutes).</summary>
    static void Make(string pack, string to, CancellationToken c)
    {
        var kit = Path.Combine(Paths.Root, "engine", "kit"); var p = Os.Program(Path.Combine(kit, "python", "python.exe")); p.WorkingDirectory = Paths.Root; p.UseShellExecute = false; p.CreateNoWindow = p.RedirectStandardOutput = p.RedirectStandardError = true;
        foreach (var a in new[] { "-I", "-X", "utf8", Path.Combine(kit, "src", "tools", "newcars_assemble.py"), pack, Paths.VfsRoot, to }) p.ArgumentList.Add(Os.Arg(a)); Directory.CreateDirectory(to); string last = "";
        using var q = Process.Start(p) ?? throw new IOException("python did not start"); q.OutputDataReceived += (_, e) => { if (e.Data is { Length: > 0 }) last = e.Data; }; q.ErrorDataReceived += (_, e) => { if (e.Data is { Length: > 0 }) last = e.Data; }; q.BeginOutputReadLine(); q.BeginErrorReadLine();
        while (!q.WaitForExit(300)) if (c.IsCancellationRequested) { q.Kill(true); c.ThrowIfCancellationRequested(); }
        q.WaitForExit(); if (q.ExitCode != 0 || !File.Exists(Path.Combine(to, "newcars.stamp"))) throw new IOException("the cars of the older version: " + q.ExitCode + " " + last);
    }

    // ------------------------------------------------------------------------------------------------------------- a newer one of the same mod
    /// <summary>What the player has in the old house goes into the new one: the save, and what the recipe names. Can be done again when it was cut off.</summary>
    static void Inherit(int mod)
    {
        var old = Path.Combine(Old, mod.ToString(CultureInfo.InvariantCulture)); if (!Directory.Exists(old)) return; var to = Of(mod);
        bool same = Read(old)?.House.Version is { } v && v == Read(to)?.House.Version;      // (what a mod has built for another Calypso is of no use to it, and it builds it again by itself)
        foreach (var k in ModRecipes.Of(mod, 0).Keep.Where(k => same || !k.StartsWith("cache/", StringComparison.Ordinal)).Concat(["saves", "designs", ".saves"]))
        {
            var a = Path.Combine(old, Os.Native(k)); var b = Path.Combine(to, Os.Native(k)); if (Links.Is(a)) continue;
            if (File.Exists(a)) { Directory.CreateDirectory(Path.GetDirectoryName(b)!); File.Move(a, b, true); } else if (Directory.Exists(a)) { if (Directory.Exists(b)) Links.Clear(b); Directory.CreateDirectory(Path.GetDirectoryName(b)!); Move(a, b); }
        }
        Links.Gone(old);
    }
    /// <summary>What was cut off in the middle (the power, a closed launcher) is brought to its end or taken away. Nothing of it is ever started.</summary>
    public static void Tidy(bool locked = false)
    {
        if (!Directory.Exists(Dir)) return; IDisposable? one = null; if (!locked && (one = Mods.Lock("play")) == null) return;
        using (one)
            lock (gate)
                try
                {
                    if (Directory.Exists(New)) Links.Gone(New); if (Directory.Exists(Making) && Directory.GetLastWriteTimeUtc(Path.Combine(Making, "setup")) < DateTime.UtcNow.AddDays(-7)) Links.Gone(Making); foreach (var d in Directory.GetDirectories(Dir, "_*.new")) Links.Gone(d); if (!Directory.Exists(Old)) return;
                    foreach (var d in Directory.GetDirectories(Old))
                        if (int.TryParse(Path.GetFileName(d), NumberStyles.None, CultureInfo.InvariantCulture, out var n)) { if (Directory.Exists(Of(n))) Inherit(n); else Move(d, Of(n)); } else Links.Gone(d);
                    if (!Directory.EnumerateFileSystemEntries(Old).Any()) Directory.Delete(Old);
                }
                catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + e.Message); }
    }

    // ------------------------------------------------------------------------------------------------------------- REMOVE
    /// <summary>All of it goes: the package, its house, its own save. With the last one of an older Calypso also what of that one can be loaded again; its game code and its cars, which were made here, stay as after every update (Keep): without them the same mod could not come back.</summary>
    public static void Remove(int mod)
    {
        if (ModProgram.Now?.Mod == mod) throw new IOException("it runs"); using var one = Mods.Lock("play") ?? throw new IOException("another Calypso is at it"); Tidy(true);
        lock (gate)
        {
            var d = Of(mod); if (!Directory.Exists(d)) return; Directory.CreateDirectory(Old); var to = Path.Combine(Old, mod + "." + Environment.TickCount64 + ".gone"); Move(d, to); Log.Write("mods: " + mod + " goes"); Links.Gone(to);
            var left = List(); if (Directory.Exists(Dir)) foreach (var k in Directory.GetDirectories(Dir, "_*")) if (UpdateList.Number(Path.GetFileName(k)[1..]) != null && left.All(m => m.House!.Version != Path.GetFileName(k)[1..])) Less(k); LessBig(); Asked();
            try { if (Directory.Exists(Old) && !Directory.EnumerateFileSystemEntries(Old).Any()) Directory.Delete(Old); if (!Directory.EnumerateFileSystemEntries(Dir).Any()) Directory.Delete(Dir); } catch (IOException) { }
        }
    }

    /// <summary>Of what is kept of an older version only what was made on this PC.</summary>
    static void Less(string kept)
    {
        foreach (var d in new[] { "ui", "engine/kit" }) Links.Gone(Path.Combine(kept, Os.Native(d))); foreach (var f in Directory.GetFiles(kept).Concat(Directory.Exists(Path.Combine(kept, "engine")) ? Directory.GetFiles(Path.Combine(kept, "engine")) : [])) if (Path.GetFileName(f) is not ("setup.json" or "sums.json" or "release.json")) File.Delete(f);
        if (!Links.Below(kept).Any(f => f.Name.StartsWith("game/", StringComparison.Ordinal) || f.Name.Contains("cars/", StringComparison.Ordinal))) Links.Gone(kept);
    }

    // ------------------------------------------------------------------------------------------------------------- put in by hand
    static HashSet<string>? own;
    /// <summary>An older copy of the same mod, put into Calypso's own folder by hand as its maker says: the DLL beside our game's program (our game loads it at every start), and its folder in mods\. Names from Calypso's folder; empty: none.</summary>
    public static string[] ByHand(ModPack.Choice c)
    {
        var l = c.Parts.Select(p => p.To).Where(p => p.StartsWith("engine/", StringComparison.OrdinalIgnoreCase) && ModPack.Loaded.Contains(p[7..]) && File.Exists(Path.Combine(Paths.Root, Os.Native(p)))).ToList(); if (l.Count == 0) return [];
        own ??= Said(Paths.Root, Updater.Installed ?? "")?.Files.Keys.ToHashSet(StringComparer.OrdinalIgnoreCase) ?? new(); l.RemoveAll(own.Contains); if (l.Count == 0) return [];
        return l.Concat((c.Program?.Mods ?? []).Where(m => m.StartsWith("mods/", StringComparison.OrdinalIgnoreCase) && Path.Combine(Paths.Root, Os.Native(m)) is var d && Directory.Exists(d) && !File.Exists(Path.Combine(d, "gamebanana.json")))).ToArray();
    }
    /// <summary>He said: take it away. Nothing of his is deleted, it goes to mods\_by_hand\&lt;time&gt;.</summary>
    public static void Away(string[] names)
    {
        if (names.Length == 0) return; if (GameLauncher.RunningGamePid() != 0) throw new IOException("the game runs"); var to = Path.Combine(Mods.Dir, "_by_hand", DateTime.Now.ToString("yyyy-MM-dd HH-mm-ss", CultureInfo.InvariantCulture));
        foreach (var n in names) { string a = Path.Combine(Paths.Root, Os.Native(n)), b = Path.Combine(to, Os.Native(n)); Directory.CreateDirectory(Path.GetDirectoryName(b)!); if (Directory.Exists(a)) Move(a, b); else if (File.Exists(a)) File.Move(a, b); Log.Write("mods: put in by hand, now in mods/_by_hand: " + n); }
    }

    // ------------------------------------------------------------------------------------------------------------- an update of Calypso
    /// <summary>
    /// Right after an update of Calypso, while the replaced files are still beside the new ones: what mods made for that version look for is kept. For everybody its release.json, and when the new version has another one the game code (126 MB: nobody can load it,
    /// to make it again takes up to half an hour) and the cars as they were (second names of the same files: they take room only where the new version brings others), with the notes that go with them and the checksums. The programs too when he has such a mod, or has put one in by
    /// hand; what is missing later is loaded (OldRelease.cs). (1.1.9 has the game code and the cars of 1.1.8: then nothing is kept twice.)
    /// </summary>
    public static void Keep()
    {
        try
        {
            if (!Paths.Player || !Wanted || !Directory.Exists(OldFiles) || Was(OldFiles) is not { } was || Updater.Installed is not { } here || Said(OldFiles, was) is not { } r || here == was || UpdateList.Newer(ModMade.Oldest, was) || r.Cars.Length == 0) return; var to = Kept(r.Version); var full = Uses(r.Version);
            var now = Said(Paths.Root, here); bool first = was == ModMade.Oldest, itsCode = first || now?.Id != r.Id, itsCars = first || now?.Cars != r.Cars; if (Said(to, r.Version) != null && (!itsCode || CodeThere(to, r.Id)) && (!full || File.Exists(Path.Combine(to, "engine", "TwistedMetal.exe")))) return; using var one = Mods.Lock("play"); if (one == null) return;
            var at = to + ".new"; Links.Gone(at); Directory.CreateDirectory(Path.Combine(at, "engine")); int n = 0, lost = 0; var sums = new Dictionary<string, string>();
            void Second(string from, string p) { var f = Path.Combine(at, Os.Native(p)); Directory.CreateDirectory(Path.GetDirectoryName(f)!); Links.Hard(from, f); n++; }
            var code = itsCode ? CodeOf(r) : null; if (code is { } x0) { Second(x0.File, Code(r.Id)); sums[Code(r.Id)] = x0.Sha; }
            if (itsCars && CarsThere(Paths.Root, r.Cars))
            {
                foreach (var (p, f) in new[] { "newcars", "othercars" }.SelectMany(d => Links.Below(Path.Combine(Paths.Root, d), d + "/"))) if (p.EndsWith(".stamp", StringComparison.Ordinal)) { var to2 = Path.Combine(at, Os.Native(p)); Directory.CreateDirectory(Path.GetDirectoryName(to2)!); Copy(f.FullName, to2); } else if (!p.EndsWith("/.lock", StringComparison.Ordinal)) Second(f.FullName, p);
                File.Copy(Path.Combine(Paths.Root, "setup.json"), Path.Combine(at, "setup.json")); foreach (var (p, sha) in Noted(Paths.Root, r)) sums[p] = sha;
            }
            if (full)
            {
                foreach (var (p, f) in r.Files.Where(f => Needed(f.Key, ModPack.Kind.Game))) if (new[] { OldFiles, Paths.Root }.Select(d => Path.Combine(d, Os.Native(p))).FirstOrDefault(x => Same(x, f.Bytes) && Updater.Sha(x) == f.Sha) is { } x) Second(x, p); else lost++;
            }
            Sums(at, sums); File.WriteAllBytes(Path.Combine(at, "engine", "release.json"), r.Text); Links.Gone(to); Move(at, to); Asked(); Log.Write("mods: of Calypso " + r.Version + " is kept: " + n + " files" + (full ? ", all of it" : itsCars ? ", its cars" : "") + (itsCode && code == null ? ", its game code was not there" : "") + (lost > 0 ? ", " + lost + " were not as they should be" : ""));
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: nothing is kept of the old version: " + e.Message); }
    }
    /// <summary>The version that this folder says it is.</summary>
    static string? Was(string root) { try { return JsonNode.Parse(File.ReadAllText(Path.Combine(root, "engine", "release.json")))?["version"]?.GetValue<string>() is { } v && UpdateList.Number(v) != null ? v : null; } catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException or InvalidOperationException) { return null; } }
    /// <summary>Has he a mod made for that version: here, or put in by hand as its maker says (a start file in mods\, a DLL beside the game's program, the place its "Install ..." file used)?</summary>
    static bool Uses(string version)
    {
        if (List().Any(m => m.House!.Version == version)) return true;
        try
        {
            if (File.Exists(Paths.RefExe) || ModPack.Loaded.Any(d => File.Exists(Path.Combine(Paths.Root, "engine", d)))) return true;
            return Directory.Exists(Mods.Dir) && Directory.GetDirectories(Mods.Dir).Where(d => Path.GetFileName(d)[0] != '_').Append(Mods.Dir).Any(d => Directory.EnumerateFiles(d, "Play*").Any(f => ModPack.Starts(f)));
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return false; }
    }

    /// <summary>One number for all that lies in a folder.</summary>
    public static string Sum(string dir)
    {
        using var all = IncrementalHash.CreateHash(HashAlgorithmName.SHA256); foreach (var (n, f) in Links.Below(dir).OrderBy(x => x.Name, StringComparer.Ordinal)) all.AppendData(Encoding.UTF8.GetBytes(n + "\n" + Updater.Sha(f.FullName) + "\n")); return Convert.ToHexStringLower(all.GetHashAndReset());
    }
}
