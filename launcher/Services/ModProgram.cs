// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Collections;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>
/// PLAY for a mod that brings its own program (ModHouse.cs has put it in place): only when the player presses it, one at a time, and never beside our own game, an update, the setup or Evil HD's work. Calypso's own files, the settings, the key file and the save are
/// copied to a safe place first (ModSafe.cs); the mod gets a fresh copy of the settings and the keys, and nothing that would lead it online. A DLL mod: we start the house's own game with the house's paths. All others: the maker's own "Play" file, in its folder,
/// with a window of its own (the first start builds things and says so; after a fault it waits for a key). It has ended when none of its programs is left; then our files are looked at and what was changed is put back.
/// </summary>
public static class ModProgram
{
    /// <summary>What: play, or the word on another button of it. Step: copy, run, look. Pid: the first program.</summary>
    public sealed record Going(int Mod, string Name, string What, string Step, int Pid) { public long Done, Total; }
    /// <summary>What the player has to be told. Word: back, parts, game, save (a question), disc (as game, and his disc is needed), others (what else it has changed, Text: which), silent (its DLL did not run), fault (it ended with a fault, Text: which).</summary>
    public sealed record Said(int Id, int Mod, string Name, string Word, string Text);

    static readonly object gate = new(); static Going? now; static ModSafe? safe; static readonly List<Said> said = new(); static int lastSaid; static volatile bool ends; static CancellationTokenSource stop = new();
    public static Going? Now { get { lock (gate) return now; } }
    public static List<Said> Words { get { lock (gate) return said.ToList(); } }
    /// <summary>Something of the two is different.</summary>
    public static event Action? Changed; static void Tell() { try { Changed?.Invoke(); } catch (Exception e) { Log.Write("mods: " + e.Message); } }
    static void Say(int mod, string name, string word, string text = "") { lock (gate) { said.RemoveAll(s => s.Mod == mod && s.Word == word); said.Add(new(++lastSaid, mod, name, word, text)); } Tell(); }

    /// <summary>The launcher itself has written one of the player's files (SafeFile.cs, PaintStore.cs).</summary>
    public static void Wrote(string path) { ModSafe? s; lock (gate) s = safe; s?.Wrote(path); }

    static string Notes => Path.Combine(ModHouse.Dir, "running.json");
    sealed record Open(int Mod, string Name, string What, string Place, int Pid, long Started);

    // ------------------------------------------------------------------------------------------------------------- PLAY
    /// <summary>play, or the word on one of its other buttons. Null: it is on its way (Now says how far); else why not.</summary>
    public static string? Start(int mod, string what, Settings s)
    {
        var m = ModHouse.Find(mod); if (m == null) return "It is not here any more."; var h = m.House!; var recipe = ModRecipes.Of(mod, m.From!.File);
        if (!Paths.Player || !PlayerSetup.Done) return "Set up the game first."; if (Os.Linux && !recipe.Linux) return "Windows only."; if (h.Play == "?" || recipe.Blocked.Length > 0) return recipe.Blocked.Length > 0 ? recipe.Blocked : "Remove it and get it again.";
        var file = what == "play" ? recipe.Play.Length > 0 ? recipe.Play : h.Play : Buttons(mod, h).FirstOrDefault(b => b.Label.Equals(what, StringComparison.OrdinalIgnoreCase)).File; if (file == null) return "There is no such button.";
        if (ModHouse.Missing(mod, h) is { } lost) { Log.Write("mods: " + mod + ": " + lost + " is not there any more"); return "Windows took a file of this mod away. It is not started."; }
        if (what != "play" && recipe.Needs.Length > 0 && !File.Exists(Path.Combine(Mods.Dir, recipe.Needs))) return "Play one match first.";
        lock (gate) { if (now != null) return now.Name + " runs. Close it first."; if (GameLauncher.Guest(m.Name) is { } no) return no; now = new(mod, m.Name, what, "copy", 0); ends = false; stop = new(); }
        EvilHdMaker.Hold(); Tell(); new Thread(() => Run(m, h, recipe, what, file, s)) { IsBackground = true, Name = "Calypso mod" }.Start(); return null;
    }
    /// <summary>What else of the package the player may start: what the table names, and a settings window beside a DLL mod's own files.</summary>
    public static (string Label, string File)[] Buttons(int mod, ModHouse.House h)
    {
        var named = ModRecipes.Of(mod, 0).Buttons; if (named.Length > 0) return named.Where(b => h.Programs.Keys.Contains(b.File, StringComparer.OrdinalIgnoreCase)).ToArray(); if (h.Kind == ModPack.Kind.Tool) return [("Settings", h.Play)];
        var set = h.Programs.Keys.Where(p => h.Mods.Any(d => p.StartsWith(d + "/", StringComparison.OrdinalIgnoreCase) && p.LastIndexOf('/') == d.Length) && ModPack.Starts(p) && settings.IsMatch(Path.GetFileName(p))).OrderBy(p => p.EndsWith(".exe", StringComparison.OrdinalIgnoreCase)).FirstOrDefault(); return set == null ? [] : [("Settings", set)];
    }
    static readonly System.Text.RegularExpressions.Regex settings = new(@"\A(?:configure|config|settings|options)(?![a-z])", System.Text.RegularExpressions.RegexOptions.IgnoreCase | System.Text.RegularExpressions.RegexOptions.CultureInvariant);

