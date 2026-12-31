// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json.Nodes;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>The setup in a player's Calypso (a folder with engine\release.json; ours, with play.bat, keeps Setup.cs): he shows his disc, presses one button, and
/// tools\player\setup_player.py does the rest with what lies in engine\kit. This class starts it unseen, reads its lines (they are described there) and keeps
/// what the page shows. Nothing of it runs when Calypso is closed: the pipe closes, and the script and all it started end with it; the next start carries on.</summary>
public static class PlayerSetup
{
    static readonly object gate = new();
    static Process? proc;
    static bool paused, asked;
    static JsonObject lanes = new();
    static JsonObject? stop;
    static string note = "";
    static int left = -1;
    static string? key;                       // of a locked image: only in memory, never in a file or a log

    static string Kit => Path.Combine(Paths.Root, "engine", "kit");
    static string StateFile => Path.Combine(Paths.Root, "setup", "state.json");
    static string DoneFile => Path.Combine(Paths.Root, "setup.json");
    static string LogFile => Path.Combine(Paths.Root, "logs", "setup.txt");

    /// <summary>The game file this Calypso plays with (engine\release.json).</summary>
    public static string Id { get; } = Text(Path.Combine(Paths.Root, "engine", "release.json"), "id");

    /// <summary>The pack of new cars in the Calypso of this folder: its checksum in engine\release.json. Empty: none.</summary>
    public static string Cars(string root) { try { return JsonNode.Parse(File.ReadAllText(Path.Combine(root, "engine", "release.json")))?["files"]?["engine/newcars.pack"]?[1]?.GetValue<string>() ?? ""; } catch (Exception) { return ""; } }
    static readonly string cars = Cars(Paths.Root);

    /// <summary>Everything is there: the setup ran to its end for exactly this Calypso, with its game and with its new cars.</summary>
    public static bool Done => Built && (cars.Length == 0 || Text(DoneFile, "cars") == cars);
    /// <summary>The game is there, but the setup made the new cars of another pack (an update brought a car and left the game's code as it is; before 1.1.3 nobody wrote down which pack it was).
    /// Without them made again the game hides all new cars. The setup finds everything else ready and needs about two minutes.</summary>
    public static bool OnlyCars => Built && !Done;
    static bool Built => Id.Length > 0 && Text(DoneFile, "id") == Id && Whole(CodeFile, Text(DoneFile, "datBytes")) && Whole(Paths.Eboot, "");
    static string CodeFile => Path.Combine(Paths.Root, "game", "code", Id + ".dat");

    /// <summary>There, and as long as the setup says (nothing said: not empty).</summary>
    static bool Whole(string file, string bytes) => new FileInfo(file) is { Exists: true, Length: > 0 } f && (bytes.Length == 0 || f.Length.ToString(System.Globalization.CultureInfo.InvariantCulture) == bytes);

    /// <summary>The setup ran to its end once, for this Calypso or for the one before an update.</summary>
    public static bool WasDone => File.Exists(DoneFile);

    /// <summary>What the setup reads: his disc, or, when all of it was copied long ago, the copy. After an update nobody has to look for his disc image or its key again.</summary>
    static string Source(string path) => WasDone && File.Exists(DiscList) && Paths.DiscRoot != null && !NeedsDisc ? Paths.VfsRoot : path;

