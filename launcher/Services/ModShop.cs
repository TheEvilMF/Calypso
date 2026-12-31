// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Globalization;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>
/// The mods as both pages show them, the launcher's (ui\mods.js by Bridge.Mods.cs) and the game's (tm_mods_page.cpp by ModsHand.cs): what GameBanana
/// has, what of it can be used here (ModPack.cs says so before anything is loaded), what is here, and one load at a time from the press to
/// "on". One that brings its own program (ModPack.Run) is asked about first (Get: sure), gets a house of its own (ModHouse.cs) and is played by itself (ModProgram.cs), never on
/// or off. Everything that takes time runs on threads of its own; Changed says that something is different.
/// </summary>
public static class ModShop
{
    /// <summary>One of GameBanana's. Can: 0 not looked at yet, 1 yes, 2 no (Why: program, unknown, place, ps3, checking, scan, big, evil, empty, packed, start, windows, player, blocked, setup, old).</summary>
    public sealed class Row
    {
        public required GameBanana.Entry M; public int Can; public string Why = ""; public IReadOnlyList<(GameBanana.Pack F, int No, ModPack.Choice C)> Ways = []; public string? Picture;
        public GameBanana.Pack? File => Ways.Count > 0 ? Ways[0].F : M.Files.FirstOrDefault(f => !f.Old);
    }
    /// <summary>One that is being loaded. Step: wait, load, again (no byte for some seconds, or the line broke: it goes on by itself), check, unpack, calypso (an older version is loaded for it), cars, code (the older version's game is built here), house, done or failed (Why, and Need: the bytes that would have to be free). Sure: he said yes to the program of
    /// this very File: when it is not the newest any more, he is asked anew (newer).</summary>
    public sealed class Job { public int Mod, File, No; public string Name = "", Step = "wait", Why = ""; public long Done, Total, Need, Speed /* bytes in a second, while it is loaded; 0: not known yet */; internal long RateAt, RateFrom; public bool Update, Sure, Plays; internal readonly CancellationTokenSource Stop = new(); }
    public sealed record Mine(Mods.Mod M, int Update, long UpdateSize, string Same, string? Picture) { internal Newer? New { get; init; } }

    static readonly object gate = new(); static readonly List<Row> rows = new(); static readonly List<Job> jobs = new(); static readonly Dictionary<int, Newer> newer = new();
    /// <summary>What an update brings. Again: the same file, for the Calypso it is really made for (an older launcher had given it another one).</summary>
    internal sealed record Newer(GameBanana.Entry M, GameBanana.Pack F, ModPack.Choice C, bool Again);
    static List<Mine> mine = new(); static List<string> problems = new();
    static string kind = "newest", words = "", say = ""; static int pages, listing, back; static bool more, old, looking, working, mineKnown; static CancellationTokenSource stopList = new(); static int first; static long updatesAt = -1;

    public static event Action? Changed; static void Tell() { try { Changed?.Invoke(); } catch (Exception e) { Log.Write("mods: " + e.Message); } }

    // ------------------------------------------------------------------------------------------------------------- what GameBanana has
    /// <summary>newest, liked, or find with words. The same once more: only what is not known yet is asked.</summary>
    public static void Show(string what, string find = "", bool anew = false)
    {
        find = GameBanana.Plain(find, 41); if (what is not ("liked" or "find") || what == "find" && find.Length == 0) { what = "newest"; find = ""; } if (what != "find") find = "";
        lock (gate)
        {
            if (!anew && what == kind && find == words && (rows.Count > 0 || listing > 0) && !old && say != "noanswer") return;
            stopList.Cancel(); stopList = new(); kind = what; words = find; pages = 0; more = false; old = false; rows.Clear(); say = "";
        }
        Next(anew);
    }
    /// <summary>The end of the list is in sight: the next fifteen.</summary>
    public static void More() { lock (gate) if (!more || listing > 0) return; Next(false); }
    static void Next(bool anew)
    {
        CancellationToken c; string k, w; int page; lock (gate) { c = stopList.Token; k = kind; w = words; page = pages + 1; listing++; }
        Tell();
        Task.Run(async () =>
        {
            string no = "";
            try
            {
                var p = await GameBanana.List(k, w, page, anew, c);
                lock (gate)
                {
                    if (c.IsCancellationRequested) return; pages = page; more = p.More && page < 20; old |= p.Old; if (p.Old) no = "noanswer";
                    foreach (var m in p.Mods) if (rows.All(r => r.M.Id != m.Id)) rows.Add(new Row { M = m });
                }
            }
            catch (OperationCanceledException) { return; }
            catch (Exception e) { Log.Write("mods: " + e.Message); no = "noanswer"; }
            finally { lock (gate) { listing--; if (!c.IsCancellationRequested) say = no; } Tell(); }
            Look();
        });
    }

    /// <summary>He is at this one: it is looked at before the others.</summary>
    public static void Open(int mod) { lock (gate) first = mod; Look(); }

