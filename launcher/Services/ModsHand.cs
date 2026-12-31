// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Diagnostics;
using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>
/// The hand of the game's page MODS (tm_mods_page.cpp): the game asks nobody on the internet and unpacks nothing, this does (ModShop.cs). They talk
/// by two small files in mods\_hand, put in place whole:
///   do.txt    the game's: "calypso 1", "run &lt;16 hex&gt;", "on 1" while the page is open, then what was pressed, each with a number of its own
///   now.txt   ours: a beat, what is being loaded, and one line for each mod, its fields with a tab between them (Text() says which). No path stands in it;
///             a picture is pic_&lt;number&gt; beside it. After the line of a mod that brings its own program: prog (in the list) or house (when it is here)
/// The launcher does this while a game runs. On Windows it may be closed: the game then starts Calypso.exe --mods-hand (Alone), without a window, that
/// ends with the page or the game. One of them at a time (hand.lock).
/// </summary>
public static class ModsHand
{
    static string Dir => Path.Combine(Mods.Dir, "_hand");
    static readonly object gate = new(); static Thread? thread; static volatile bool again; static volatile int next; static volatile string nextWhat = "";

    /// <summary>For the open launcher.</summary>
    public static void Begin() { GameLauncher.Started += _ => Follow(); Task.Run(() => { if (GameLauncher.RunningGamePid() != 0) Follow(); }); }
    static void Follow()
    {
        lock (gate)
        {
            if (thread is { IsAlive: true }) return; again = false; next = 0; nextWhat = "";
            thread = new Thread(() =>
            {
                try
                {
                    IDisposable? one; while ((one = Mods.Lock("hand")) == null) { if (GameLauncher.RunningGamePid() == 0) return; Thread.Sleep(1000); }
                    using (one) new Hand().Run(() => GameLauncher.RunningGamePid() != 0, false);
                }
                catch (Exception e) { Log.Write("mods: " + e); }
            }) { IsBackground = true, Name = "Calypso mods hand" }; thread.Start();
        }
    }
    /// <summary>He said RESTART NOW in the game, and it is gone: once.</summary>
    public static bool Again() { var a = again; again = false; return a; }
    /// <summary>He said PLAY on a mod that brings its own program, and the game is gone for it: its number, once. 0: none. What: the word on another of its buttons, or nothing (ModProgram.Start knows which there are).</summary>
    public static (int Mod, string What) Next() { var n = (next, nextWhat); next = 0; nextWhat = ""; return n; }

    /// <summary>--mods-hand</summary>
    public static int Alone()
    {
        using var one = Mods.Lock("hand"); if (one == null) return 0; new Hand().Run(() => GameLauncher.RunningGamePid() != 0, true);
#if UPDATE_TEST
        if (Next() is { Mod: > 0 } t) { Log.Write("test: would start --play-mod " + t.Mod + (t.What.Length > 0 ? " --what " + t.What : "")); return 0; } if (Again()) { Log.Write("test: would start --play"); return 0; }      // (a test opens no window)
#endif
        if (Next() is { Mod: > 0 } n && Environment.ProcessPath is { } him) { Log.Write("mods: the game goes for " + n.Mod); var how = new ProcessStartInfo(him) { UseShellExecute = false, ArgumentList = { "--play-mod", n.Mod.ToString(CultureInfo.InvariantCulture) } }; if (n.What.Length > 0) { how.ArgumentList.Add("--what"); how.ArgumentList.Add(n.What); } using var q = Process.Start(how); return 0; }
        if (Again() && Environment.ProcessPath is { } me) { Log.Write("mods: the game once more"); using var p = Process.Start(new ProcessStartInfo(me) { UseShellExecute = false, ArgumentList = { "--play" } }); }
        return 0;
    }
#if UPDATE_TEST
    /// <summary>Tests only: the hand for a game that is not there, until a file "stop" lies beside the two.</summary>
    public static int Test() { using var one = Mods.Lock("hand"); if (one == null) return 9; Log.Write("test: hand"); ModProgram.Resume(); new Hand().Run(() => !File.Exists(Path.Combine(Dir, "stop")), false); Log.Write("test: hand ends, again " + again + ", next " + next); return 0; }
#endif

    sealed class Hand
    {
        string run = ""; bool on, changed = true; int done; long beat, toldAt, aliveAt, idleSince = Environment.TickCount64; (DateTime, long) seen; readonly Dictionary<int, string> pics = new();
        static long Now => Environment.TickCount64;