    static string DiscList => Path.Combine(Paths.Root, "setup", "disc.done");
    static string AgainFile => Path.Combine(Paths.Root, "setup", "disc.again");
    static HashSet<string> Copied() { try { return File.ReadAllLines(DiscList).Where(l => l.Contains('\t')).Select(l => l[..l.IndexOf('\t')]).ToHashSet(StringComparer.Ordinal); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return new(); } }
    /// <summary>A mod has changed files that came from the disc (Struck), and they are not copied again yet: our own copy is no source for them, his real disc is.</summary>
    static bool NeedsDisc
    {
        get
        {
            try { if (!File.Exists(AgainFile)) return false; var have = Copied(); if (File.ReadAllLines(AgainFile).Any(n => n.Length > 0 && !have.Contains(n))) return true; File.Delete(AgainFile); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("setup: " + e.Message); }
            return false;
        }
    }
    /// <summary>These files below game\disc are not as they were (ModSafe.cs). Those from the disc are struck from the setup's list, so it copies them again from his disc; for those of the game's update it lays the whole update down once more. True: his disc is needed.</summary>
    public static bool Struck(IReadOnlyCollection<string> names)
    {
        if (names.Any(n => n.StartsWith("game/", StringComparison.Ordinal))) foreach (var f in new[] { "update.done", "update.installed" }) File.Delete(Path.Combine(Paths.Root, "setup", f));
        var have = Copied(); var gone = names.Where(have.Contains).ToHashSet(StringComparer.Ordinal); if (gone.Count == 0) return NeedsDisc;
        var before = File.Exists(AgainFile) ? File.ReadAllLines(AgainFile) : []; SafeFile.Put(AgainFile, Encoding.UTF8.GetBytes(string.Concat(before.Concat(gone).Where(n => n.Length > 0).Distinct().Select(n => n + "\n"))));      // (first the note, then the list: cut off in between, nothing is struck and the note goes by itself)
        SafeFile.Put(DiscList, Encoding.UTF8.GetBytes(string.Concat(File.ReadAllLines(DiscList).Where(l => l.Contains('\t') && !gone.Contains(l[..l.IndexOf('\t')])).Select(l => l + "\n")))); return true;
    }

    /// <summary>The game file of the version before an update goes: hundreds of MB. Not while he may still go back to it (UpdateStep.cs).</summary>
    public static void ClearOld()
    {
        if (Done) try { foreach (var f in Directory.GetFiles(Path.Combine(Paths.Root, "game", "code"), "*.dat")) if (!Path.GetFileNameWithoutExtension(f).Equals(Id, StringComparison.OrdinalIgnoreCase) && !ModHouse.Takes(f)) File.Delete(f); } catch (Exception e) { Log.Write("setup: " + e.Message); }
    }

    /// <summary>He goes back to the version before an update: the setup looks through everything once more (a few minutes, the old game file is still there). mod: because a mod has changed files of the game; the page says so.</summary>
    public static void Anew(bool mod = false) => NotDone(mod ? "mod" : null);
    static void NotDone(string? why)
    {
        if (WasDone && JsonNode.Parse(File.ReadAllText(DoneFile)) is JsonObject o) { o["id"] = ""; if (why != null) o["why"] = why; SafeFile.Write(DoneFile, Encoding.UTF8.GetBytes(o.ToJsonString())); }
    }

    // ---------------- the game's code is damaged ----------------
    static string UnitsDir => Path.Combine(Paths.Root, "setup", "units");
    static readonly Regex unit = new("^[0-9a-f]{32}$"), part = new(@"^(lib.+-u\.rlib|.+\.obj)$");      // setup_player.py, compile: <key>\lib<name>-u.rlib or <key>\<name>.obj

