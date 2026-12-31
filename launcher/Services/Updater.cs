// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Diagnostics;
using System.IO.Compression;
using System.Net;
using System.Net.Http.Headers;
using System.Security.Cryptography;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>Calypso updates itself (a player's Calypso only, and only while Paths.UpdateServer names an address): asks for the signed list, tells the page when there is something
/// newer, loads what has changed into calypso-update\files and hands over to UpdateStep, which puts it in place while nobody uses it. Nothing about the player is sent.
/// It lies in a release on GitHub (UpdateServer = .../releases/latest/download/): update-list.txt and the packs, zip files with flat names, each named by its checksum (tools\update_list.py). GitHub leads
/// every request on to another https address; what comes from there counts only when it is as the signed list says. A new release in the middle of a download: its packs have other names, the
/// old ones are gone, so the list is asked for once more and the loading begins anew with it. In calypso-update\: list.txt, files\, step\ (the program that does it), old\ + journal.json (the way back), now.json, said.txt.</summary>
public static class Updater
{
    static readonly object gate = new();
    static readonly SemaphoreSlim asking = new(1, 1);
    static string phase = "none", trouble = "";
    static UpdateList? list;
    static long total, done, asked = long.MinValue / 2;
    static CancellationTokenSource? stop;
    static bool wants;                                      // he said UPDATE NOW: goes on when the game has ended

    /// <summary>Something of Status() has changed.</summary>
    public static event Action? Changed;
    /// <summary>Everything is loaded and nobody plays: the launcher closes for UpdateStep.</summary>
    public static event Action? Go;

#if UPDATE_TEST
    static string Env(string n, string or) => Environment.GetEnvironmentVariable(n) is { Length: > 0 } v ? v : or;
    public static string Server => Env("CALYPSO_UPDATE_SERVER", Paths.UpdateServer);
    public static string Key => Env("CALYPSO_UPDATE_KEY", Paths.UpdateKey);
    static long Free() => long.TryParse(Env("CALYPSO_UPDATE_FREE", ""), out var n) ? n : Os.Drive(Paths.Root).AvailableFreeSpace;
    static readonly long fullAt = long.TryParse(Env("CALYPSO_UPDATE_FULL_AT", ""), out var n) ? n : long.MaxValue;
    static bool Allowed(Uri u) => u.Scheme == "https" || u.Scheme == "http" && u.Host.StartsWith("127.0.0.");
#else
    public static string Server => Paths.UpdateServer;
    public static string Key => Paths.UpdateKey;
    static long Free() => Os.Drive(Paths.Root).AvailableFreeSpace;
    static bool Allowed(Uri u) => u.Scheme == "https";
#endif

    public static bool On => Server.Length > 0 && Key.Length > 0 && Paths.Player && Uri.TryCreate(Server, UriKind.Absolute, out var u) && Allowed(u);

    public static string Dir => Path.Combine(Paths.Root, "calypso-update");
    public static string ListFile => Path.Combine(Dir, "list.txt");
    public static string FilesDir => Path.Combine(Dir, "files");
    static string SaidFile => Path.Combine(Dir, "said.txt");
    static string BadFile => Path.Combine(Dir, "bad.txt");
    static string NowFile => Path.Combine(Dir, "now.json");

    static JsonNode? Release { get { try { return JsonNode.Parse(File.ReadAllText(Path.Combine(Paths.Root, "engine", "release.json"))); } catch (Exception) { return null; } } }
    /// <summary>The version this folder holds (engine\release.json).</summary>
    public static string? Installed => Release?["version"]?.GetValue<string>();

    static readonly HttpClient http = new(new SocketsHttpHandler { UseCookies = false, AllowAutoRedirect = false, ConnectTimeout = TimeSpan.FromSeconds(8), PooledConnectionLifetime = TimeSpan.FromMinutes(5) }) { Timeout = Timeout.InfiniteTimeSpan };

    internal static async Task<HttpResponseMessage> Get(string what, long from, CancellationToken c, string? of = null)
    {
        var at = new Uri(new Uri((of ?? Server).TrimEnd('/') + "/"), what);
        for (int led = 0; ; led++)
        {
            var q = new HttpRequestMessage(HttpMethod.Get, at); q.Headers.UserAgent.ParseAdd("Calypso");
            if (from > 0) q.Headers.Range = new RangeHeaderValue(from, null);
            var r = await http.SendAsync(q, HttpCompletionOption.ResponseHeadersRead, c);
            if ((int)r.StatusCode is not (301 or 302 or 303 or 307 or 308)) return r;
            var to = r.Headers.Location is { } l ? new Uri(at, l) : null; r.Dispose();                    // anywhere, but by https only: what is loaded is known by its signature and its checksum, not by its place
            if (to == null || led == 5 || !Allowed(to)) throw new InvalidDataException("led away to " + (to?.Host ?? "nowhere"));
            at = to;
        }
    }

    /// <summary>Both lists lie in the same release. What is the same in them travels in the same packs; the Linux one has the Linux launcher in the place of Calypso.exe.</summary>
    internal static string ListName => Os.Linux ? "update-list-linux.txt" : "update-list.txt";

    // ---------------- is there something newer? ----------------
    static async Task<byte[]> Newest(CancellationToken c)
    {
        using var r = await Get(ListName, 0, c); r.EnsureSuccessStatusCode();
        using var s = await r.Content.ReadAsStreamAsync(c); using var m = new MemoryStream(); var b = new byte[65536];
        for (int n; (n = await s.ReadAsync(b, c)) > 0;) { m.Write(b, 0, n); if (m.Length > 8 << 20) throw new InvalidDataException("the list has no end"); }
        return m.ToArray();
    }
    /// <summary>Asks unless it was asked less than maxAge ago. Never throws: without an answer everything stays as it is.</summary>
    public static async Task Check(TimeSpan maxAge)
    {
        if (!On) return;
        await asking.WaitAsync();
        try
        {
            lock (gate) if (phase is "loading" or "waiting" or "placing" || Environment.TickCount64 - asked < maxAge.TotalMilliseconds) return;
            asked = Environment.TickCount64; using var c = new CancellationTokenSource(TimeSpan.FromSeconds(15));
            var bytes = await Newest(c.Token); var l = UpdateList.Read(bytes, Key); var have = Installed;
            UpdateList? known = null; try { known = UpdateList.Read(File.ReadAllBytes(ListFile), Key); } catch (Exception) { }
            if (known != null && UpdateList.Newer(known.Version, l.Version)) { Log.Write("update: an old list, " + l.Version + "; " + known.Version + " was seen here before"); return; }      // signed once, but played again: whoever does that wants an old fault back
            Shell(l);
            if (!UpdateList.Newer(l.Version, have)) { Log.Write("update: " + l.Version + " is the newest, here is " + have); lock (gate) { if (phase is "loading" or "waiting" or "placing") return; phase = "none"; list = null; } Tell(); return; }
            try { if (File.ReadAllText(BadFile) == l.Version && (DateTime.UtcNow - File.GetLastWriteTimeUtc(BadFile)).TotalDays is >= 0 and < 3) {      // (below zero: this PC's clock was wrong)
                    Log.Write("update: " + l.Version + " did not start here, not offered again before three days are over"); return; } } catch (IOException) { }
            // how much would it be? by what engine\release.json says; every file is looked at when it is loaded
            var was = Release?["files"] as JsonObject; 
            var other = l.Files.Where(f => was?[f.Key] is not JsonArray w || w[1]!.GetValue<string>() != f.Value.Sha).Select(f => f.Value.Sha).ToHashSet(); long need = Carry(l, other).Sum(k => Math.Max(0, k.Bytes - Have(k)));
            lock (gate)
            {
                if (phase is "loading" or "waiting" or "placing") return;                       // UPDATE NOW was pressed while the server answered: that list counts to the end
                UpdateStep.OwnFolder(); Directory.CreateDirectory(Dir); SafeFile.Write(ListFile, bytes);
                if (phase != "failed" || list?.Version != l.Version) { phase = "new"; trouble = ""; } list = l; total = need; done = 0;
            }
            Log.Write("update: " + l.Version + " is there, here is " + have + ", " + need + " bytes"); Tell();
        }
        catch (Exception e) { Log.Write("update: no answer: " + e.Message); }
        finally { asking.Release(); }
    }

    static string? shell;
    /// <summary>Linux: is the AppImage he starts too old? What is in it (Wine, the window's engine) no update of his folder can renew, so the page tells him.</summary>
    static void Shell(UpdateList l)
    {
#if LINUX
        var here = LinuxStart.CarriedVersion; lock (gate) shell = here != null && l.AppImage != null && UpdateList.Newer(l.AppImage, here) ? l.AppImage : null;
        if (shell != null) Log.Write("update: the AppImage is " + here + ", " + shell + " or newer is wanted");
#else
        lock (gate) shell = null;                // (there is no such thing on Windows)
#endif
    }

    static string Staged(string sha) => Path.Combine(FilesDir, sha);
    static string Part(UpdateList.Pack k) => Path.Combine(FilesDir, k.Sha + ".part");
    static long Have(UpdateList.Pack k) { var a = new FileInfo(Part(k)); return a.Exists ? a.Length : 0; }
    /// <summary>The packs that have to come for these files, without what is loaded already.</summary>
    static List<UpdateList.Pack> Carry(UpdateList l, ICollection<string> want) { var left = want.Where(h => !File.Exists(Staged(h))).ToHashSet(); return l.Packs.Where(k => k.Inside.Count(left.Remove) > 0).ToList(); }
    public static string Sha(string file) { using var f = File.OpenRead(file); return Convert.ToHexStringLower(SHA256.HashData(f)); }
    /// <summary>The same of a file that has just been loaded; it lies on the disc for certain when this returns.</summary>
    static string ShaKept(string file) { using var f = new FileStream(file, FileMode.Open, FileAccess.ReadWrite, FileShare.Read); f.Flush(true); return Convert.ToHexStringLower(SHA256.HashData(f)); }
    static void Tell() { try { Changed?.Invoke(); } catch (Exception e) { Log.Write("update: " + e.Message); } }

    // ---------------- UPDATE NOW ----------------
    public static void Now()
    {
        lock (gate)
        {
            if (list == null || phase is not ("new" or "failed")) return;
            phase = "loading"; trouble = ""; done = 0; wants = true; stop = new CancellationTokenSource();
        }
        Tell(); var l = list; var c = stop.Token;
        Task.Run(async () =>
        {
            string? no = null;
            try
            {
                for (int turn = 0; ; turn++)
                    try { await Load(l, c); break; }
                    catch (HttpRequestException e) when (turn < 3 && e.StatusCode is HttpStatusCode.NotFound or HttpStatusCode.Gone)
                    {
                        // a new release has come meanwhile: its list, and once more. What is loaded and the same in it is kept
                        var bytes = await Newest(c); var n = UpdateList.Read(bytes, Key); if (UpdateList.Newer(l.Version, n.Version) || n.Packs.Select(k => k.Sha).ToHashSet().SetEquals(l.Packs.Select(k => k.Sha))) throw;
                        Log.Write("update: " + l.Version + " is not there any more, now it is " + n.Version); SafeFile.Write(ListFile, bytes); var asks = n.Id != l.Id && n.Id != PlayerSetup.Id && PlayerSetup.WasDone;
                        l = n; lock (gate) { list = n; done = 0; total = n.Packs.Sum(k => k.Bytes); if (asks) { phase = "new"; wants = false; } } Tell();
                        if (asks) return;                    // this one prepares the game again, which he was not told: he is asked again
                    }
            }
            catch (Exception e) when (c.IsCancellationRequested) { Log.Write("update: stopped by the player (" + e.GetType().Name + ")"); lock (gate) { phase = "new"; wants = false; } Tell(); return; }
            catch (Exception e) { Log.Write("update: " + e); no = Why(e); }
            lock (gate) { phase = no == null ? "waiting" : "failed"; trouble = no ?? ""; }
            Tell(); if (no == null) Ready();
        });
    }
    public static void Stop() { lock (gate) if (phase == "loading") stop?.Cancel(); }

    sealed class Damaged(string what) : Exception(what);
    sealed class Room(long need, long free) : Exception("needs " + need + ", free " + free) { public readonly long Need = need, Free = free; }
    static bool Full(Exception e) => Os.FullDisc(e);
    static string Mb(long n) => Math.Max(1, (n + 999_999) / 1_000_000) + " MB";
    static string Why(Exception e) => e switch
    {
        Room r => "It needs " + Mb(r.Need) + ". This drive has " + Mb(r.Free) + " free.",
        Damaged => "A file arrived damaged. Nothing here was changed. Try again later.",
        _ when Full(e) => "The drive is full. Nothing here was changed.",
        HttpRequestException { StatusCode: not null } => "The server does not have all of it right now. Try again later.",
        UpdateStep.Elsewhere => "A folder of Calypso is a link to another place. Calypso can only update a folder of its own.",
        InvalidDataException => "The server does not have all of it right now. Try again later.",
        UnauthorizedAccessException => "Calypso cannot write in its folder. A virus scanner may be in the way.",
        _ => "The internet connection broke off. What is loaded stays.",
    };

    static async Task Load(UpdateList l, CancellationToken c)
    {
        UpdateStep.OwnFolder(); Directory.CreateDirectory(FilesDir);
        var want = new Dictionary<string, long>();
        foreach (var (p, f) in l.Files)
        {
            c.ThrowIfCancellationRequested(); if (want.ContainsKey(f.Sha)) continue;
            var here = UpdateStep.Full(p) ?? throw new UpdateStep.Elsewhere(p); var i = new FileInfo(here);
            if (!i.Exists || i.Length != f.Bytes || Sha(here) != f.Sha) want[f.Sha] = f.Bytes;
        }
        foreach (var h in want.Keys) if (File.Exists(Staged(h)) && Sha(Staged(h)) != h) File.Delete(Staged(h));
        var packs = Carry(l, want.Keys); var parts = packs.Select(Part).ToHashSet(StringComparer.OrdinalIgnoreCase);
        foreach (var old in Directory.GetFiles(FilesDir)) if (!parts.Contains(old) && !want.ContainsKey(Path.GetFileName(old))) File.Delete(old);      // of a version that is not the newest any more, or cut off while it was unpacked
        long have = packs.Sum(k => Math.Min(k.Bytes, Have(k))), all = packs.Sum(k => k.Bytes), need = all - have + want.Where(f => !File.Exists(Staged(f.Key))).Sum(f => f.Value) + 150_000_000, free = Free();
        if (free < need) throw new Room(need, free);
        lock (gate) { total = all; done = have; } Tell();
        await Parallel.ForEachAsync(packs.OrderByDescending(k => k.Bytes), new ParallelOptions { MaxDegreeOfParallelism = 4, CancellationToken = c }, async (k, t) => await One(k, want, t));
        if (want.Keys.FirstOrDefault(h => !File.Exists(Staged(h))) is { } lost) throw new Damaged(lost);
        Log.Write("update: " + want.Count + " files in " + packs.Count + " packs loaded, " + all + " bytes, " + have + " of them were there");
    }

    static async Task One(UpdateList.Pack k, Dictionary<string, long> want, CancellationToken c)
    {
        var part = Part(k);
        for (int again = 0, damaged = 0; ; again++)
        {
            try
            {
                long at = File.Exists(part) ? new FileInfo(part).Length : 0; if (at > k.Bytes) { File.Delete(part); Add(-at); at = 0; }
                if (at < k.Bytes) await Fetch(k, part, at, c);
                if (new FileInfo(part).Length == k.Bytes && Sha(part) == k.Sha) { Unpack(k, part, want, c); return; }
                long bad = new FileInfo(part).Length; File.Delete(part); Add(-bad); Log.Write("update: arrived damaged: " + k.Name);
                if (++damaged > 1) throw new Damaged(k.Name);
            }
            catch (Exception e) when (again < 3 && !c.IsCancellationRequested && e is not (Damaged or InvalidDataException or UpdateStep.Elsewhere or UnauthorizedAccessException) && !Full(e) && e is not HttpRequestException { StatusCode: HttpStatusCode.NotFound or HttpStatusCode.Gone or HttpStatusCode.Forbidden })
            {
                Log.Write("update: once more: " + e.Message); await Task.Delay(1000 << again, c);
            }
        }
    }

    /// <summary>Out of a pack that is as the list says: the files that are wanted, each looked at once more, none longer than the list says.</summary>
    static void Unpack(UpdateList.Pack k, string part, Dictionary<string, long> want, CancellationToken c)
    {
        using (var z = ZipFile.OpenRead(part))
            foreach (var h in k.Inside)
            {
                c.ThrowIfCancellationRequested(); if (!want.TryGetValue(h, out var size) || File.Exists(Staged(h))) continue;
                var to = Staged(h) + "." + k.Sha[..8] + ".new"; var b = new byte[1 << 17]; long at = 0;
                using (var s = (z.GetEntry(h) ?? throw new Damaged(h)).Open()) using (var o = new FileStream(to, FileMode.Create)) for (int n; at <= size && (n = s.Read(b)) > 0; at += n) o.Write(b, 0, n);
                if (at != size || ShaKept(to) != h) { File.Delete(to); throw new Damaged(h); }
                for (int i = 0; ; i++) try { File.Move(to, Staged(h), true); break; } catch (Exception e) when (i < 20 && e is IOException or UnauthorizedAccessException) { Thread.Sleep(100); }
            }
        for (int i = 0; ; i++) try { File.Delete(part); return; } catch (Exception e) when (i < 20 && e is IOException or UnauthorizedAccessException) { Thread.Sleep(100); }
    }

    static async Task Fetch(UpdateList.Pack f, string part, long at, CancellationToken c)
    {
        using var quiet = CancellationTokenSource.CreateLinkedTokenSource(c); quiet.CancelAfter(30000);        // half a minute without a byte: the line is gone
        try
        {
            using var r = await Get(f.Name, at, quiet.Token); r.EnsureSuccessStatusCode();
            if (at > 0 && (r.StatusCode != HttpStatusCode.PartialContent || r.Content.Headers.ContentRange?.From != at)) { Add(-at); at = 0; }      // a server that cannot go on in the middle
            using var s = await r.Content.ReadAsStreamAsync(quiet.Token);
            using var o = new FileStream(part, at > 0 ? FileMode.Append : FileMode.Create, FileAccess.Write, FileShare.Read);
            var b = new byte[1 << 17];
            for (int n; (n = await s.ReadAsync(b, quiet.Token)) > 0;)
            {
                quiet.CancelAfter(30000); if ((at += n) > f.Bytes) break;                                          // longer than the list says: seen as damaged
#if UPDATE_TEST
                if (Interlocked.Read(ref done) > fullAt) throw new IOException("There is not enough space on the disk.", Os.Linux ? 28 : unchecked((int)0x80070070));
#endif
                o.Write(b, 0, n); Add(n);
            }
            o.Flush(true);
            if (at < f.Bytes) throw new IOException("it ended after " + at + " of " + f.Bytes);
        }
        catch (OperationCanceledException) when (!c.IsCancellationRequested) { throw new IOException("no byte for half a minute"); }
    }

    static long told;
    static void Add(long n) { Interlocked.Add(ref done, n); var t = Environment.TickCount64; var was = Interlocked.Read(ref told); if (t - was > 250 && Interlocked.CompareExchange(ref told, t, was) == was) Tell(); }

    // ---------------- all of it is here ----------------
    /// <summary>Loaded, wanted, and neither a game nor a setup under way (nor Evil HD's own pictures after a game): the second step starts and the launcher closes. Asked again every two seconds.</summary>
    static void Ready()
    {
        while (true)
        {
            lock (gate) if (phase != "waiting" || !wants) return;
            EvilHdMaker.Hold(); if (GameLauncher.Close()) break;           // the pack would take hours: it goes on afterwards
            Thread.Sleep(2000);
        }
        lock (gate) phase = "placing";
        Tell();
        try { UpdateStep.Begin(); Go?.Invoke(); }
        catch (Exception e) { GameLauncher.Open(); Log.Write("update: the second step did not start: " + e); lock (gate) { phase = "failed"; trouble = Os.Linux ? "The update did not start. The log is logs/launcher.log." : "Windows did not let the update start. A virus scanner may be in the way."; } Tell(); }
    }
    /// <summary>Calypso is about to close for the update: no game starts now.</summary>
    public static bool Placing { get { lock (gate) return phase == "placing"; } }

    // ---------------- the way back ----------------
    /// <summary>A game has ended, or the setup after an update has failed: was the new version's game at its title once (UpdateStep.cs)?</summary>
    public static void GameEnded(int code) { try { if (UpdateStep.Ended(code)) Tell(); } catch (Exception e) { Log.Write("update: " + e.Message); } }
    /// <summary>He keeps the new version.</summary>
    public static void Stay() { UpdateStep.Stay(); Tell(); }
    /// <summary>He goes back to the version before. null, or why not now.</summary>
    public static string? Return()
    {
        if (UpdateStep.WayBack == null) return "The old version is not here any more.";
        lock (gate) if (phase is "loading" or "waiting" or "placing") return "Calypso is being updated. Stop that first.";
        EvilHdMaker.Hold(); if (!GameLauncher.Close()) return PlayerSetup.Running ? "The setup is running. Stop it first." : "Twisted Metal is running. Close it first.";
        var was = ""; lock (gate) { was = phase; phase = "placing"; }
        Tell();
        try { UpdateStep.GoBack(); Go?.Invoke(); return null; }
        catch (Exception e) { Log.Write("update: the way back: " + e); GameLauncher.Open(); lock (gate) phase = was; Tell(); return e is UpdateStep.Elsewhere ? Why(e) : Os.Linux ? "It did not start. The log is logs/launcher.log." : "Windows did not let it start. A virus scanner may be in the way."; }
    }

    // ---------------- the page ----------------
    /// <summary>null: there are no updates (no address). Else {phase, version, news, total, done, text, anew, said, arrived, back, here}; anew: this version prepares the game again; cars: only its new cars are made; back: the game of
    /// this version (here) did not get to its title, and the version of this number is still there.</summary>
    public static JsonObject? Status()
    {
        var back = Paths.Player ? UpdateStep.WayBack : null; if (!On && back == null) return null;
        lock (gate)
        {
            var o = new JsonObject { ["phase"] = phase, ["version"] = list?.Version, ["total"] = total, ["done"] = Interlocked.Read(ref done), ["text"] = trouble, ["anew"] = list != null && PlayerSetup.Id.Length > 0 && list.Id != PlayerSetup.Id && PlayerSetup.WasDone, ["cars"] = list != null && PlayerSetup.WasDone && list.Files.TryGetValue("engine/newcars.pack", out var pack) && pack.Sha != PlayerSetup.Cars(Paths.Root), ["said"] = said, ["arrived"] = arrived, ["back"] = back, ["appImage"] = shell, ["here"] = back == null ? null : Installed };
            var n = new JsonArray(); foreach (var x in list?.News ?? []) n.Add(x); o["news"] = n; return o;
        }
    }
    static string? said, arrived;
    /// <summary>He has seen it.</summary>
    public static void Seen() { lock (gate) said = arrived = null; }

    /// <summary>What is new in the version that runs, from its list. null: the page has its own words.</summary>
    public static JsonNode? News()
    {
        try { var o = JsonNode.Parse(File.ReadAllText(NowFile)); return o?["version"]?.GetValue<string>() == Installed ? o!["news"]!.DeepClone() : null; } catch (Exception) { return null; }
    }

    /// <summary>The page has drawn itself, so this version works: the way back is not needed any more. Then what the second step left to say.</summary>
    public static void Confirm()
    {
        try
        {
            if (!Directory.Exists(Dir)) return;
            if (UpdateStep.Works() is { } v)
            {
                arrived = v; Log.Write("update: " + v + " works");
                if (!Os.Linux) try { using var k = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Uninstall\Calypso", true); if (k?.GetValue("InstallLocation") is string at && at.Equals(Paths.Root, StringComparison.OrdinalIgnoreCase)) k.SetValue("DisplayVersion", v); } catch (Exception e) { Log.Write("update: Windows' list: " + e.Message); }      // (put there by Calypso-Setup.exe)
                try { var l = UpdateList.Read(File.ReadAllBytes(ListFile), Key); if (l.Version == v) { var n = new JsonArray(); foreach (var x in l.News) n.Add(x); SafeFile.Write(NowFile, System.Text.Encoding.UTF8.GetBytes(new JsonObject { ["version"] = v, ["news"] = n }.ToJsonString())); } } catch (Exception e) { Log.Write("update: its news: " + e.Message); }
            }
            ModHouse.Keep();                                                     // before the setup makes the new cars and before the old version goes: what mods made for it look for
            var told = File.Exists(SaidFile);
            if ((arrived != null || told) && PlayerSetup.WasDone && !PlayerSetup.Done) Log.Write("update: the game is prepared again: " + (PlayerSetup.Start(null) ?? "started"));
            if (told) { said = File.ReadAllText(SaidFile); File.Delete(SaidFile); Log.Write("update: said: " + said); }
        }
        catch (Exception e) { Log.Write("update: " + e.Message); }
    }
    public static void Say(string text) { try { SafeFile.Write(SaidFile, System.Text.Encoding.UTF8.GetBytes(text)); } catch (Exception e) { Log.Write("update: " + e.Message); } }
    public static void Bad(string version) { try { SafeFile.Write(BadFile, System.Text.Encoding.UTF8.GetBytes(version)); } catch (Exception e) { Log.Write("update: " + e.Message); } }
}