        public void Run(Func<bool> alive, bool alone)
        {
            Clear(); void Mark() => changed = true; ModShop.Changed += Mark; ModProgram.Changed += Mark;
            try
            {
                for (; ; Thread.Sleep(on ? 60 : 250))
                {
                    if (Now >= aliveAt) { if (!alive() && (!again && next == 0 || !alone || Now - idleSince > 60000)) break; if (!alive()) break; aliveAt = Now + 700; }
                    Read(); if (on || ModShop.Working || again || next != 0) idleSince = Now; else if (alone && Now - idleSince > 10000) break;
                    if (on && (changed && Now - toldAt >= 250 || Now - toldAt >= 1000)) Tell();
                }
            }
            finally { ModShop.Changed -= Mark; ModProgram.Changed -= Mark; ModShop.Stop(); for (int i = 0; i < 50 && ModShop.Working; i++) Thread.Sleep(100); Clear(); }
        }
        void Clear() { try { Directory.CreateDirectory(Dir); foreach (var f in Directory.GetFiles(Dir)) if (Path.GetFileName(f) is var n && (n.StartsWith("now.txt", StringComparison.Ordinal) || n.StartsWith("pic_", StringComparison.Ordinal))) File.Delete(f); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { } pics.Clear(); }

        // ---------------- what the game asks for ----------------
        static readonly Regex asks = new(@"\A([0-9]{1,9}) ([a-z]{2,6})(?: ([^\x00-\x1f]{1,60}))?\z", RegexOptions.CultureInvariant);
        void Read()
        {
            try
            {
                var i = new FileInfo(Path.Combine(Dir, "do.txt")); if (!i.Exists || i.Length > 16384) return; var mark = (i.LastWriteTimeUtc, i.Length); if (mark == seen) return;
                string s; using (var f = new FileStream(i.FullName, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) using (var r = new StreamReader(f)) s = r.ReadToEnd();
                var l = s.Split('\n'); if (l.Length < 4 || l[0] != "calypso 1" || !Regex.IsMatch(l[1], @"\Arun [0-9a-f]{16}\z", RegexOptions.CultureInvariant) || l[^1] != "") return; seen = mark;
                var other = l[1][4..] != run; run = l[1][4..]; var was = on; on = l[2] == "on 1"; if (on && !was) { changed = true; ModShop.Look(false); } if (other) done = 0;
                var stale = other && DateTime.UtcNow - i.LastWriteTimeUtc > TimeSpan.FromSeconds(30);      // (asked for before this Calypso was there)
                foreach (var x in l.Skip(3)) if (asks.Match(x) is { Success: true } m && int.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture) is var no && no > done) { done = no; changed = true; if (!stale) Do(m.Groups[2].Value, m.Groups[3].Value); }
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }      // (it is being put in place)
        }
        static void Do(string verb, string rest)
        {
            var n = rest.Split(' ').Select(x => int.TryParse(x, NumberStyles.None, CultureInfo.InvariantCulture, out var v) ? v : -1).ToArray(); int N(int i) => i < n.Length && n[i] >= 0 ? n[i] : 0;
            try
            {
                switch (verb)
                {
                    case "list": ModShop.Show(rest); break;
                    case "find": ModShop.Show("find", rest); break;
                    case "more": ModShop.More(); break;
                    case "open": ModShop.Open(N(0)); break;
                    case "get": ModShop.Get(N(0), N(1), N(2), false, N(3) == 1); break;      // (1: he said yes to its program, to that of this very file)
                    case "away": ModShop.Away(N(0)); break;
                    case "stop": ModShop.Stop(N(0)); break;
                    case "seen": ModShop.Seen(N(0)); break;
                    case "mine": ModShop.Updates(); break;
                    case "set": ModShop.Set(N(0), N(1) == 1); break;
                    case "top": ModShop.Top(N(0)); break;
                    case "off": ModShop.Remove(N(0)); break;
                    case "up": ModShop.Update(N(0), N(2), N(1) == 1); break;
                    case "alloff": ModShop.AllOff(); break;
                    case "backon": ModShop.BackOn(); break;
                    case "page": Page(N(0)); break;
                    case "play": nextWhat = rest.Split(' ', 2) is { Length: 2 } b ? b[1] : ""; next = N(0); Log.Write("mods: the game goes for " + rest); break;
#if UPDATE_TEST
                    case "start": if (ModProgram.Start(N(0), rest.Split(' ', 2) is { Length: 2 } w ? w[1] : "play", Settings.Load()) is { } why) Log.Write("test: not started: " + why); break;      // (what the launcher's page does with shop.play)
                    case "ends": ModProgram.EndIt(); break;
                    case "heard": ModProgram.Heard(N(0), N(1) == 1); break;
                    case "writes": { var s = Settings.Load(); s.Set("fpsLimit", N(0)); break; }
#endif
                    case "again": again = true; Log.Write("mods: the game asks for a new start"); break;
                    default: Log.Write("mods: the game asks for \"" + verb + "\""); break;
                }
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + verb + ": " + e.Message); }
        }