    /// <summary>One that a link names (ModLink.cs): it stands first in the list then, looked at like the others. false: there is no such mod for this game.</summary>
    public static bool Link(int mod)
    {
        Row r; lock (gate) if (rows.FirstOrDefault(x => x.M.Id == mod && x.Can != 0) is { }) return true;
        var m = GameBanana.Look(mod, 0, true, CancellationToken.None).GetAwaiter().GetResult(); if (m == null) return false;
        var (can, why, ways) = Judge(m, CancellationToken.None).GetAwaiter().GetResult(); r = new Row { M = m, Can = can, Why = why, Ways = ways }; Picture(m, p => { lock (gate) r.Picture = p; }, CancellationToken.None);
        lock (gate) { rows.RemoveAll(x => x.M.Id == mod); rows.Insert(0, r); } Tell(); return true;
    }

    /// <summary>One after the other: each mod's own page, and the names in its archives. One thread, as long as there is something to look at.</summary>
    static void Look()
    {
        lock (gate) { if (looking) return; looking = true; }
        Task.Run(async () =>
        {
            var pics = new List<Task>();
            for (; ; )
            {
                Row? r; CancellationToken c;
                lock (gate) { c = stopList.Token; r = rows.FirstOrDefault(x => x.Can == 0 && x.M.Id == first) ?? rows.FirstOrDefault(x => x.Can == 0); if (r == null) { looking = false; break; } }
                try
                {
                    var m = await GameBanana.Look(r.M.Id, r.M.Date, false, c); if (m == null) { lock (gate) rows.Remove(r); Tell(); continue; }
                    if (Picture(m, p => { lock (gate) r.Picture = p; }, c) is { } t) pics.Add(t);
                    lock (gate) r.M = m; var (can, why, ways) = await Judge(m, c); lock (gate) { r.Can = can; r.Why = why; r.Ways = ways; }
                }
                catch (OperationCanceledException) { }
                catch (Exception e) { Log.Write("mods: " + r.M.Id + ": " + e.Message); lock (gate) { if (e is GameBanana.Failed { Word: "noanswer" }) { say = "noanswer"; looking = false; break; } r.Can = 2; r.Why = "unknown"; } }      // (no answer: the others would not answer either; the next look begins here)
                Tell();
            }
            Tell();
        });
    }
    static Task? Picture(GameBanana.Entry m, Action<string> put, CancellationToken c) => m.Picture == null ? null : Task.Run(async () => { try { if (await GameBanana.Picture(m, c) is { } f) { put(f); Tell(); } } catch (Exception e) when (e is IOException or OperationCanceledException or UnauthorizedAccessException) { } });

    /// <summary>What of a mod's files can be used here, the newest file first; four of them are looked at.</summary>
    static async Task<(int Can, string Why, List<(GameBanana.Pack, int, ModPack.Choice)> Ways)> Judge(GameBanana.Entry m, CancellationToken c)
    {
        var ways = new List<(GameBanana.Pack, int, ModPack.Choice)>(); string why = ""; var files = m.Files.Where(f => !f.Old).Take(4).ToList(); if (files.Count == 0) return (2, "empty", ways);
        foreach (var f in files)
        {
            string no = ""; bool program = false;
            if (Path.GetExtension(f.Name).ToLowerInvariant() is not ".zip") no = Path.GetExtension(f.Name).ToLowerInvariant() is ".7z" or ".rar" ? "packed" : "unknown";
            else if (f.Size > ModPack.MostPacked) no = "big";
            else
            {
                var v = ModPack.Judge((await GameBanana.Names(f.Id, c)).Select(n => (n, -1L)), ModPack.Here()); program = v.Yes && v.Choices[0].Program != null;
                if (!v.Yes) no = Word(v.Why); else if (program && Barred(m.Id, f.Id) is { Length: > 0 } b) no = b; else if (!f.Checked) no = f.Bad ? "scan" : "checking"; else if (program) foreach (var (x, i) in Ones(m.Id, f.Id, v.Choices)) ways.Add((f, i, x)); else for (int i = 0; i < v.Choices.Count; i++) ways.Add((f, i, v.Choices[i]));
            }
            if (why.Length == 0) why = no; if (program) break;      // (of a program only the newest: its maker took the older ones back, or they are for an older Calypso)
        }
        return ways.Count > 0 ? (1, "", ways) : (2, why, ways);
    }
    /// <summary>Why a mod with a program cannot be had here, whatever is in it.</summary>
    static string Barred(int mod, int file) { var r = ModRecipes.Of(mod, file); return Os.Linux && !r.Linux ? "windows" : r.Blocked.Length > 0 ? "blocked" : !Paths.Player ? "player" : ""; }
    /// <summary>Several files to start in one package: the one the table names, else he is asked.</summary>
    static IEnumerable<(ModPack.Choice, int)> Ones(int mod, int file, IReadOnlyList<ModPack.Choice> all) { var l = all.Select((c, i) => (c, i)).ToList(); var play = ModRecipes.Of(mod, file).Play; return play.Length > 0 && l.Any(x => x.c.Program!.Play == play) ? l.Where(x => x.c.Program!.Play == play) : l; }
    static string Word(ModPack.No n) => n switch { ModPack.No.Broken => "damaged", ModPack.No.Room => "room", _ => n.ToString().ToLowerInvariant() };