    static void Run(Mods.Mod m, ModHouse.House h, ModRecipes.Recipe recipe, string what, string file, Settings s)
    {
        nint first = 0; int pid = 0; ModSafe? copy = null;
        try
        {
            var house = Links.Real(ModHouse.Of(m.Number)); copy = ModSafe.Make(m.Number, (d, t) => { lock (gate) if (now != null) { now.Done = d; now.Total = t; } }, stop.Token); lock (gate) safe = copy;
            Fresh(house, h); ModHouse.Whole(m.Number); stop.Token.ThrowIfCancellationRequested(); if (recipe.Log.Length > 0) File.Delete(Path.Combine(house, recipe.Log));
            Note(new(m.Number, m.Name, what, copy.Place, 0, 0)); if (h.Kind == ModPack.Kind.Dll && what == "play") pid = Game(house, h, s, out first); else pid = Its(house, h, m.Name, file, out first);
            Note(new(m.Number, m.Name, what, copy.Place, pid, DateTime.UtcNow.Ticks)); lock (gate) now = now! with { Step = "run", Pid = pid }; Log.Write("mods: " + m.Number + ": " + what + " started, pid " + pid + (file.Length > 0 && !(h.Kind == ModPack.Kind.Dll && what == "play") ? ", " + file : ", the game of " + h.Version)); Tell();
        }
        catch (Exception e)
        {
            if (e is OperationCanceledException) Log.Write("mods: " + m.Number + ": not started, the player does not want to wait"); else { Log.Write("mods: " + m.Number + ": not started: " + e); Say(m.Number, m.Name, "fault", e is ModPack.Refused r ? ModPack.Words(r.Why) : ModPack.Caught(e) ? "Windows took a file of this mod away. It is not started." : Os.FullDisc(e) ? "The drive is full." : Os.Name + " did not start it."); }
            End(m.Number, m.Name, copy); return;
        }
        // until none of its programs is left: the first window may close before the game does, or after it
        int code = 0; bool quiet = false; for (; ; Thread.Sleep(quiet ? 300 : 700)) { bool lives = Waits(first) || Below(ModHouse.Of(m.Number)).Count > 0; if (!lives && quiet) break; quiet = !lives; if (ends) Kill(m.Number, pid); }
        code = Code(first); Log.Write("mods: " + m.Number + " has ended (" + code + ")" + (ends ? ", ended by the player" : ""));
        try
        {
            var house = ModHouse.Of(m.Number); var dump = Path.Combine(house, "evilhd", "new"); if (Directory.Exists(dump) && !Links.Is(dump)) Links.Gone(dump);
            if (!ends && h.Kind == ModPack.Kind.Dll && what == "play") { if (recipe.Log.Length > 0 && !File.Exists(Path.Combine(house, recipe.Log))) Say(m.Number, m.Name, "silent"); if (code is not (0 or 1)) Say(m.Number, m.Name, "fault", "0x" + code.ToString("X8", CultureInfo.InvariantCulture)); }
            if (h.Kind == ModPack.Kind.Tool && h.Data != null) Bring(m.Number, h);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + e.Message); }
        End(m.Number, m.Name, copy);
    }

    /// <summary>What is new since the last time: the settings (always offline), the keys, the paint jobs, the list of the game's numbers; and the save, as long as the mod has not made one of its own of it.</summary>
    static void Fresh(string house, ModHouse.House h)
    {
        ModHouse.Ways(house); JsonObject o; try { o = JsonNode.Parse(File.ReadAllText(Paths.SettingsFile)) as JsonObject ?? new(); } catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException) { o = new(); }
        o["online"] = false; o["build"] = "rust"; File.WriteAllText(Path.Combine(house, "Calypso.json"), o.ToJsonString(new() { WriteIndented = true }));
        void One(string from, string to) { if (!File.Exists(from)) return; Directory.CreateDirectory(Path.GetDirectoryName(to)!); File.Copy(from, to, true); if (!Os.Linux) File.SetAttributes(to, FileAttributes.Normal); }
        void All(string from, string to) { if (Directory.Exists(to)) Links.Clear(to); Directory.CreateDirectory(to); foreach (var (n, f) in Links.Below(from)) One(f.FullName, Path.Combine(to, Os.Native(n))); }
        One(Paths.InputConfig, Path.Combine(house, "input.cfg")); One(Path.Combine(Mods.Dir, "balance_names.csv"), Path.Combine(house, "mods", "balance_names.csv")); All(Paths.DesignsDir, Path.Combine(house, "designs"));
        var mark = Path.Combine(house, ".saves"); var saves = Path.Combine(house, "saves"); if (!File.Exists(mark) || File.ReadAllText(mark) == ModHouse.Sum(saves)) { All(Paths.SavesDir, saves); File.WriteAllText(mark, ModHouse.Sum(saves)); }
    }

    /// <summary>A DLL mod: the house's own game, started by us as ours always is, with every path in the house. No word of a server, of updates or of this launcher.</summary>
    static int Game(string house, ModHouse.House h, Settings s, out nint process)
    {
        var root = Path.TrimEndingDirectorySeparator(Paths.Root); string At(string v) => v.StartsWith(root + Os.Slash, StringComparison.OrdinalIgnoreCase) ? house + v[root.Length..] : v.Equals(root, StringComparison.OrdinalIgnoreCase) ? house : v;
        var env = GameLauncher.BuildEnv(s).ToDictionary(e => e.Key, e => At(e.Value), StringComparer.OrdinalIgnoreCase); foreach (var k in new[] { "PS3_NET_ONLINE", "PS3_NET_LAN", "TM_UPDATES", "TM_LAUNCHER", "LD_TEX_DUMP", "TM_MODS" }) env.Remove(k);
        env["TM_MODS_DIR"] = Path.Combine(house, "mods"); if (h.Mods.Length > 0) env["TM_MODS"] = string.Join('|', h.Mods.Select(x => Path.Combine(house, Os.Native(x))));
        if (Os.Linux) env["WINEDLLOVERRIDES"] = string.Join(';', h.Programs.Keys.Where(p => p.StartsWith("engine/", StringComparison.OrdinalIgnoreCase)).Select(p => Path.GetFileNameWithoutExtension(p) + "=n,b"));
        var exe = Path.Combine(house, "engine", "TwistedMetal.exe"); var logs = Path.Combine(house, "logs"); Directory.CreateDirectory(logs);
        return GameLauncher.Spawn(exe, [exe, Path.Combine(house, "game", "program", "EBOOT.ELF")], logs, GameLauncher.ChildEnvironment(env).Where(e => !e.Key.StartsWith("CALYPSO_", StringComparison.OrdinalIgnoreCase)).ToDictionary(StringComparer.OrdinalIgnoreCase), Path.Combine(logs, "out.txt"), Path.Combine(logs, "err.txt"), out process);
    }

    /// <summary>The maker's own start file, in its folder, seen. It gets the player's surroundings without a word of ours: what we tell our game would lead his into our folder, or online.</summary>
    static int Its(string house, ModHouse.House h, string name, string file, out nint process)
    {
        var at = Path.Combine(house, Os.Native(file)); var dir = Path.GetDirectoryName(at)!; var env = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase); bool script = !file.EndsWith(".exe", StringComparison.OrdinalIgnoreCase);
        foreach (DictionaryEntry e in Environment.GetEnvironmentVariables()) if (e.Key is string k && k.Length > 0 && e.Value is string v && !ours.IsMatch(k)) env[k] = v;