    /// <summary>The game's code on this PC is damaged, or most likely so (StartTrouble.cs, "code"): the file goes, and with it the parts it was put together from (a damaged part would only be built in again), and the setup makes all of it
    /// anew from the copy of his disc. Null: it runs. Else why not, and then the game's code is where it was. Nothing goes but what setup_player.py has made itself, by its names.</summary>
    public static string? Rebuild()
    {
        const string Same = " Nothing was changed.";
        lock (gate)
        {
            if (proc is { HasExited: false }) return "The setup is running already.";
            if (NotNow() is { } no) return no;
            if (GameLauncher.RunningGamePid() != 0) return "Twisted Metal is running. Close it first.";
            if (Id.Length == 0 || !File.Exists(Path.Combine(Paths.Root, "engine", "maker.exe"))) return Lacks;
            var disc = LastDisc ?? Paths.VfsRoot;
            if (Source(disc) != Paths.VfsRoot || !CopyWhole())
                return "The game\u2019s code is made from the copy of your disc, and files of that copy are missing. Nothing was changed. To set the game up again from your disc, delete the folder \u201cgame\u201d in Calypso\u2019s folder, then open Calypso again. Your saves and settings are not in it.";
            try
            {
                var parts = Parts(); var ours = parts.Append(new FileInfo(CodeFile)).Where(f => f.Exists).ToList();
                if (Free() + ours.Sum(f => f.Length) < 2L << 30) return "Building it takes 2 GB of free room on this drive for a while. Make some room, then try again." + Same;      // (setup_player.py, copy_disc asks for the same)
                if (ours.Any(f => !Mine(f.FullName))) return "Another program holds the game\u2019s code, often a virus scanner. Wait a moment or restart the PC, then try again." + Same;
                foreach (var f in parts) f.Delete();      // the parts first: cut off in between, the damaged file is still seen as damaged, and nothing is made of the old parts
                foreach (var d in parts.Select(f => f.DirectoryName!).Distinct()) if (!Directory.EnumerateFileSystemEntries(d).Any()) Directory.Delete(d);
                File.Delete(Path.Combine(UnitsDir, "again")); File.Delete(CodeFile);
                Log.Write("setup: the game's code is made again, " + parts.Count + " parts are gone"); NotDone("code");
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException or System.Text.Json.JsonException)
            {
                Log.Write("setup, the code again: " + e.Message); if (File.Exists(CodeFile)) return "Another program is in the way. Restart the PC, then try again.";      // (gone: the setup has all it needs)
            }
            return Start(disc);
        }
    }
    static List<FileInfo> Parts() => !Directory.Exists(UnitsDir) ? new() : Directory.GetDirectories(UnitsDir).Where(d => unit.IsMatch(Path.GetFileName(d)) && !Links.Is(d)).SelectMany(d => new DirectoryInfo(d).GetFiles()).Where(f => part.IsMatch(f.Name)).ToList();
    /// <summary>Nobody else has it open. (A virus scanner looks at a file for a moment.)</summary>
    static bool Mine(string file)
    {
        for (int i = 0; ; i++)
            try { using var f = new FileStream(file, FileMode.Open, FileAccess.ReadWrite, FileShare.None); return true; }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { if (i == 5) { Log.Write("setup: " + e.Message); return false; } Thread.Sleep(200); }
    }
    /// <summary>Every file that was copied from his disc is there and as long as it was (setup_player.py, wrong_disc).</summary>
    static bool CopyWhole()
    {
        try
        {
            var all = new Dictionary<string, string>(StringComparer.Ordinal); foreach (var w in File.ReadAllLines(DiscList).Select(l => l.Split('\t'))) if (w.Length == 2) all[w[0]] = w[1];
            var bad = all.Where(f => new FileInfo(Path.Combine(Paths.VfsRoot, Os.Native(f.Key))) is not { Exists: true } i || i.Length.ToString(System.Globalization.CultureInfo.InvariantCulture) != f.Value).Select(f => f.Key).ToList();
            if (bad.Count > 0) Log.Write("setup: " + bad.Count + " files of the disc are not there, " + bad[0] + " is one of them"); return all.Count > 0 && bad.Count == 0;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("setup: " + e.Message); return false; }
    }
    static long Free() => long.TryParse(Environment.GetEnvironmentVariable("CALYPSO_FREE_MB"), out var made) ? made * 1_000_000 : Os.Drive(Paths.Root).AvailableFreeSpace;

    public static bool Running { get { lock (gate) return proc is { HasExited: false }; } }

    static string Text(string file, string name)
    {
        try { return JsonNode.Parse(File.ReadAllText(file))?[name]?.GetValue<string>() ?? ""; }
        catch (Exception) { return ""; }
    }

    static ProcessStartInfo Script(params string[] args)
    {
        var p = Os.Program(Path.Combine(Kit, "python", "python.exe"));
        p.WorkingDirectory = Paths.Root; p.UseShellExecute = false; p.CreateNoWindow = p.RedirectStandardInput = p.RedirectStandardOutput = p.RedirectStandardError = true;
        p.StandardOutputEncoding = p.StandardErrorEncoding = Encoding.UTF8;
        foreach (var a in new[] { "-I", "-X", "utf8", Path.Combine(Kit, "src", "tools", "player", "setup_player.py") }.Concat(args)) p.ArgumentList.Add(Os.Arg(a));
        return p;
    }