    // ------------------------------------------------------------------------------------------------------------- loading and putting in place
    /// <summary>INSTALL. file 0: the newest that can be used (its first mod). Already waiting or at it: nothing.</summary>
    public static void Get(int mod, int file = 0, int no = 0, bool update = false, bool sure = false)
    {
        lock (gate)
        {
            if (jobs.Any(j => j.Mod == mod && j.Step is not ("done" or "failed"))) return; jobs.RemoveAll(j => j.Mod == mod);
            jobs.Add(new Job { Mod = mod, File = file, No = no, Update = update, Sure = sure && file > 0, Name = rows.FirstOrDefault(r => r.M.Id == mod)?.M.Name ?? mine.FirstOrDefault(m => m.M.Number == mod)?.M.Name ?? "" }); if (working) { Tell(); return; } working = true;
        }
        Tell(); new Thread(Work) { IsBackground = true, Name = "Calypso mods" }.Start();
    }
    /// <summary>mod 0: all of them. They are off the list at once, so that the same one or another can be asked for with the very next press; what was loaded of it is taken away by the thread that was at it (Work), before it begins the next.</summary>
    public static void Stop(int mod = 0)
    {
        List<Job> l; lock (gate) { l = jobs.Where(j => (mod == 0 || j.Mod == mod) && j.Step is not ("done" or "failed")).ToList(); jobs.RemoveAll(l.Contains); }
        foreach (var j in l) { if (j.Step == "wait") Log.Write("mods: " + j.Mod + " stopped by the player"); try { j.Stop.Cancel(); } catch (AggregateException e) { Log.Write("mods: " + e.Message); } } if (l.Count > 0) Tell();      // (not under the lock: what waits for the word goes on inside Cancel)
    }
    /// <summary>He has seen how it ended.</summary>
    public static void Seen(int mod) { lock (gate) jobs.RemoveAll(j => j.Mod == mod && j.Step is "done" or "failed"); Tell(); }
    public static bool Working { get { lock (gate) return working; } }

    static void Work()
    {
        for (; ; )
        {
            Job? j; lock (gate) { j = jobs.FirstOrDefault(x => x.Step == "wait"); if (j == null) { working = false; break; } }
            var load = Path.Combine(Mods.Dir, "_load"); IDisposable? one = null;
            try
            {
                while ((one = Mods.Lock("work")) == null) { j.Stop.Token.ThrowIfCancellationRequested(); Thread.Sleep(500); }      // (the other Calypso loads one)
                if (Directory.Exists(load)) foreach (var x in Directory.GetDirectories(load)) Links.Clear(x);           // cut off while it was unpacked
                One(j, load, j.Stop.Token).GetAwaiter().GetResult(); Look(false); Step(j, "done", 0); if (j.Stop.IsCancellationRequested) Log.Write("mods: " + j.Mod + ": stopped too late, it is here");      // (it stands in the list before it is said to be done: the pages look there for what to say of it)
            }
            catch (Exception e) when (j.Stop.IsCancellationRequested) { Log.Write("mods: " + j.Mod + " stopped by the player" + (e is OperationCanceledException ? "" : " (" + e.Message + ")")); }      // (a line that is cut in the middle says so in many ways)
            catch (Exception e)
            {
                Log.Write("mods: " + j.Mod + ": " + (e is GameBanana.Failed or ModPack.Refused ? e.Message : e.ToString()));
                j.Why = e is GameBanana.Failed f ? f.Word : e is ModPack.Refused r ? Word(r.Why) : Os.FullDisc(e) ? "room" : "write"; if (e is ModPack.Refused { Need: > 0 } n) j.Need = n.Need; j.Step = "failed";
            }
            if (Directory.Exists(load) && j.Why is not ("noanswer" or "nocalypso" or "other")) Links.Gone(load);      // (tried for a second: a virus scanner may be reading it. Broken off, or to be asked about anew: what is loaded stays for the next try)
            one?.Dispose(); Look(true);
        }
        Tell();
    }
    static long told;
    static void Step(Job j, string step, long done) { lock (gate) { var same = j.Step == step; j.Step = step; j.Done = done; Rate(j, same); if (same && Environment.TickCount64 - told < 200) return; told = Environment.TickCount64; } Tell(); }

    static void Rate(Job j, bool same)      // gate held; a mean over the last seconds
    {
        var t = Environment.TickCount64; if (j.Step != "load") { j.Speed = 0; j.RateAt = 0; return; } if (!same || j.RateAt == 0) { j.RateAt = t; j.RateFrom = j.Done; return; }
        if (t - j.RateAt < 1000) return; var r = Math.Max(0, j.Done - j.RateFrom) * 1000 / (t - j.RateAt); j.Speed = j.Speed == 0 ? r : (j.Speed * 2 + r) / 3; j.RateAt = t; j.RateFrom = j.Done;
    }