        // ---------------- what it is told ----------------
        void Tell()
        {
            toldAt = Now; changed = false; var text = Text(ModShop.Now());
            try { Put("now.txt", Encoding.UTF8.GetBytes("calypso 1\nrun " + run + "\nbeat " + ++beat + "\ndone " + done + "\n" + text)); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { changed = true; }
        }
        static void Put(string name, byte[] b) { var to = Path.Combine(Dir, name); File.WriteAllBytes(to + ".new", b); File.Move(to + ".new", to, true); }

        string Text(ModShop.View v)
        {
            var s = new StringBuilder(); string T(string x) => GameBanana.Plain(x, 601);      // (no tab and no line break is left in it)
            s.Append("view ").Append(v.Kind).Append(' ').Append(v.Busy ? 1 : 0).Append(' ').Append(v.More ? 1 : 0).Append("\nwords ").Append(T(v.Words)).Append("\nsay ").Append(v.Say.Length > 0 ? v.Say : "ok").Append("\nback ").Append(v.Back).Append('\n');
            foreach (var j in v.Jobs) Line("job", j.Mod, j.Step, j.Why == "other" ? "ask" : j.Why, j.Done, j.Total, j.Need, T(j.Name), j.Speed);
            if (ModProgram.Now is { } g) Line("guest", g.Mod, g.Step, T(g.Name));
#if UPDATE_TEST
            foreach (var w in ModProgram.Words) Line("said", w.Id, w.Mod, w.Word, T(w.Text));
#endif
            // (one whose game is built first: half an hour, and it stands still while a game runs. Not from in here. Those that can be had from in here come first, then these, then what can not be had at all: the page puts a line over each)
            static bool There(ModShop.ViewRow r) => r.Prog is { Make: true } && r.Can == 1;
            foreach (var r in v.Rows.OrderBy(r => r.Have != 0 || r.Can != 2 && !There(r) ? 0 : There(r) ? 1 : 2).Take(300))
            {
                bool there = There(r); Line("gb", r.M.Id, there ? 2 : r.Can, there ? "launcher" : r.Why, r.Have, r.M.Likes, r.File?.Size ?? 0, r.M.Flashing ? 1 : 0, Pic(r.M.Id, r.Picture), r.Files, r.Textures, r.Balance ? 1 : 0, T(r.M.Name), T(r.M.Author), T(r.File?.Version is { Length: > 0 } x ? x : r.M.Version), T(r.M.Licence), T(r.Same), T(r.M.Text));
                if (r.Prog is { } p) Line("prog", r.M.Id, p.Kind.ToString().ToLowerInvariant(), p.Version, p.Load, p.Own, p.File, r.Ways[0].No, p.Hand.Length > 0 ? 1 : 0, T(p.How));
                if (r.Ways.Count > 1) foreach (var (f, no, c) in r.Ways.Take(12)) Line("way", r.M.Id, f.Id, no, f.Size, T(c.Name.Length > 0 && r.Ways.Count(w => w.F == f) > 1 ? c.Name : f.Name), T(f.Version), T(f.Text));
            }
            foreach (var m in v.Mine.Take(300))
            {
                Line("my", m.M.Number, m.M.On ? 1 : 0, m.Update != 0 ? 1 : 0, m.UpdateSize, m.M.From != null ? 1 : 0, m.M.From?.Taken ?? 0, m.Gone ? 1 : 0, Pic(m.M.Number, m.Picture), m.M.Files, m.M.Textures, m.M.Balance ? 1 : 0, T(m.M.Id), T(m.M.Name), T(m.M.Author), T(m.M.Version), T(m.M.From?.Licence ?? ""), T(m.Same), T(m.M.Text));
                if (m.M.House is { } h) Line("house", m.M.Number, h.Kind.ToString().ToLowerInvariant(), h.Version == Updater.Installed ? "" : h.Version, ModShop.Saves(h.Kind, ModRecipes.Of(m.M.Number, 0)), m.Update, ModHouse.First(m.M.Number), string.Join('|', ModProgram.Buttons(m.M.Number, h).Select(b => T(b.Label))), ModHouse.Needs(m.M.Number) ? 1 : 0, T(ModHouse.How(m.M.Number)));
            }
            return s.ToString();
            void Line(params object[] f) { s.AppendJoin('\t', f.Select(x => Convert.ToString(x, CultureInfo.InvariantCulture))).Append('\n'); }
        }
        /// <summary>1: pic_&lt;number&gt; lies there.</summary>
        int Pic(int number, string? file)
        {
            if (file == null) return pics.ContainsKey(number) ? 1 : 0; if (pics.ContainsKey(number)) return 1;
            try { if (new FileInfo(file).Length > 8 << 20) return 0; Put("pic_" + number.ToString(CultureInfo.InvariantCulture), File.ReadAllBytes(file)); pics[number] = file; return 1; } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return 0; }
        }
    }

    /// <summary>The mod's own page in his browser: the address is made of the number, never taken from anybody.</summary>
    public static void Page(int mod)
    {
        if (mod is <= 0 or > 999_999_999) return; var at = "https://gamebanana.com/mods/" + mod.ToString(CultureInfo.InvariantCulture); Log.Write("mods: page of " + mod);
#if UPDATE_TEST
        Log.Write("test: would open " + at);
#elif LINUX
        Desk.Open(at);
#else
        try { using (Process.Start(new ProcessStartInfo(at) { UseShellExecute = true })) { } } catch (System.ComponentModel.Win32Exception e) { Log.Write("mods: " + e.Message); }
#endif
    }
}