    /// <summary>What is it that he shows us? {ok, head, text, kind, path, bytes, needKey, keyWrong}</summary>
    public static JsonObject Look(string path, string? k)
    {
        if (!File.Exists(Path.Combine(Kit, "python", "python.exe"))) return Missing();
        if (!string.IsNullOrWhiteSpace(k)) key = k.Trim();
        ProcessStartInfo how; try { how = Script(string.IsNullOrEmpty(key) ? new[] { "look", path } : new[] { "look", path, key }); } catch (IOException e) when (Os.Linux) { Log.Write("setup, look: " + e.Message); return No("CALYPSO\u2019S WINDOWS PART WAS NOT MADE", e.Message); }
        using var p = Process.Start(how)!;
        p.StandardInput.Close();
        var err = p.StandardError.ReadToEndAsync(); var line = p.StandardOutput.ReadToEnd().Trim();
        if (!p.WaitForExit(60000)) p.Kill(true);
        try
        {
            var o = JsonNode.Parse(line)!.AsObject();
            o["free"] = Free(); o["home"] = Paths.Root; if (Os.Linux && (string?)o["path"] is { } at) o["path"] = Os.Back(at);
            if (o["needKey"] == null && o["ok"]?.GetValue<bool>() != true) key = null;
            return o;
        }
        catch (Exception e)
        {
            Log.Write("setup, look: " + e.Message + " " + err.Result);
#if LINUX
            if (!Wine.Answers()) return No("CALYPSO\u2019S WINDOWS PART DOES NOT ANSWER", "Your disc is not the reason. Close Calypso, then start the AppImage once more with --repair. Your game and your saves are safe.");
#endif
            return No("THIS DISC CANNOT BE READ", "Copy it to a drive of this PC, then show it again.");
        }
    }

    static JsonObject No(string head, string text) => new() { ["ok"] = false, ["head"] = head, ["text"] = text };
    static JsonObject Missing() => No("PARTS OF CALYPSO ARE MISSING", "Unzip Calypso again over this folder. Your game and your saves are safe.");

    /// <summary>The disc he chose last time (null: none yet): the setup carries on with it.</summary>
    public static string? LastDisc { get { var d = Text(StateFile, "disc"); return d.Length > 0 ? d : null; } }

    /// <summary>Why the setup cannot start now, whatever it is for. Null: it can.</summary>
    static string? NotNow() => GameLauncher.Closed ? "One moment: Calypso is being updated." : ModProgram.Now is { } guest ? guest.Name + " runs. Close it first." : !File.Exists(Path.Combine(Kit, "python", "python.exe")) ? Lacks : null;
    const string Lacks = "Parts of Calypso are missing. Unzip it again over this folder.";

