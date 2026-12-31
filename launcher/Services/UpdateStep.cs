// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Diagnostics;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>The second step of an update: a copy of the installed Calypso.exe in calypso-update\step, started with --update-step (pid) when the launcher closes. It waits until nobody
/// uses Calypso, looks at the list's signature and at every file once more, puts the new files in place (the old ones go to old\, journal.json knows which) and starts the new
/// Calypso. That one says "works" when its page has drawn itself; until then the step itself goes back: it ends with an error, or says nothing for three minutes. A power cut in between: the
/// next start of Calypso.exe finds the journal (Unfinished) and has everything put back. engine\release.json and Calypso.exe are changed last and each in one go, so that there is always one to start.
/// The old version stays in old\ after that, too, until the new GAME has been as far as its title once (it writes title.txt, hle_extra.cpp): only then it goes. Until then the player can go back.
/// journal.json {from, to, phase, tries, failed, items:[[path, was it there]]}, phase: placing -> try -> kept -> (gone); kept -> back -> (gone).</summary>
public static class UpdateStep
{
    static string Exe => UpdateList.Launcher;                                // (its place in Calypso's folder)
    static string StepExe => Path.Combine(StepDir, Path.GetFileName(Exe));
    static string Dir => Updater.Dir;
    static string OldDir => Path.Combine(Dir, "old");
    static string StepDir => Path.Combine(Dir, "step");
    static string Journal => Path.Combine(Dir, "journal.json");

    /// <summary>Where a file of ours lies. null: not one of ours, or a folder on the way is a link to somewhere else.</summary>
    public static string? Full(string p)
    {
        if (!UpdateList.Ours(p)) return null;
        var root = Top; var f = Path.GetFullPath(Path.Combine(root, Os.Native(p)));
        if (!f.StartsWith(root, StringComparison.OrdinalIgnoreCase)) return null;
        for (var d = f; d != null && d.Length > root.Length; d = Path.GetDirectoryName(d)) if (Link(d)) return null;
        return f;
    }
    /// <summary>Calypso's folder with its last stroke (it may be a whole drive).</summary>
    static string Top => Path.TrimEndingDirectorySeparator(Path.GetFullPath(Paths.Root)) is var r && r.EndsWith(Os.Slash) ? r : r + Os.Slash;
    static bool Link(string d) => (Directory.Exists(d) ? new DirectoryInfo(d).LinkTarget : File.Exists(d) ? new FileInfo(d).LinkTarget : null) != null;
    /// <summary>The update's own folder is a real one, on this drive: across a link nothing can be put in place in one go.</summary>
    public static void OwnFolder() { foreach (var d in new[] { Dir, OldDir, StepDir, Updater.FilesDir }) if (Link(d)) throw new Elsewhere(d); }
    public sealed class Elsewhere(string what) : Exception("leads elsewhere: " + what);

    sealed record State(string From, string To, string Phase, int Tries, bool Failed, SortedDictionary<string, bool> Items)
    {
        public void Keep() { var a = new JsonArray(); foreach (var (p, was) in Items) a.Add(new JsonArray(p, was)); var b = System.Text.Encoding.UTF8.GetBytes(new JsonObject { ["from"] = From, ["to"] = To, ["phase"] = Phase, ["tries"] = Tries, ["failed"] = Failed, ["items"] = a }.ToJsonString()); Again(() => SafeFile.Write(Journal, b)); }
    }
    static int Last(string p) => p.Equals(Exe, StringComparison.OrdinalIgnoreCase) ? 2 : p.Equals("engine/release.json", StringComparison.OrdinalIgnoreCase) ? 1 : 0;
    static SortedDictionary<string, bool> NoItems() => new(Comparer<string>.Create((a, b) => Last(a) != Last(b) ? Last(a) - Last(b) : StringComparer.OrdinalIgnoreCase.Compare(a, b)));
    /// <summary>The journal. null: there is none. It is there and cannot be read (it is written in one go, so somebody else did that): what lies in old\ goes back.</summary>
    static State? Now()
    {
        string text;
        for (int i = 0; ; i++) try { using var r = new StreamReader(new FileStream(Journal, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)); text = r.ReadToEnd(); break; }
            catch (Exception e) when (e is FileNotFoundException or DirectoryNotFoundException) { return null; }
            catch (Exception e) when (i < 60 && e is IOException or UnauthorizedAccessException) { Thread.Sleep(100); }      // (a scanner)
        var items = NoItems();
        try
        {
            var j = JsonNode.Parse(text)!; foreach (var x in j["items"]!.AsArray()) items[x![0]!.GetValue<string>()] = x[1]!.GetValue<bool>();
            return new State(j["from"]?.GetValue<string>() ?? "", j["to"]!.GetValue<string>(), j["phase"]!.GetValue<string>(), j["tries"]!.GetValue<int>(), j["failed"]?.GetValue<bool>() == true, items);
        }
        catch (Exception e)
        {
            Log.Write("update: journal: " + e.Message); items.Clear();
            if (Directory.Exists(OldDir)) foreach (var f in Directory.EnumerateFiles(OldDir, "*", SearchOption.AllDirectories)) if (!f.EndsWith(".copy", StringComparison.Ordinal)) items[Path.GetRelativePath(OldDir, f).Replace('\\', '/')] = true;
            return new State("", "", "placing", 0, false, items);
        }
    }