#if LINUX
        var logs = Path.Combine(house, "logs"); Directory.CreateDirectory(logs); var line = script ? new[] { "cmd.exe", "/d", "/c", Path.GetFileName(at) } : new[] { at };      // (nobody has seen this work: ModRecipes.Recipe.Linux)
        return GameLauncher.Spawn(script ? "cmd.exe" : at, line, dir, env, Path.Combine(logs, "out.txt"), Path.Combine(logs, "err.txt"), out process);
#else
        var cmd = Path.Combine(Environment.SystemDirectory, "cmd.exe"); var command = script ? "\"" + cmd + "\" /d /c \"\".\\" + Path.GetFileName(at) + "\"\"" : "\"" + at + "\""; var exe = script ? cmd : at;
#if UPDATE_TEST
        if (Environment.GetEnvironmentVariable("CALYPSO_TEST_CONSOLE") is { Length: > 0 } con) { command = "\"" + con + "\" " + (script ? "\"" + cmd + "\" /d /c \".\\" + Path.GetFileName(at) + "\"" : command); exe = con; }      // (a test keeps the window off the owner's screen)
#endif
        var si = new STARTUPINFO { cb = Marshal.SizeOf<STARTUPINFO>(), lpTitle = GameBanana.Plain(name, 100) }; IntPtr block = Marshal.StringToHGlobalUni(GameLauncher.EnvironmentBlock(env)), text = Marshal.StringToHGlobalUni(command);
        try
        {
            if (!CreateProcess(exe, text, 0, 0, false, 0x10 | 0x400, block, dir, ref si, out var pi)) { var e = Marshal.GetLastPInvokeError(); throw new IOException("could not start " + file + ": " + new Win32Exception(e).Message, unchecked((int)0x80070000) | e); }
            CloseHandle(pi.hThread); process = pi.hProcess; return pi.dwProcessId;
        }
        finally { Marshal.FreeHGlobal(block); Marshal.FreeHGlobal(text); }