    /// <summary>Starts it or goes on. Null, or why not.</summary>
    public static string? Start(string? path)
    {
        lock (gate)
        {
            if (proc is { HasExited: false }) return null;
            if (NotNow() is { } no) return no;
            path ??= LastDisc;
            if (path == null) return "Show Calypso your disc first.";
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(StateFile)!); Directory.CreateDirectory(Path.GetDirectoryName(LogFile)!);
                File.WriteAllText(StateFile + ".new", new JsonObject { ["disc"] = path }.ToJsonString()); File.Move(StateFile + ".new", StateFile, true);
                if (File.Exists(LogFile) && new FileInfo(LogFile).Length > 4 << 20) File.Delete(LogFile);
                File.AppendAllText(LogFile, "---- " + DateTime.Now.ToString("s") + " Calypso " + Bridge.Version + "\n");
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("setup: " + e.Message); return "Calypso cannot write in its folder. Move it to a place of its own" + (Os.Linux ? "." : ", for example C:\\Games."); }
            lanes = new(); stop = null; note = ""; left = -1; paused = asked = false;
            ProcessStartInfo how; try { how = Script(string.IsNullOrEmpty(key) || Source(path) != path ? new[] { "run", Source(path) } : new[] { "run", path, key }); } catch (IOException e) when (Os.Linux) { Log.Write("setup: " + e.Message); return e.Message; }
            var p = new Process { StartInfo = how, EnableRaisingEvents = true };
            p.OutputDataReceived += (_, e) => Take(p, e.Data);
            p.ErrorDataReceived += (_, e) => Keep(e.Data);
            p.Exited += (_, _) => Ended(p);
            try { p.Start(); }
            catch (Exception e) { Log.Write("setup: " + e.Message); return Os.Linux ? "Wine did not start the setup. The log is logs/launcher.log." : "Windows did not let the setup start. A virus scanner may be in the way."; }
            p.BeginOutputReadLine(); p.BeginErrorReadLine(); proc = p;
            Log.Write("setup started: pid " + p.Id);
            return null;
        }
    }

    static void Keep(string? line) { if (line == null) return; lock (logGate) try { File.AppendAllText(LogFile, line + "\n"); } catch (Exception) { } }
    static readonly object logGate = new();

    static void Take(Process of, string? line)
    {
        if (string.IsNullOrWhiteSpace(line)) return;
        var w = line.Split(' ', 4);
        lock (gate)
        {
            if (proc != null && proc != of) return;
            switch (w[0])
            {
                case "disc" or "update" or "build" or "last" when w.Length >= 3 && double.TryParse(w[1], out var d) && double.TryParse(w[2], out var t):
                    lanes[w[0]] = new JsonObject { ["done"] = d, ["total"] = t, ["text"] = w.Length > 3 ? w[3] : "" }; break;
                case "left" when w.Length > 1 && int.TryParse(w[1], out var s): left = s; break;
                case "note": note = line.Length > 5 ? line[5..].Trim() : ""; Keep(line); break;
                case "stop":
                    var rest = (w.Length > 2 ? line[(w[0].Length + w[1].Length + 2)..] : "THE SETUP STOPPED|").Split('|', 2);
                    stop = new JsonObject { ["code"] = w.Length > 1 ? w[1] : "1", ["head"] = rest[0], ["text"] = rest.Length > 1 ? rest[1] : "" }; Keep(line); break;
                case "ready": Keep(line); break;
            }
        }
    }

    static void Ended(Process p)
    {
        try { p.WaitForExit(); } catch (Exception) { }                 // (the last lines are read)
        int code = -1; try { code = p.ExitCode; } catch (Exception) { }
        lock (gate)
        {
            if (code != 0 && stop == null && !asked) stop = new JsonObject { ["code"] = "1", ["head"] = "THE SETUP STOPPED", ["text"] = "It ended without a word. Restart the PC and open Calypso again: it goes on from there." };
            if (code == 0 && !asked && !Done && Environment.GetEnvironmentVariable("CALYPSO_SETUP_UNTIL") is null or "")      // "ready", and yet the game is not there
            { stop = new JsonObject { ["code"] = "1", ["head"] = "THE SETUP IS NOT FINISHED", ["text"] = "It came to its end, but the game file is not there. Go on: it is made again. The log is logs\\setup.txt." }; Log.Write("setup: ready, but not done"); }
            if (proc == p) proc = null;
        }
        Log.Write("setup ended: " + code);
        if (code == 0 && !UpdateStep.Kept) ClearOld();
        else if (code != 0 && !asked) Updater.GameEnded(code);            // the new version cannot be prepared here: he can go back
    }

    /// <summary>pause, go, stop</summary>
    public static void Tell(string word)
    {
        lock (gate)
        {
            if (proc is not { HasExited: false } p) return;
            try
            {
                if (word == "stop") { asked = true; p.StandardInput.Close(); }
                else { p.StandardInput.WriteLine(word); p.StandardInput.Flush(); paused = word == "pause"; }
            }
            catch (IOException) { }
        }
    }

    /// <summary>For the page: {player, running, paused, done, again (the game of the Calypso before is here: no disc needed), cars (only its new cars are missing), mod (a mod has changed files of the game), code (its code was damaged and is made again), lost (some of them came from his disc: it is needed once more), here (the disc he showed last is still where it was), disc, lanes{disc|update|build|last{done, total, text}}, left, note, stop{code, head, text}}</summary>
    public static JsonObject Status()
    {
        bool done = Done, only = OnlyCars;
        lock (gate)
            return new JsonObject
            {
                ["player"] = true, ["running"] = proc is { HasExited: false }, ["paused"] = paused, ["done"] = done, ["again"] = !done && LastDisc is { } d && Source(d) != d, ["cars"] = only, ["mod"] = !done && Text(DoneFile, "why") == "mod", ["code"] = !done && Text(DoneFile, "why") == "code", ["lost"] = !done && WasDone && NeedsDisc, ["here"] = LastDisc is { } l && (File.Exists(l) || Directory.Exists(l)), ["disc"] = LastDisc, ["lanes"] = lanes.DeepClone(), ["left"] = left, ["note"] = note,
                ["stop"] = stop?.DeepClone(), ["failed"] = stop != null, ["lines"] = new JsonArray(),
            };
    }

    /// <summary>What to send us when it went wrong: the last lines, without his name and folders.</summary>
    public static string Report()
    {
        string log = ""; try { log = string.Join("\n", File.ReadAllLines(LogFile).TakeLast(60)); } catch (Exception) { }
        var s = "Calypso " + Bridge.Version + ", " + Os.About + ", " + Environment.ProcessorCount + " threads, " + (GC.GetGCMemoryInfo().TotalAvailableMemoryBytes >> 30) + " GB\n" + log;
        return Nameless(s);
    }
    /// <summary>A text for us, without his folders and his name. ("deck" is the user of every Steam Deck and nobody's name.)</summary>
    public static string Nameless(string s)
    {
        foreach (var (what, name) in new[] { (Paths.Root, "<folder>"), (LastDisc ?? "", "<disc>"), (Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "<user>"), (Environment.UserName is "deck" or "root" ? "" : Environment.UserName, "<user>"), (Environment.MachineName is "steamdeck" ? "" : Environment.MachineName, "<pc>") })
            if (what.Length > 2) s = s.Replace(what, name, StringComparison.OrdinalIgnoreCase).Replace(what.Replace('\\', '/'), name, StringComparison.OrdinalIgnoreCase).Replace(what.Replace('/', '\\'), name, StringComparison.OrdinalIgnoreCase);
        return s;
    }

    /// <summary>Disc images and unpacked discs that lie about on his own drives, by their names only: [{name, path, bytes}], the likely ones first. Five seconds at most.</summary>
    static readonly EnumerationOptions AsIs = new() { AttributesToSkip = 0, IgnoreInaccessible = false }, AnyCase = new() { AttributesToSkip = 0, IgnoreInaccessible = true };
    public static JsonArray Found()
    {
        var user = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile); var until = Environment.TickCount64 + 5000;
        var roots = new List<(string, int)> { (Path.Combine(user, "Downloads"), 2), (Path.Combine(user, "Desktop"), 1), (Path.Combine(user, "Documents"), 1), (Path.GetDirectoryName(Paths.Root) ?? Paths.Root, 1) };
        try { roots.AddRange(DriveInfo.GetDrives().Where(d => d.DriveType is DriveType.Fixed or DriveType.Removable && d.IsReady).Select(d => (d.RootDirectory.FullName, 2))); } catch (Exception) { }
        var got = new Dictionary<string, (string Name, long Bytes)>(StringComparer.OrdinalIgnoreCase);
        void In(string dir, int deep)
        {
            if (Environment.TickCount64 > until || got.Count > 40) return;
            try
            {
                foreach (var f in new DirectoryInfo(dir).EnumerateFiles("*", Os.Linux ? AnyCase : AsIs).Where(f => f.Name.Contains(".iso", StringComparison.OrdinalIgnoreCase)))      // (a file that OneDrive keeps online only is not opened)
                    if (f.Length > 1L << 30 && f.Length < 60L << 30 && f.Name.ToLowerInvariant() is var n && (n.EndsWith(".iso") || n.EndsWith(".iso.0"))) got[f.FullName] = (f.Name, f.Length);
                if (File.Exists(Path.Combine(dir, "PS3_GAME", "PARAM.SFO")) && !dir.StartsWith(Path.Combine(Paths.Root, "game"), StringComparison.OrdinalIgnoreCase)) got[dir] = (Path.GetFileName(dir) + " (folder)", 0);
                if (deep > 0)
                    foreach (var d in new DirectoryInfo(dir).EnumerateDirectories())
                        if ((d.Attributes & (FileAttributes.System | FileAttributes.Hidden | FileAttributes.ReparsePoint)) == 0 && d.Name is not ("proc" or "sys" or "dev" or "run" or "snap" or "Windows" or "Program Files" or "Program Files (x86)" or "ProgramData" or "Users")) In(d.FullName, deep - 1);
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
        }
        foreach (var (dir, deep) in roots) if (Directory.Exists(dir)) In(dir, deep);
        var a = new JsonArray();
        foreach (var g in got.Where(g => g.Value.Name.Contains("twisted", StringComparison.OrdinalIgnoreCase) || g.Key.Contains("twisted", StringComparison.OrdinalIgnoreCase) || g.Key.Contains("BCUS98106", StringComparison.OrdinalIgnoreCase)).OrderByDescending(g => g.Value.Bytes).Take(4))
            a.Add(new JsonObject { ["name"] = g.Value.Name, ["path"] = g.Key, ["bytes"] = g.Value.Bytes });
        return a;
    }

    /// <summary>Windows' own window for a file or a folder; its thread (STA) waits. Null: closed without a choice.</summary>
    public static string? Pick(IntPtr window, string what)
    {
        if (what != "folder") return PaintDialogs.OpenFile(window, what == "key" ? "The key file of your disc image" : "Your disc image", what == "key" ? "Key file\0*.dkey;*.key;*.txt\0Every file\0*.*\0" : "Disc image\0*.iso;*.iso.0\0Every file\0*.*\0");
        return Folder(window, "The folder with PS3_GAME in it");
    }
    /// <summary>The system's window for choosing a folder. now: where it opens. Null: closed without a choice.</summary>
    public static string? Folder(IntPtr window, string title, string? now = null)
    {
        if (PaintDialogs.Silent) return PaintDialogs.SilentFile;
#if LINUX
        return Desk.Ask(false, title, "", "", folder: true);
#else
        var o = (IFileOpenDialog)new FileOpenDialog();
        o.SetOptions(0x20 | 0x40 | 0x800); o.SetTitle(title); if (now != null && SHCreateItemFromParsingName(now, IntPtr.Zero, typeof(IShellItem).GUID, out var at) == 0) o.SetFolder(at);      // folders, only real ones, that exist
        if (o.Show(window) != 0) return null;
        o.GetResult(out var item); item.GetDisplayName(0x80058000, out var name); return name;
#endif
    }