    // ---------------- in the launcher ----------------
    /// <summary>Starts the second step; the caller closes the launcher.</summary>
    public static void Begin()
    {
        OwnFolder(); Directory.CreateDirectory(StepDir); var to = StepExe; var me = Environment.ProcessPath!;
        try { File.Copy(me, to + ".new", true); File.Move(to + ".new", to, true); }
        catch (Exception e) when (File.Exists(to) && File.Exists(Journal) && e is IOException or UnauthorizedAccessException) { Log.Write("update: the step of the last time does it: " + e.Message); }      // a full drive must not close the way back
        Runs(to); var p = new ProcessStartInfo(to) { WorkingDirectory = Paths.Root, UseShellExecute = false }; p.ArgumentList.Add("--update-step"); p.ArgumentList.Add(Environment.ProcessId.ToString());
        using var s = Process.Start(p); Log.Write("update: second step, pid " + s?.Id);
    }

    /// <summary>At the start of the launcher: an update that was cut off is put back first (true: this launcher has to close). A new version that never got as far as its page is given three starts.</summary>
    public static bool Unfinished()
    {
        if (!File.Exists(Journal)) return false;
        try
        {
            if (Now() is not { } j || j.Phase == "kept") return false;
            if (j.Phase == "try" && j.Tries < 3) { (j with { Tries = j.Tries + 1 }).Keep(); return false; }
            Log.Write("update: it was cut off, everything goes back"); Begin();
        }
        catch (Exception e) { Log.Write("update: the way back: " + e); Stuck(); }                  // half old, half new: it does not open like that
        return true;
    }

    /// <summary>Neither forward nor back: a file is held, the drive is full, a scanner is in the way. Said once, in a window; the next start tries again.</summary>
    static void Stuck()
    {
        const string text = "An update of Calypso was cut off and cannot be put right just now. Close everything that uses Calypso\u2019s folder, or restart the PC, then start Calypso again. Your game and your saves are safe.";
#if UPDATE_TEST
        Log.Write("test: a window says: " + text);
#else
        Host.WinHost.ShowError(text);
#endif
    }

    /// <summary>The page of this version has drawn itself, so the launcher works. Its number right after an update, else null. The old version stays until the game was at its title.</summary>
    public static string? Works()
    {
        var j = Now();
        if (j is { Phase: "try" }) { Again(() => File.Delete(TitleFile)); (j with { Phase = "kept", Tries = 0, Failed = false }).Keep(); try { Directory.Delete(Updater.FilesDir, true); } catch (Exception) { } return j.To; }
        if (j == null) Clear(OldDir); else if (j.Phase == "kept" && j.To != Updater.Installed) { Log.Write("update: this is not the version that was put in place, the old one goes"); Forget(); } else Title();
        Clear(StepDir);                                                         // (it is still at work right after an update: the next start clears it away)
        return null;
    }
    static void Clear(string dir) { if (Directory.Exists(dir)) try { if (Link(dir)) Directory.Delete(dir); else Directory.Delete(dir, true); } catch (Exception e) { Log.Write("update: " + e.Message); } }
    static void Forget() { ModHouse.Keep(); Again(() => File.Delete(Journal)); Clear(OldDir); try { File.Delete(TitleFile); } catch (Exception) { } PlayerSetup.ClearOld(); }