    static async Task One(Job j, string load, CancellationToken c)
    {
        var m = await GameBanana.Look(j.Mod, 0, true, c) ?? throw new GameBanana.Failed("gone", "not there any more"); j.Name = m.Name; var (can, why, ways) = await Judge(m, c); lock (gate) if (rows.FirstOrDefault(r => r.M.Id == j.Mod) is { } r0) { r0.M = m; r0.Can = can; r0.Why = why; r0.Ways = ways; }
        if (can != 1) throw new GameBanana.Failed(why, "cannot be used: " + why);
        var had = Here().FirstOrDefault(x => x.From?.Mod == j.Mod)?.From; var way = ways.FirstOrDefault(w => w.Item1.Id == j.File && w.Item2 == j.No);
        if (j.File != 0 && j.Update) way = ways.FirstOrDefault(w => w.Item1.Id == j.File && w.Item3.Name == had?.Choice) is { Item1: not null } same0 ? same0 : ways.FirstOrDefault(w => w.Item1.Id == j.File);
        if (j.File != 0 && way.Item1 == null && ways[0].Item3.Program != null) { lock (gate) if (newer.ContainsKey(j.Mod)) newer[j.Mod] = new(m, ways[0].Item1, ways[0].Item3, false); throw new GameBanana.Failed("newer", "he was asked about file " + j.File + ", now it is " + ways[0].Item1.Id); }
        if (j.File == 0) way = had != null && ways.FirstOrDefault(w => w.Item3.Name == had.Choice) is { Item1: not null } same ? same : ways[0]; if (way.Item1 == null) throw new GameBanana.Failed("gone", "that file is not there any more");
        var (f, _, choice) = way; lock (gate) { j.File = f.Id; j.Total = f.Size; j.Plays = choice.Program is { Kind: not ModPack.Kind.Tool }; }
        if (choice.Program != null && !j.Sure) throw new GameBanana.Failed("ask", "it brings its own program, and he was not asked"); if (choice.Program != null && !PlayerSetup.Done) throw new ModPack.Refused(ModPack.No.Setup);
        long need = f.Size * 2 + ModPack.Spare, free = ModPack.Free(); if (free >= 0 && free < need) throw new ModPack.Refused(ModPack.No.Room, "", need);
        Directory.CreateDirectory(load); foreach (var x in Directory.GetFiles(load)) if (!GameBanana.Mine(f.Id + ".part", Path.GetFileName(x)) && Path.GetFileNameWithoutExtension(x).Length != 64) File.Delete(x);
        var part = Path.Combine(load, f.Id.ToString(CultureInfo.InvariantCulture) + ".part"); Log.Write("mods: " + j.Mod + ": loading " + f.Id + ", " + f.Size + " bytes");
        var sha = await GameBanana.Load(f, part, (s, n) => Step(j, s, n), c);
        // the archive itself, whatever the list of names said
        var v = ModPack.Look(part, ModPack.Here()); if (!v.Yes) throw new ModPack.Refused(v.Why, v.Which);
        var real = v.Choices.FirstOrDefault(x => x.Name == choice.Name) ?? (v.Choices.Count == 1 ? v.Choices[0] : throw new ModPack.Refused(ModPack.No.Unknown, "not what the list said")); if (real.Program?.Kind != choice.Program?.Kind || real.Program?.Play != choice.Program?.Play) throw new ModPack.Refused(ModPack.No.Evil, "another program than the list said");
        lock (gate) j.Total = real.Parts.Sum(p => p.Size); Step(j, "unpack", 0); var to = Path.Combine(load, "mod"); ModPack.Unpack(part, real, to, (d, _) => Step(j, "unpack", d), c); if (real.Program is { } run) { await House(j, m, f, real, run, part, sha, to, load, c); return; }
        Mods.Prepare([to], (d, all) => { lock (gate) j.Total = all; Step(j, "unpack", d); }, c);
        if (!File.Exists(Path.Combine(to, "preview.jpg")) && !File.Exists(Path.Combine(to, "preview.png")))
            try { if (await GameBanana.Picture(m, c) is { } p) File.Copy(p, Path.Combine(to, GameBanana.Mime(File.ReadAllBytes(p)) == "image/png" ? "preview.png" : "preview.jpg")); } catch (IOException) { }
        c.ThrowIfCancellationRequested();
        var id = Mods.Put(to, new Mods.Origin(m.Id, f.Id, f.Name, choice.Name, f.Md5, sha, f.Size, f.Date, DateTimeOffset.UtcNow.ToUnixTimeSeconds(), m.Name, m.Author, f.Version.Length > 0 ? f.Version : m.Version, m.Licence, m.Page));
        if (!j.Update) Mods.Set(id, true); lock (gate) newer.Remove(j.Mod);
    }
    /// <summary>One with a program: the package goes into a house of its own, whole. Of a tool the mod it makes goes into mods\ as every other.</summary>
    static async Task House(Job j, GameBanana.Entry m, GameBanana.Pack f, ModPack.Choice real, ModPack.Run run, string part, string sha, string to, string load, CancellationToken c)
    {
        var recipe = ModRecipes.Of(m.Id, f.Id); var programs = new SortedDictionary<string, long>(StringComparer.Ordinal); foreach (var p in real.Parts) if (ModPack.IsProgram(p.To)) programs[p.To] = new FileInfo(Path.Combine(to, Os.Native(p.To))) is { Exists: true } i ? i.Length : throw new ModPack.Refused(ModPack.No.Taken, p.To);
        var o = new Mods.Origin(m.Id, f.Id, f.Name, real.Name, f.Md5, sha, f.Size, f.Date, DateTimeOffset.UtcNow.ToUnixTimeSeconds(), m.Name, m.Author, f.Version.Length > 0 ? f.Version : m.Version, m.Licence, m.Page, m.Text); string[][]? data = null; var mod = Path.Combine(load, "data");
        if (run.Data != null) { ModPack.Unpack(part, run.Data with { Program = null }, mod, stop: c); Mods.Prepare([mod], null, c); data = run.Data.Parts.Select(p => new[] { real.Parts.First(x => x.From == p.From).To, p.To }).ToArray(); }
        try { if (await GameBanana.Picture(m, c) is { } p) { var png = GameBanana.Mime(File.ReadAllBytes(p)) == "image/png"; File.Copy(p, Path.Combine(to, png ? "house.png" : "house.jpg")); if (data != null) File.Copy(p, Path.Combine(mod, png ? "preview.png" : "preview.jpg"), true); } } catch (IOException) { }
        // for which Calypso: now the package itself can be asked. When that means much more than he said yes to (an older game is built, its cars are loaded), he is asked anew
        var names = real.Parts.Select(p => p.To).ToList(); var said = ModHouse.Besides(ModMade.For(run.Kind, m, f, names).Version, run.Kind); ModMade.Look(m, f.Id, to, names); var (version, why) = ModMade.For(run.Kind, m, f, names); var is_ = ModHouse.Besides(version, run.Kind); Log.Write("mods: " + m.Id + ": made for Calypso " + version + ": " + why);
        if (is_.No && !said.No) throw new ModPack.Refused(ModPack.No.Old, "Calypso " + version); if (is_.Make && !said.Make || is_.Load > said.Load + (100 << 20)) throw new GameBanana.Failed("other", "he was not told that it needs Calypso " + version);
        await ModHouse.Build(to, load, o, new(run.Kind, run.Play, run.Mods.ToArray(), version, o.Taken, programs, data, null, 1), recipe, (s, d, t) => { lock (gate) j.Total = t; Step(j, s, d); }, c);
        if (data != null) { var id = Mods.Put(mod, o); if (!j.Update) Mods.Set(id, true); } lock (gate) newer.Remove(j.Mod);
    }