#if !LINUX
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)] static extern int SHCreateItemFromParsingName(string path, IntPtr context, in Guid kind, [MarshalAs(UnmanagedType.Interface)] out IShellItem item);
#endif
    [ComImport, Guid("DC1C5A9C-E88A-4dde-A5A1-60F82A20AEF7")] class FileOpenDialog { }
    [ComImport, Guid("42f85136-db7e-439c-85f1-e4075d135fc8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IFileOpenDialog
    {
        [PreserveSig] int Show(IntPtr owner);
        void SetFileTypes(uint n, IntPtr t); void SetFileTypeIndex(uint i); void GetFileTypeIndex(out uint i); void Advise(IntPtr e, out uint c); void Unadvise(uint c); void SetOptions(uint f); void GetOptions(out uint f);
        void SetDefaultFolder(IShellItem i); void SetFolder(IShellItem i); void GetFolder(out IShellItem i); void GetCurrentSelection(out IShellItem i); void SetFileName([MarshalAs(UnmanagedType.LPWStr)] string n); void GetFileName([MarshalAs(UnmanagedType.LPWStr)] out string n);
        void SetTitle([MarshalAs(UnmanagedType.LPWStr)] string t); void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)] string t); void SetFileNameLabel([MarshalAs(UnmanagedType.LPWStr)] string t); void GetResult(out IShellItem i);
    }
    [ComImport, Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IShellItem { void BindToHandler(IntPtr b, ref Guid h, ref Guid r, out IntPtr p); void GetParent(out IShellItem i); void GetDisplayName(uint form, [MarshalAs(UnmanagedType.LPWStr)] out string n); }
}