    // ---------------- the new game ----------------
    static string TitleFile => Path.Combine(Dir, "title.txt");
    /// <summary>The old version is still here: neither its files nor the game file it plays with may go.</summary>
    public static bool Kept => File.Exists(Journal);
    /// <summary>Was the new game at its title? Then the old version goes.</summary>
    static bool Title()
    {
        if (!File.Exists(TitleFile)) return false;
        if (Now() is { Phase: "kept" } j) { Log.Write("update: the game of " + j.To + " was at its title, the old version goes"); Forget(); }
        return true;
    }
    /// <summary>A game has ended, or the setup after an update has failed (code: not 0). True: something is different for the page. He may have closed it before the title came: that alone counts from the second time.</summary>
    public static bool Ended(int code)
    {
        if (Now() is not { Phase: "kept" } j) return false;
        if (!Title() && !j.Failed) { Log.Write("update: the game of " + j.To + " did not get to its title (" + code + "), " + j.From + " is still here"); (j with { Tries = j.Tries + 1, Failed = code != 0 || j.Tries > 0 }).Keep(); }
        return true;
    }
    /// <summary>The version he can go back to, once the new game did not get to its title. null: no reason, or none there.</summary>
    public static string? WayBack { get { try { return Now() is { Phase: "kept", Failed: true } j ? j.From : null; } catch (Exception) { return null; } } }
    /// <summary>He keeps the new version: asked again only when its game fails once more.</summary>
    public static void Stay() { if (Now() is { Phase: "kept", Failed: true } j) (j with { Failed = false }).Keep(); }
    /// <summary>He goes back: the second step does it; the caller closes the launcher.</summary>
    public static void GoBack()
    {
        var j = Now(); if (j is not { Phase: "kept" }) throw new InvalidOperationException("no old version");
        (j with { Phase = "back" }).Keep();
        try { Begin(); } catch (Exception) { j.Keep(); throw; }
    }