#endif
    }
    static readonly System.Text.RegularExpressions.Regex ours = new(Os.Linux ? @"\A(?:CALYPSO_|TM_|PS3_|LD_(?!LIBRARY_PATH\z|PRELOAD\z)|RSX_|GCM_|PAD_|SPU_|PYTHON|ROOT\z|EXE\z)" : @"\A(?:CALYPSO_|TM_|PS3_|LD_|RSX_|GCM_|PAD_|SPU_|PYTHON|ROOT\z|EXE\z)", System.Text.RegularExpressions.RegexOptions.IgnoreCase | System.Text.RegularExpressions.RegexOptions.CultureInvariant);

    /// <summary>What a tool has made of the mod's own files goes into the mod in mods\, from where the game reads it.</summary>
    static void Bring(int mod, ModHouse.House h)
    {
        var to = Mods.List().FirstOrDefault(x => x.From?.Mod == mod); if (to == null) return; int n = 0;
        foreach (var d in h.Data!) { var a = Path.Combine(ModHouse.Of(mod), Os.Native(d[0])); var b = Path.Combine(Mods.Dir, to.Id, Os.Native(d[1])); if (!File.Exists(a) || File.Exists(b) && Updater.Sha(a) == Updater.Sha(b)) continue; Directory.CreateDirectory(Path.GetDirectoryName(b)!); File.Copy(a, b, true); n++; }
        if (n > 0) Log.Write("mods: " + mod + ": " + n + " files of it are new");
    }

    // ------------------------------------------------------------------------------------------------------------- its end
    /// <summary>He does not want to wait: what this mod has started goes, and nothing else. While our files are still copied: it is not started at all.</summary>
    public static void EndIt() { stop.Cancel(); ends = true; }
    static void Kill(int mod, int pid)
    {
        foreach (var p in Below(ModHouse.Of(mod)).Append(pid).Distinct()) try { using var x = Process.GetProcessById(p); if (p != pid || x.Id == pid && !x.HasExited) x.Kill(p == pid); } catch (Exception e) when (e is ArgumentException or InvalidOperationException or Win32Exception or AggregateException) { }
    }
    /// <summary>The programs that run out of this folder.</summary>
    static List<int> Below(string house)
    {
        var l = new List<int>(); string a = Path.GetFullPath(house) + Os.Slash, b = Links.Real(house) + Os.Slash;
        foreach (var p in Process.GetProcesses()) using (p) try { if (p.Id > 4 && GameLauncher.ImagePath(p.Id) is { } f && (f.StartsWith(a, StringComparison.OrdinalIgnoreCase) || f.StartsWith(b, StringComparison.OrdinalIgnoreCase))) l.Add(p.Id); } catch (Exception e) when (e is InvalidOperationException or Win32Exception) { }
        return l;
    }
    static void End(int mod, string name, ModSafe? copy)
    {
        lock (gate) if (now != null) now = now with { Step = "look" }; Tell();
        try { if (copy != null) { Look(mod, name, copy); ModHouse.Own(mod); } File.Delete(Notes); } catch (Exception e) { Log.Write("mods: " + e); }
        ModSafe.NoKey();
        lock (gate) { now = null; safe = null; } GameLauncher.Guest(null); Tell(); ModShop.Look(true);
    }
    static void Look(int mod, string name, ModSafe copy)
    {
        var f = copy.Compare(); if (f.Back.Count > 0) Say(mod, name, "back", string.Join(", ", f.Back.Take(4)) + (f.Back.Count > 4 ? " ..." : "")); if (f.Parts) Say(mod, name, "parts"); if (f.Game) { PlayerSetup.Anew(true); Say(mod, name, f.Disc ? "disc" : "game"); } if (f.Others.Length > 0) Say(mod, name, "others", f.Others); if (f.Save) Say(mod, name, "save", copy.Place);
    }
    /// <summary>His answer to what he was told; yes counts only for the save.</summary>
    public static void Heard(int id, bool yes)
    {
        Said? s; lock (gate) { s = said.FirstOrDefault(x => x.Id == id); if (s == null) return; said.Remove(s); }
        if (yes && s.Word == "save") { if (GameLauncher.RunningGamePid() != 0 || Now != null) { lock (gate) said.Add(s); Tell(); throw new IOException("a game runs"); } ModSafe.Again(s.Text)?.SaveBack(); } Tell();
    }

    static void Note(Open o) { Directory.CreateDirectory(ModHouse.Dir); SafeFile.Put(Notes, Encoding.UTF8.GetBytes(JsonSerializer.Serialize(o))); }
    /// <summary>At the start of the launcher: it was closed, or the PC went off, while a mod ran. It waits for that mod's end, if it still runs, and looks at our files then.</summary>
    public static void Resume()
    {
        ModHouse.Tidy(); if (!File.Exists(Notes)) return; Open? o; try { o = JsonSerializer.Deserialize<Open>(File.ReadAllText(Notes)); } catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException) { o = null; }
        if (o == null || ModSafe.Again(o.Place) is not { } copy) { try { File.Delete(Notes); } catch (IOException) { } return; }
        lock (gate) { if (now != null || GameLauncher.Guest(o.Name) != null) return; now = new(o.Mod, o.Name, o.What, "run", o.Pid); safe = copy; ends = false; } Log.Write("mods: " + o.Mod + " was started before this launcher"); Tell();
        bool First() { try { using var p = Process.GetProcessById(o.Pid); return o.Pid > 4 && Math.Abs(p.StartTime.ToUniversalTime().Ticks - o.Started) < TimeSpan.TicksPerSecond * 20; } catch (Exception e) when (e is ArgumentException or InvalidOperationException or Win32Exception) { return false; } }
        bool Lives() => First() || Below(ModHouse.Of(o.Mod)).Count > 0; if (!Lives()) { End(o.Mod, o.Name, copy); return; }      // (gone already: our files are looked at before anything of them is read)
        new Thread(() =>
        {
            while (Lives()) { if (ends) Kill(o.Mod, First() ? o.Pid : -1); Thread.Sleep(700); }
            End(o.Mod, o.Name, copy);
        }) { IsBackground = true, Name = "Calypso mod" }.Start();
    }

    static bool Waits(nint process) => process != 0 && GameLauncher.Runs(process, 0);
    static int Code(nint process) => process == 0 ? 0 : GameLauncher.WaitExit(process);
#if !LINUX
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] struct STARTUPINFO { public int cb; public string? lpReserved, lpDesktop, lpTitle; public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags; public short wShowWindow, cbReserved2; public IntPtr lpReserved2, hStdInput, hStdOutput, hStdError; }
    [StructLayout(LayoutKind.Sequential)] struct PROCESS_INFORMATION { public IntPtr hProcess, hThread; public int dwProcessId, dwThreadId; }
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] [return: MarshalAs(UnmanagedType.Bool)] static extern bool CreateProcess(string exe, IntPtr line, IntPtr pa, IntPtr ta, [MarshalAs(UnmanagedType.Bool)] bool inherit, int flags, IntPtr env, string dir, ref STARTUPINFO si, out PROCESS_INFORMATION pi);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);
#endif
}