    // ------------------------------------------------------------------------------------------------------------- what is here
    /// <summary>Those in mods\ and those with a house. A tool and the mod it makes are one.</summary>
    static List<Mods.Mod> Here()
    {
        var l = Mods.List(); foreach (var h in ModHouse.List()) if (l.FindIndex(m => m.From?.Mod == h.Number) is >= 0 and var i) l[i] = l[i] with { House = h.House }; else l.Add(h); return l;
    }
    /// <summary>The folder is read again: those that are on first, the one that wins on top, then the others by name.</summary>
    public static void Look(bool tell)
    {
        var l = new List<Mine>(); var order = new List<string>(); var all = new List<Mods.Mod>();
        try { all = Here(); order = Mods.Order(); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + e.Message); }
        int At(string id) { var i = order.FindIndex(o => o.Equals(id, StringComparison.OrdinalIgnoreCase)); return i < 0 ? int.MaxValue : i; }
        all = all.OrderBy(m => m.On ? At(m.Id) : int.MaxValue).ThenBy(m => m.Name, StringComparer.OrdinalIgnoreCase).ToList(); var changes = all.ToDictionary(m => m.Id, m => Mods.Changes(m.Id));
        foreach (var m in all)
        {
            Newer? up; lock (gate) up = m.From != null && newer.TryGetValue(m.Number, out var n) && (n.Again || n.F.Id != m.From.File) ? n : null;
            l.Add(new(m, up?.F.Id ?? 0, up?.F.Size ?? 0, string.Join(", ", all.Where(o => o != m && o.On && changes[o.Id].Overlaps(changes[m.Id])).Select(o => o.Name).Take(3)), m.Picture == null ? null : Path.Combine(Mods.Dir, m.Id, m.Picture)) { New = up });
        }
        lock (gate) { mine = l; changed = changes; problems = Mods.Problems.ToList(); back = Mods.CanTurnBack(); mineKnown = true; } if (tell) Tell();
    }
    static Dictionary<string, HashSet<string>> changed = new();
    static void Known()
    {
        lock (gate) if (mineKnown) return; Look(false);
        try { var load = new DirectoryInfo(Path.Combine(Mods.Dir, "_load")); if (load.Exists && load.LastWriteTimeUtc < DateTime.UtcNow.AddDays(-1)) using (var one = Mods.Lock("work")) if (one != null) load.Delete(true); }      // (broken off and never gone on with)
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
    }
    static string Folder(int number) { Known(); lock (gate) return mine.FirstOrDefault(m => m.M.Number == number)?.M.Id ?? throw new IOException("There is no mod " + number + "."); }

    public static void Set(int number, bool on) { var id = Folder(number); if (id.StartsWith("_play/", StringComparison.Ordinal)) throw new IOException("it is played by itself"); Mods.Set(id, on); Look(true); }
    public static void Top(int number) => Set(number, true);                    // (turning one on puts it first)
    public static void Remove(int number) { var id = Folder(number); ModHouse.Remove(number); if (!id.StartsWith("_play/", StringComparison.Ordinal)) Mods.Remove(id); lock (gate) jobs.RemoveAll(j => j.Mod == number && j.Step is "done" or "failed"); Look(true); }
    public static void AllOff() { Mods.AllOff(); Look(true); }
    public static void BackOn() { Mods.BackOn(); Look(true); }

    /// <summary>Is there something newer of those that are here? Asked at most once an hour, and only when he looks at them.</summary>
    public static void Updates()
    {
        lock (gate) { if (updatesAt >= 0 && Environment.TickCount64 - updatesAt < 3_600_000) return; updatesAt = Environment.TickCount64; } Known();
        Task.Run(async () =>
        {
            foreach (var m in Here().Where(m => m.From is { File: > 0 }))
                try
                {
                    var e = await GameBanana.Look(m.Number, 0, true, default); if (e == null) { lock (gate) gone.Add(m.Number); continue; }
                    var (can, _, ways) = await Judge(e, default); if (can != 1) continue; var w = ways.FirstOrDefault(w => w.Item3.Name == m.From!.Choice); if (w.Item1 == null) w = ways[0];
                    if (w.Item1.Id != m.From!.File && w.Item1.Date > m.From.Date) lock (gate) newer[m.Number] = new(e, w.Item1, w.Item3, false);
                    else if (w.Item1.Id == m.From.File && w.Item3.Program != null && m.House is { Rule: 0, Play: not "?" } h && Wrong(m.Number, h, e, w.Item1, w.Item3)) lock (gate) newer[m.Number] = new(e, w.Item1, w.Item3, true);
                }
                catch (Exception x) { Log.Write("mods: " + m.Id + ": " + x.Message); if (x is GameBanana.Failed { Word: "noanswer" }) { lock (gate) updatesAt = -1; break; } }
            Look(true);
        });
    }
    /// <summary>Is it in a house of another game than its file is made for? What a launcher up to 1.1.8 has put in is looked at here.</summary>
    static bool Wrong(int mod, ModHouse.House h, GameBanana.Entry e, GameBanana.Pack f, ModPack.Choice c)
    {
        var at = ModHouse.Of(mod); var names = h.Programs.Keys.Concat(h.Mods.SelectMany(d => Links.Below(Path.Combine(at, Os.Native(d)), d + "/").Select(x => x.Name))).Distinct().ToList(); ModMade.Look(e, f.Id, at, names); var (v, why) = ModMade.For(h.Kind, e, f, c.Parts.Select(p => p.To));
        if (ModMade.Of(v)?.Id is not { } id || ModMade.Of(h.Version)?.Id is not { } has || id == has) return false; Log.Write("mods: " + mod + " was put in for Calypso " + h.Version + ", its file is made for " + v + ": " + why); return true;
    }
    static readonly HashSet<int> gone = new();
    /// <summary>number 0: all that have one, but for those with a program: a new program is asked about anew.</summary>
    public static void Update(int number, int file = 0, bool sure = false) { Known(); List<(int, bool)> l; lock (gate) l = mine.Where(m => m.Update != 0 && (number == 0 ? m.M.House == null : m.M.Number == number)).Select(m => (m.M.Number, m.M.House != null)).ToList(); foreach (var (n, house) in l) Get(n, house ? file : 0, 0, true, sure); }

    // ------------------------------------------------------------------------------------------------------------- as it is now
    public sealed record View(string Kind, string Words, bool Busy, bool More, string Say, int Back, IReadOnlyList<ViewRow> Rows, IReadOnlyList<ViewMine> Mine, IReadOnlyList<Job> Jobs, IReadOnlyList<string> Problems);
    public sealed record ViewRow(GameBanana.Entry M, int Can, string Why, int Have, GameBanana.Pack? File, int Files, int Textures, bool Balance, string Same, string? Picture, IReadOnlyList<(GameBanana.Pack F, int No, ModPack.Choice C)> Ways, Prog? Prog);
    /// <summary>What the question says of a mod with a program. Version: the Calypso it is made for, when that is not this one; Load: how much of that has to be loaded, about; Make: its game is built here first; No: that can not be done. Own: its save (Saves). File: the file he is asked about.
    /// How: where it is in the game, or what to do first. Hand: what lies there of an older one, put in by hand.</summary>
    public sealed record Prog(ModPack.Kind Kind, string Version, long Load, bool Make, bool No, int Own, int File, string How, string[] Hand);
    static Prog Program(ModPack.Choice c, GameBanana.Entry m, GameBanana.Pack f) { var k = c.Program!.Kind; var r = ModRecipes.Of(m.Id, f.Id); var v = ModMade.For(k, m, f, c.Parts.Select(p => p.To)).Version; var b = ModHouse.Besides(v, k); return new(k, v == Updater.Installed ? "" : v, b.Load, b.Make, b.No, Saves(k, r), f.Id, r.How, ModHouse.ByHand(c)); }
    /// <summary>0: it is played with the player's own save, as every mod in mods\. 1: with one of its own. 2: with one of its own that starts as a copy of his. What he earns there stays there, and goes with REMOVE.</summary>
    public static int Saves(ModPack.Kind k, ModRecipes.Recipe r) => k == ModPack.Kind.Tool ? 0 : r.OwnSave ? 1 : 2;
    /// <summary>He said yes: what lies there of an older one, put in by hand, is taken away (ModHouse.Away).</summary>
    public static void Away(int mod) { ModPack.Choice? c; lock (gate) c = rows.FirstOrDefault(r => r.M.Id == mod)?.Ways.FirstOrDefault().C; if (c != null) ModHouse.Away(ModHouse.ByHand(c)); Look(true); }
    /// <summary>Prog: what an update of one with a program brings, as in a ViewRow. Again: Newer.</summary>
    public sealed record ViewMine(Mods.Mod M, int Update, long UpdateSize, string Same, string? Picture, bool Gone, Prog? Prog, bool Again);

    public static View Now()
    {
        Known();
        lock (gate)
        {
            ViewRow R(Row r)
            {
                var have = mine.FirstOrDefault(m => m.M.From?.Mod == r.M.Id); var c = r.Ways.Count > 0 ? r.Ways[0].C : null; var same = "";
                if (c != null)
                {
                    var s = c.Parts.Select(p => p.To.StartsWith("files/", StringComparison.Ordinal) ? p.To[6..].ToLowerInvariant() : p.To.StartsWith("textures/", StringComparison.Ordinal) ? Path.GetFileNameWithoutExtension(p.To).ToLowerInvariant() : p.To == "balance.csv" ? "balance" : "").Where(x => x.Length > 0).ToHashSet(StringComparer.Ordinal);
                    same = string.Join(", ", mine.Where(m => m.M.On && m != have && changed.TryGetValue(m.M.Id, out var o) && o.Overlaps(s)).Select(m => m.M.Name).Take(3));
                }
                var prog = c?.Program == null ? null : Program(c, r.M, r.Ways[0].F); var no = prog == null ? "" : !PlayerSetup.Done ? "setup" : prog.No ? "old" : "";
                return new(r.M, no.Length == 0 ? r.Can : 2, no.Length == 0 ? r.Why : no, have == null ? 0 : have.M.On ? 2 : 1, r.File, prog is { Kind: not ModPack.Kind.Tool } ? 0 : c?.Files ?? 0, prog is { Kind: not ModPack.Kind.Tool } ? 0 : c?.Textures ?? 0, prog is not { Kind: not ModPack.Kind.Tool } && (c?.Balance ?? false), same, r.Picture, r.Ways, prog);
            }
            // (one that GameBanana warns of is not in the list before it is known why; those that cannot be used come last)
            var shown = rows.Where(r => r.M.Looked || !r.M.Rated).Select(R).OrderBy(r => r.Can == 2 && r.Have == 0).ToList();
            return new(kind, words, listing > 0 || looking, more, say, back, shown, mine.Select(m => new ViewMine(m.M, m.Update, m.UpdateSize, m.Same, m.Picture, gone.Contains(m.M.Number), m.New is { C.Program: not null } u ? Program(u.C, u.M, u.F) : null, m.New?.Again ?? false)).ToList(),
                jobs.Select(j => new Job { Mod = j.Mod, File = j.File, No = j.No, Name = j.Name, Step = j.Step, Why = j.Why, Done = j.Done, Total = j.Total, Need = j.Need, Speed = j.Speed, Update = j.Update, Plays = j.Plays }).ToList(), problems);
        }
    }

    /// <summary>For the launcher's page. Pictures by the mod's number: https://disc.calypso/gb/&lt;number&gt;.</summary>
    public static JsonObject Node()
    {
        var v = Now(); var gb = new JsonArray(); var my = new JsonArray(); var js = new JsonArray(); var wrong = new JsonArray(); foreach (var p in v.Problems) wrong.Add(p);
        foreach (var r in v.Rows)
        {
            var ways = new JsonArray(); if (r.Ways.Count > 1) foreach (var (f, no, c) in r.Ways) ways.Add(new JsonObject { ["file"] = f.Id, ["no"] = no, ["name"] = c.Name.Length > 0 && r.Ways.Count(x => x.F == f) > 1 ? c.Name : f.Name, ["size"] = f.Size, ["text"] = f.Text, ["version"] = f.Version });
            gb.Add(new JsonObject
            {
                ["n"] = r.M.Id, ["name"] = r.M.Name, ["author"] = r.M.Author, ["version"] = r.File?.Version is { Length: > 0 } x ? x : r.M.Version, ["text"] = r.M.Text, ["licence"] = r.M.Licence, ["likes"] = r.M.Likes, ["can"] = r.Can, ["why"] = r.Why, ["have"] = r.Have,
                ["flashing"] = r.M.Flashing, ["size"] = r.File?.Size ?? 0, ["files"] = r.Files, ["textures"] = r.Textures, ["balance"] = r.Balance, ["same"] = r.Same, ["picture"] = r.Picture != null, ["ways"] = ways,
                ["prog"] = r.Prog is not { } g ? null : Brings(g, r.Ways[0].No),
            });
        }
        foreach (var m in v.Mine)
            my.Add(new JsonObject
            {
                ["n"] = m.M.Number, ["id"] = m.M.Id, ["name"] = m.M.Name, ["author"] = m.M.Author, ["version"] = m.M.Version, ["text"] = m.M.Text, ["licence"] = m.M.From?.Licence ?? "", ["files"] = m.M.Files, ["textures"] = m.M.Textures, ["balance"] = m.M.Balance, ["on"] = m.M.On,
                ["update"] = m.Update != 0, ["newer"] = m.Update, ["size"] = m.UpdateSize, ["same"] = m.Same, ["picture"] = m.Picture != null, ["ours"] = m.M.From != null, ["gone"] = m.Gone, ["house"] = m.M.House is not { } h ? null : Room(m.M.Number, h), ["prog"] = m.Prog is not { } g ? null : Brings(g, 0), ["again"] = m.Again,
            });
        foreach (var j in v.Jobs) js.Add(new JsonObject { ["n"] = j.Mod, ["name"] = j.Name, ["step"] = j.Step, ["why"] = j.Why, ["done"] = j.Done, ["total"] = j.Total, ["need"] = j.Need, ["speed"] = j.Speed, ["plays"] = j.Plays });
        var said = new JsonArray(); foreach (var s in ModProgram.Words) said.Add(new JsonObject { ["id"] = s.Id, ["n"] = s.Mod, ["name"] = s.Name, ["word"] = s.Word, ["text"] = s.Word == "save" ? "" : s.Text });
        var run = ModProgram.Now is not { } g0 ? null : new JsonObject { ["n"] = g0.Mod, ["name"] = g0.Name, ["what"] = g0.What, ["step"] = g0.Step };
        return new JsonObject { ["kind"] = v.Kind, ["words"] = v.Words, ["busy"] = v.Busy, ["more"] = v.More, ["say"] = v.Say, ["back"] = v.Back, ["list"] = gb, ["mine"] = my, ["jobs"] = js, ["problems"] = wrong, ["run"] = run, ["said"] = said };
    }
    static JsonObject Brings(Prog g, int no) => new() { ["kind"] = Kind(g.Kind), ["version"] = g.Version, ["load"] = g.Load, ["make"] = g.Make, ["own"] = g.Own, ["file"] = g.File, ["no"] = no, ["how"] = g.How, ["hand"] = Texts(g.Hand) };
    static string Kind(ModPack.Kind k) => k.ToString().ToLowerInvariant();
    static JsonArray Texts(IEnumerable<string> l) { var a = new JsonArray(); foreach (var x in l) a.Add(x); return a; }
    static JsonObject Room(int mod, ModHouse.House h) => new() { ["kind"] = Kind(h.Kind), ["version"] = h.Version == Updater.Installed ? "" : h.Version, ["own"] = Saves(h.Kind, ModRecipes.Of(mod, 0)), ["buttons"] = Texts(ModProgram.Buttons(mod, h).Select(b => b.Label)), ["bad"] = h.Play == "?", ["how"] = ModHouse.How(mod), ["first"] = ModHouse.First(mod), ["needs"] = ModHouse.Needs(mod) };

    /// <summary>The picture of a mod by its number, for the launcher's page: one that is known here, never a name from outside.</summary>
    public static bool TryPicture(string number, out byte[] body, out string mime)
    {
        body = []; mime = ""; if (!int.TryParse(number, NumberStyles.None, CultureInfo.InvariantCulture, out var n) || PictureOf(n) is not { } f) return false;
        try { if (new FileInfo(f).Length > 16 << 20) return false; body = File.ReadAllBytes(f); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return false; }
        if (GameBanana.Mime(body) is not { } m) { body = []; return false; } mime = m; return true;
    }
    public static string? PictureOf(int number) { lock (gate) return rows.FirstOrDefault(r => r.M.Id == number)?.Picture ?? mine.FirstOrDefault(m => m.M.Number == number)?.Picture; }
}