    // ---------------- the second step ----------------
    public static int Run(string pid)
    {
        var root = Path.TrimEndingDirectorySeparator(Path.GetFullPath(Paths.Root));
        if (!Paths.Player || !string.Equals(Path.TrimEndingDirectorySeparator(AppContext.BaseDirectory), Path.GetFullPath(StepDir), StringComparison.OrdinalIgnoreCase)) { Log.Write("update: not started from its place"); return 1; }
        if (int.TryParse(pid, out var n)) try { using var p = Process.GetProcessById(n); p.WaitForExit(60000); } catch (ArgumentException) { }
        var one = Alone(60);                                                    // a double click on Calypso meanwhile: "already open"
        if (one == null) { Log.Write("update: another Calypso is open"); return 1; }
        UpdateList? l = null; string? no = null; bool placed = false, stuck = false; State? was = null;
        try
        {
            OwnFolder(); was = Now();
            if (was != null && was.Phase != "kept")
            {
                if (was.Phase == "back" && Busy(was.Items.Keys) is { } b) { was = was with { Phase = "kept" }; was.Keep(); no = b + " is in use. Close it, then go back once more. Nothing was changed."; }
                else { Back(was); no = was.Phase == "back" ? "Calypso " + was.From + " is back." : was.To.Length == 0 ? "An update was cut off. Your old version is back." : "The update to " + was.To + " was cut off. " + (was.From == "" ? "Your old version" : "Calypso " + was.From) + " is back."; if (was.Phase == "back") Updater.Bad(was.To); }
            }
            else
            {
                l = UpdateList.Read(File.ReadAllBytes(Updater.ListFile), Updater.Key);
                if (!UpdateList.Newer(l.Version, Updater.Installed)) throw new InvalidDataException(l.Version + " is not newer than " + Updater.Installed);
                no = Place(l, was); placed = no == null;
            }
        }
        catch (Exception e)
        {
            Log.Write("update: " + e); no = "The update could not be put in place. Your version stays as it was.";
            try { if (Now() is { } j && j.Phase != "kept") { Back(j); if (was != null) no = "The update could not be put in place. Calypso " + j.From + " is back."; } } catch (Exception x) { Log.Write("update: the way back: " + x); stuck = true; }
        }
        finally { one.Dispose(); }
        if (stuck) { Stuck(); return 1; }                                                   // (never started like this: it would find the journal and come back here, again and again)
        if (!placed) { Updater.Say(no!); if (GameLauncher.FindRunning().GamePid == 0) Start(root); return 1; }      // (a game that was started in between: no window over it)

        Opened(); var q = Start(root, "--updated"); int code = -1; bool Waits() { try { return Now() is { Phase: "try" }; } catch (Exception) { return true; } }
        for (var t = Stopwatch.StartNew(); Waits() && t.Elapsed < TimeSpan.FromMinutes(3); Thread.Sleep(200))
            if (q == null || q.HasExited)
            {
                Thread.Sleep(300); code = q?.ExitCode ?? -1; if (Opened()) break;
                // the AppImage itself did not open, so the new version was never asked: once more without FUSE, and if that does not do either, it is not the version's fault
                if (Unfused)
                {
                    Log.Write("update: the AppImage cannot be opened from here (" + code + "), " + l!.Version + " stays in place");
#if !UPDATE_TEST
                    Host.WinHost.ShowError("Calypso " + l.Version + " is in place. Start Calypso again.");
#endif
                    return 0;
                }
                Log.Write("update: the AppImage cannot be mounted (" + code + "), once more without FUSE"); Unfused = true; q = Start(root, "--updated");
            }
        if (!Waits()) return 0;                                                             // it works
        if (q is { HasExited: true } && code == 0) return 0;                                // closed at once by the player: the next start decides
        if (GameLauncher.FindRunning().GamePid != 0) return 0;                              // he plays already, so it works
        Log.Write("update: " + l!.Version + " does not start (" + code + "), the old one comes back");
        try { if (q is { HasExited: false }) { q.Kill(true); q.WaitForExit(10000); } } catch (Exception e) { Log.Write("update: " + e.Message); }
        one = Alone(30);
        try { var j = Now()!; Back(j); Updater.Bad(l.Version); Updater.Say("Calypso " + l.Version + " did not start on this PC. " + (j.From == "" ? "Your old version" : "Calypso " + j.From) + " is back."); }
        catch (Exception e) { Log.Write("update: the way back: " + e); stuck = true; }
        finally { one?.Dispose(); }
        if (stuck) Stuck(); else Start(root);
        return 1;
    }

    /// <summary>The place of the one open launcher. null: somebody else keeps it.</summary>
    static OneLauncher? Alone(int seconds)
    {
        for (var t = Stopwatch.StartNew(); t.Elapsed.TotalSeconds < seconds; Thread.Sleep(100)) if (OneLauncher.Take() is { } m) return m;
        return null;
    }

    /// <summary>What opens Calypso on Linux: the AppImage (AppRun names it). null: the launcher itself.</summary>
    static string? StartFile => Os.Linux && Environment.GetEnvironmentVariable("CALYPSO_START_FILE") is { Length: > 0 } f && File.Exists(f) ? f : null;
    /// <summary>A system without FUSE: the AppImage unpacks itself for every start. AppRun sets it when it was started like that, and all that comes after inherits it.</summary>
    static bool Unfused { get => Environment.GetEnvironmentVariable("APPIMAGE_EXTRACT_AND_RUN") == "1"; set => Environment.SetEnvironmentVariable("APPIMAGE_EXTRACT_AND_RUN", value ? "1" : null); }
    static string OpenedFile => Path.Combine(Dir, "opened.txt");
    /// <summary>Did the AppImage get as far as its first line (AppRun writes this file)? The sign is taken away. Without an AppImage: always.</summary>
    static bool Opened() { if (StartFile == null) return true; var was = File.Exists(OpenedFile); try { File.Delete(OpenedFile); } catch (Exception) { } return was; }

    static Process? Start(string root, params string[] args)
    {
        try { var p = new ProcessStartInfo(StartFile ?? Path.Combine(root, Os.Native(Exe))) { WorkingDirectory = root, UseShellExecute = false }; if (StartFile != null) p.Environment["CALYPSO_OPENED"] = OpenedFile; foreach (var a in args) p.ArgumentList.Add(a); return Process.Start(p); }
        catch (Exception e) { Log.Write("update: Calypso did not start: " + e.Message); return null; }
    }

    /// <summary>null: it is in place. Else why not; nothing was changed then.</summary>
    static string? Place(UpdateList l, State? kept)
    {
        if (kept != null && kept.To != Updater.Installed) { Forget(); kept = null; }
        // what is different, and what the installed version brought along that the new one has no more
        var put = new List<string>(); var gone = new List<string>();
        foreach (var (p, f) in l.Files)
        {
            var at = Full(p) ?? throw new Elsewhere(p); var i = new FileInfo(at);
            if (Directory.Exists(at)) throw new InvalidDataException("a folder is in its place: " + p);
            if (!i.Exists || i.Length != f.Bytes || Updater.Sha(at) != f.Sha) put.Add(p);
        }
        if (JsonNode.Parse(File.ReadAllText(Path.Combine(Paths.Root, "engine", "release.json")))?["files"] is JsonObject was)
            foreach (var (p, _) in was) if (!l.Files.ContainsKey(p) && Full(p) is { } at && File.Exists(at)) gone.Add(p);
        put = put.OrderBy(Last).ToList();
        foreach (var sha in put.Select(p => l.Files[p].Sha).Distinct())
        {
            var s = Path.Combine(Updater.FilesDir, sha);
            if (!File.Exists(s) || Updater.Sha(s) != sha) { Log.Write("update: not as signed: " + sha); return "A file of the update is missing or was changed. Nothing here was changed. Load it again."; }
        }
        if (Busy(put.Concat(gone)) is { } busy) return busy + " is in use. Close it, then update once more. Nothing was changed.";
        // an old version whose follower's game was never at its title stays the one to go back to: what is in old\ already is not touched, and what lies in the folder now is of no use to anybody
        var items = NoItems(); if (kept != null) foreach (var (p, there) in kept.Items) items[p] = there; else if (Directory.Exists(OldDir)) Directory.Delete(OldDir, true);
        var mine = put.Concat(gone).Where(p => !items.ContainsKey(p)).ToHashSet(StringComparer.OrdinalIgnoreCase); foreach (var p in mine) items[p] = File.Exists(Full(p));
        var j = new State(kept?.From ?? Updater.Installed ?? "", l.Version, "placing", 0, false, items); j.Keep();
        var left = put.GroupBy(p => l.Files[p].Sha).ToDictionary(g => g.Key, g => g.Count());
        Cut(); foreach (var p in gone) { if (mine.Contains(p)) { var o = Old(p); Again(() => File.Move(Full(p)!, o)); } else Again(() => File.Delete(Full(p)!)); Cut(); }
        foreach (var p in put)
        {
            var at = Full(p)!; Directory.CreateDirectory(Path.GetDirectoryName(at)!); var sha = l.Files[p].Sha; var s = Path.Combine(Updater.FilesDir, sha);
            if (left[sha]-- > 1) { Copy(s, s + ".copy"); s += ".copy"; }                                            // the same bytes in two places
            if (File.Exists(at) && mine.Contains(p))
            {
                var o = Old(p);
                if (Last(p) > 0) { Copy(at, o + ".copy"); if (p == Exe) Runs(o + ".copy"); File.Move(o + ".copy", o); }       // never a moment without a Calypso.exe, or without the file it knows its folder by
                else Again(() => File.Move(at, o));
            }
            if (p == Exe) Runs(s); Cut(p); Again(() => File.Move(s, at, true)); Cut();
        }
        foreach (var p in put) if (Updater.Sha(Full(p)!) != l.Files[p].Sha) throw new InvalidDataException("changed while it was put in place: " + p);      // looked at where it lies: nothing gets in between the look and the use
        foreach (var p in gone) for (var d = Path.GetDirectoryName(Full(p)!); d != null && d.Length > Paths.Root.Length && Directory.Exists(d) && !Directory.EnumerateFileSystemEntries(d).Any(); d = Path.GetDirectoryName(d)) Directory.Delete(d);
        Cut(); (j with { Phase = "try" }).Keep(); Cut(); Log.Write("update: " + l.Version + " is in place, " + put.Count + " files, " + gone.Count + " taken away");
        return null;
    }

    static void Copy(string from, string to) { using var a = File.OpenRead(from); using var b = new FileStream(to, FileMode.Create); a.CopyTo(b); b.Flush(true); }      // down to the disc: a power cut a moment later leaves no empty file
    static string Old(string p) { var o = Path.Combine(OldDir, Os.Native(p)); Directory.CreateDirectory(Path.GetDirectoryName(o)!); return o; }

    /// <summary>Everything as it was, by the journal; the same again when it was cut off itself.</summary>
    static void Back(State j)
    {
        if (j.Phase == "back" && File.Exists(Path.Combine(OldDir, "engine", "release.json")) && (Release("id", OldDir) != Release("id", Paths.Root) || PlayerSetup.Cars(OldDir) != PlayerSetup.Cars(Paths.Root))) PlayerSetup.Anew();      // the setup may have put things of the new version beside the game
        foreach (var (p, was) in j.Items.Reverse())
        {
            Cut();
            var at = Full(p); if (at == null) continue; var o = Path.Combine(OldDir, Os.Native(p));
            if (File.Exists(o)) { Directory.CreateDirectory(Path.GetDirectoryName(at)!); Again(() => File.Move(o, at, true)); }
            else if (!was && File.Exists(at)) { Again(() => File.Delete(at)); for (var d = Path.GetDirectoryName(at); d != null && d.Length > Top.Length && Directory.Exists(d) && !Directory.EnumerateFileSystemEntries(d).Any(); d = Path.GetDirectoryName(d)) Again(() => Directory.Delete(d)); }
        }
        Cut(); Again(() => File.Delete(Journal)); Cut(); Clear(OldDir); Log.Write("update: everything is as it was");
    }
    /// <summary>Linux: a file that came out of a pack may not be started until it is told so.</summary>
    static void Runs(string file) { if (!OperatingSystem.IsWindows()) File.SetUnixFileMode(file, (UnixFileMode)0b111_101_101); }
    static int cuts;
    /// <summary>Tests only: the power goes out here (CALYPSO_UPDATE_CUT: at this file, or at this many-th of all the places where it matters).</summary>
    [Conditional("UPDATE_TEST")] static void Cut(string? at = null)
    {
        var want = Environment.GetEnvironmentVariable("CALYPSO_UPDATE_CUT"); if (string.IsNullOrEmpty(want) || want != at && want != (++cuts).ToString()) return;
        Log.Write("update: TEST: the power goes out at " + want); Environment.Exit(99);
    }
    static string Release(string name, string root) { try { return JsonNode.Parse(File.ReadAllText(Path.Combine(root, "engine", "release.json")))?[name]?.GetValue<string>() ?? ""; } catch (Exception) { return ""; } }

    /// <summary>A scanner or the indexer holds a new file for a moment.</summary>
    static void Again(Action a) { for (int i = 0; ; i++) try { a(); return; } catch (Exception e) when (i < 60 && e is IOException or UnauthorizedAccessException) { Thread.Sleep(100); } }

    /// <summary>What still uses Calypso's files after 20 seconds. null: nobody.</summary>
    static string? Busy(IEnumerable<string> files)
    {
        var all = files.ToList();
        for (var t = Stopwatch.StartNew(); ; Thread.Sleep(500)) { var b = InUse(all); if (b == null || t.Elapsed > TimeSpan.FromSeconds(20)) { if (b != null) Log.Write("update: in use: " + b); return b; } }
    }

    /// <summary>What uses Calypso's files: a program of its folder that runs, or one of these files held open by anybody. null: nobody.</summary>
    static string? InUse(IEnumerable<string> files)
    {
        var root = Top;
        foreach (var p in Process.GetProcesses())
            using (p) try { if (p.Id != Environment.ProcessId && GameLauncher.ImagePath(p.Id) is { } f && f.StartsWith(root, StringComparison.OrdinalIgnoreCase)) return Path.GetFileName(f); } catch (Exception) { }
        foreach (var p in files)
        {
            var at = Full(p); if (at == null || !File.Exists(at)) continue;
            try { if ((File.GetAttributes(at) & FileAttributes.ReadOnly) != 0) File.SetAttributes(at, FileAttributes.Normal); using var f = new FileStream(at, FileMode.Open, FileAccess.ReadWrite, FileShare.None); }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return Path.GetFileName(at); }
        }
        return null;
    }
}
