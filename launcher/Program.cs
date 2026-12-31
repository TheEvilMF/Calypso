// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Runtime.InteropServices;
using System.Text;
using Calypso.Host;
using Microsoft.Win32.SafeHandles;

namespace Calypso;

static class Program
{
    const string Usage =
        "Calypso - the Twisted Metal (2012) PC port's launcher\n" +
        "  Calypso.exe                open the launcher\n" +
        "  Calypso.exe --dry-run      print what Play would start (program, folder, every variable), then exit (nothing is started)\n" +
        "  Calypso.exe --dry-run --env   only the variables, KEY=VALUE sorted by name (to compare with play.bat's)\n" +
        "  Calypso.exe --dry-run --build ref   as if that build were chosen (rust or ref; not saved)\n" +
        "  Calypso.exe --dry-run --careful   as the page\u2019s \"careful way\" would start it (Services\\StartTrouble.cs)\n" +
        "  Calypso.exe --mods         list the mods folder (a .zip in it is unpacked), make the PNG textures of those that are on\n" +
        "  Calypso.exe --play         open the launcher and start the game at once\n" +
        "  Calypso.exe --mods-hand    (the game starts this: Services\\ModsHand.cs)\n" +
        "  Calypso.exe --play-mod <n> open the launcher and press PLAY on that mod with a program of its own (its number at GameBanana);\n" +
        "                             --what <word>: on another of its buttons, for example Settings\n" +
        "  Calypso.exe --shot <dir>   save <dir>\\home.png, graphics.png, evilhd.png, controls.png (the pages as drawn,\n" +
        "                             1600 x 1000, sound muted, Play turned off), then exit\n" +
        "  Calypso.exe --devtools     with the browser's developer tools (F12), context menu and reload keys\n" +
        "Environment: CALYPSO_ROOT (the project root; default: the first folder up from Calypso.exe with play.bat in it),\n" +
        "  CALYPSO_START (#page to open, e.g. #graphics), CALYPSO_SHOT_ROUTES (home,graphics,... for --shot),\n" +
        "  CALYPSO_SHOT_SIZE (1067x667: pictures of a smaller window), CALYPSO_SCREEN (1366x728@96: the free part of the screen\n" +
        "  and its DPI for a test of the window's size, instead of the real ones),\n" +
        "  CALYPSO_SHOT_DELAY (ms each page settles before its picture, default 1500), CALYPSO_SHOT_VISIBLE=1 (--shot window\n" +
        "  on the screen; default: drawn off it), CALYPSO_SHOT_JS (a script run in the page first; window.__shotResult ->\n" +
        "  <dir>\\shot-result.txt), CALYPSO_DEVTOOLS=1, CALYPSO_NO_PLAY=1, CALYPSO_TRACE=1 (page messages and disc requests\n" +
        "  to launcher.log).\n" +
        "Exit codes: 0 fine, 1 error (--dry-run: the launch would fail), 2 --shot: the page did not load or timed out,\n" +
        "  3 no WebView2 runtime / it failed, 4 it cannot work from here, or files of it are missing.\n" +
        "Calypso.exe is a windowed program: from cmd use 'start /wait Calypso.exe --dry-run', from PowerShell pipe it\n" +
        "  ('Calypso.exe --dry-run | Out-String') so the shell waits for it.\n";

#if UPDATE_TEST
    public const string OneName = @"Local\Calypso.Launcher.Test";      // (a Calypso of the player may be open)
#else
    public const string OneName = @"Local\Calypso.Launcher";
#endif

    /// <summary>--play</summary>
    public static bool PlayAtOnce;
    /// <summary>--play-mod (number): the mod he chose in the game's own page MODS (ModsHand.cs). 0: none.</summary>
    public static int PlayMod;
    /// <summary>--what (word): with --play-mod, the word on another of its buttons.</summary>
    public static string PlayWhat = "";

    [STAThread]
    static int Main(string[] args)
    {
        AppDomain.CurrentDomain.UnhandledException += (_, e) => Log.Write("unhandled: " + e.ExceptionObject);
        TaskScheduler.UnobservedTaskException += (_, e) => { Log.Write("unobserved: " + e.Exception); e.SetObserved(); };

        string? shotDir = null, buildOverride = null;
        bool careful = false, dryRun = false, envOnly = false, mods = false, help = false, badArgs = false, updated = false;
        if (args.Length == 2 && args[0] == "--update-step") { Log.Write("start " + Bridge.Version + " --update-step"); return UpdateStep.Run(args[1]); }      // (UpdateStep.cs: started by the launcher only)
#if LINUX
        if (LinuxStart.Take(args) is { } code) return code;      // --check, --seed (Linux\LinuxStart.cs)
#endif
        if (args is ["--mods-hand"]) { Log.Write("start " + Bridge.Version + " --mods-hand"); try { return ModsHand.Alone(); } catch (Exception e) { Log.Write("mods: " + e); return 1; } }
#if UPDATE_TEST
        if (args is ["--mods-test"]) return ModsHand.Test();
#endif
        if (args is [var link] && ModLink.Is(link)) { ModLink.Take(link); args = []; }      // (then as always: the open window comes forward, or one opens)
        if (args.Length == 2 && args[0] == "--discord-status") return DiscordStatus.Test(args[1]);      // for tests
        var devTools = Environment.GetEnvironmentVariable("CALYPSO_DEVTOOLS") == "1";
        for (var i = 0; i < args.Length; i++)
        {
            switch (args[i].ToLowerInvariant())
            {
                case "--shot":
                    if (i + 1 < args.Length && !args[i + 1].StartsWith("--")) shotDir = args[++i];
                    else badArgs = true;
                    break;
                case "--dry-run": dryRun = true; break;
                case "--env": envOnly = true; break;
                case "--careful": careful = true; break;
                case "--mods": mods = true; break;
                case "--play": PlayAtOnce = true; break;
                case "--play-mod": if (i + 1 < args.Length && int.TryParse(args[i + 1], System.Globalization.NumberStyles.None, System.Globalization.CultureInfo.InvariantCulture, out var mod)) { PlayMod = mod; i++; } break;
                case "--what": if (i + 1 < args.Length && args[i + 1].Length < 30) PlayWhat = args[++i]; break;
                case "--build":
                    if (i + 1 < args.Length && !args[i + 1].StartsWith("--")) buildOverride = args[++i];
                    else badArgs = true;
                    break;
                case "--devtools": devTools = true; break;
                case "--updated": updated = true; break;
                case "--help": case "-h": case "-?": case "/?": help = true; break;
                default: Log.Write("unknown argument '" + args[i] + "' left out"); break;
            }
        }
        if (help || badArgs || dryRun || mods || shotDir != null) ConsoleOut.Attach();
        Log.Write("start " + Bridge.Version + (args.Length > 0 ? " " + string.Join(' ', args) : ""));
        if (help || badArgs)
        {
            (badArgs ? Console.Error : Console.Out).Write((badArgs ? "--shot needs a folder, --build a choice\n" : "") + Usage);
            return badArgs ? 1 : 0;
        }

        try
        {
            if (dryRun) return DryRun(envOnly, buildOverride, careful);
            if (mods)
            {
                foreach (var m in Mods.List()) Console.Out.WriteLine((m.On ? "on   " : "off  ") + m.Name + (m.Name == m.Id ? "" : " [" + m.Id + "]") + ": " + m.Files + " files, " + m.Textures + " textures" + (m.Balance ? ", balance" : ""));
                foreach (var l in Mods.Problems) Console.Error.WriteLine(l);
                Mods.Prepare();
                return 0;
            }
            return Open(devTools, shotDir == null ? null : Path.GetFullPath(shotDir), updated);
        }
        catch (Exception e)
        {
            Log.Write("fatal: " + e);
            if (updated) return 1;                    // the second step waits for this answer and brings the old version back
            if (shotDir == null) WinHost.ShowError("Calypso stopped unexpectedly. Start it again.");
            else Console.Error.WriteLine("fatal: " + e.Message);
            return 1;
        }
    }

    static int Open(bool devTools, string? shotDir, bool updated)
    {
        // one launcher at a time: a second start brings the open one forward (--shot runs are left alone)
        OneLauncher? one = null;
        if (shotDir == null)
        {
            one = OneLauncher.Take();
            if (one == null) Log.Write("already open: bringing that window forward");
            // (Linux: the other one may be just starting, just closing, or an update may be put in place: it answers in a moment, or it is gone and this one opens)
            for (var t = System.Diagnostics.Stopwatch.StartNew(); one == null; Thread.Sleep(300), one = OneLauncher.Take())
            {
                if (WinHost.ActivateExisting() || !Os.Linux) return 0;
                if (t.Elapsed.TotalSeconds > 60) { Log.Write("the open one does not answer"); if (!updated) WinHost.ShowError("Calypso is open already, but it does not answer. Restart the PC, then start it again."); return 0; }
            }
        }

        if (shotDir == null && Paths.Player && UpdateStep.Unfinished()) return 0;      // an update was cut off: the second step puts everything back and opens Calypso again
        var look = shotDir == null;
#if UPDATE_TEST
        look |= Environment.GetEnvironmentVariable("CALYPSO_SHOT_RESUME") == "1";
#endif
        if (look) try { ModProgram.Resume(); } catch (Exception e) { Log.Write("mods: " + e); }      // a mod ran when the launcher was closed: before anything of ours is read
#if UPDATE_TEST
        if (Environment.GetEnvironmentVariable("CALYPSO_UPDATE_HEADLESS") is { Length: > 0 } test) return UpdateTest(test);
#endif
        if (ModProgram.Now == null && FirstLook.Trouble() is { } no)      // a player's Calypso that cannot work here says so before its first page (a mod still runs: what it did to our files is put right when it ends)
        {
            Log.Write("not here: " + no.Head); if (updated) return 4;
            if (shotDir != null) Console.Error.WriteLine(no.Head + ". " + no.Text);
            else if (no.Page != null) WinHost.ShowError(no.Head + "\n\n" + no.Text, no.Button!, no.Page);
            else WinHost.ShowError(no.Head + "\n\n" + no.Text);
            return 4;
        }

        var wv = WinHost.RuntimeVersion();
        if (wv == null)
        {
            Log.Write(Os.Linux ? "nothing to draw a window with" : "no WebView2 runtime"); if (updated) return 3;
#if LINUX
            WinHost.ShowError(WinHost.NoWindow); return 3;
#else
            const string msg = "A part of Windows is missing: Microsoft Edge WebView2. Install it, then start Calypso again.";
            if (shotDir == null) WinHost.ShowError(msg, "Open Microsoft\u2019s page", "https://developer.microsoft.com/microsoft-edge/webview2/"); else Console.Error.WriteLine(msg);
            return 3;
#endif
        }
        Log.Write((Os.Linux ? "window by " : "WebView2 runtime ") + wv);

        var ui = FindUi();
        if (ui == null)
        {
            Log.Write("no ui folder (index.html) next to " + AppContext.BaseDirectory); if (updated) return 4;
            const string msg = "Parts of Calypso are missing. Start Calypso-Setup.exe once more, or unzip it again over this folder.";
            if (shotDir == null) WinHost.ShowError(msg); else Console.Error.WriteLine(msg);
            return 4;
        }

        string? disc = null;
        try { disc = Paths.DiscRoot; } catch (Exception e) { Log.Write("disc: " + e.Message); }
        Log.Write("root " + SafeRoot() + ", game files " + (disc ?? "not found") + ", page " + ui);

        // (--shot runs use their own data folder: WebView2 will not share one between two windows started with different
        // browser options, and a launcher may be open at the same time)
        var host = new WinHost(disc, ui, DataDir() + (shotDir != null ? "-shot" : ""), devTools, shotDir) { FreshPage = updated };
        var allowPlay = shotDir == null && Environment.GetEnvironmentVariable("CALYPSO_NO_PLAY") != "1";
        var bridge = new Bridge(host, allowPlay);
        host.Message += bridge.OnMessage;
        if (shotDir == null) ModsHand.Begin();                  // the game's page MODS
        int code;
        try { code = host.Run(); }
        finally { bridge.Detach(); }
        GC.KeepAlive(one);
        Log.Write("end " + code);
        return code;
    }

#if UPDATE_TEST
    /// <summary>Tests only (lab, no window): "ask" = is there something newer; "now" = and load it and put it in place; "ended" = a game has ended; "back" = and he goes back to the old version; all say "works" first, as the page would.</summary>
    static int UpdateTest(string what)
    {
        if (Environment.GetEnvironmentVariable("CALYPSO_UPDATE_BREAK") is { Length: > 0 } b && b == Updater.Installed) { Log.Write("test: " + b + " does not start"); return 5; }
        if (what == "evil") return EvilTest(); if (what == "code") return CodeTest();
        Updater.Confirm(); if (what == "works") { Log.Write("test: opened " + Updater.Installed + " " + Updater.Status()?.ToJsonString()); return 0; }
        using var over = new ManualResetEventSlim(); int code = 0; Updater.Go += () => { code = 10; over.Set(); };
        if (what is "ended" or "back")
        {
            Updater.GameEnded(what == "ended" ? 0 : 1); Log.Write("test: ended " + Updater.Status()?.ToJsonString()); if (what == "ended") return 0;
            Environment.SetEnvironmentVariable("CALYPSO_UPDATE_HEADLESS", "works"); if (Updater.Return() is { } no) { Log.Write("test: no way back: " + no); return 11; } return over.IsSet ? 10 : 12;
        }
        Updater.Check(TimeSpan.Zero).Wait(); Log.Write("test: asked " + Updater.Status()?.ToJsonString()); if (what != "now" || Updater.Status()?["phase"]?.GetValue<string>() != "new") return 0;
        Environment.SetEnvironmentVariable("CALYPSO_UPDATE_HEADLESS", "works");
        Updater.Changed += () => { var at = Updater.Status()!["phase"]!.GetValue<string>(); if (at is "failed" or "new") { code = at == "new" ? 13 : 11; over.Set(); } };
        Updater.Now(); if (!over.Wait(TimeSpan.FromMinutes(2))) code = 12;
        Log.Write("test: " + code + " " + Updater.Status()!.ToJsonString()); return code;
    }
    /// <summary>Tests only (launcher\tests\test_badcode.py): what the page would say about games that ended with these codes, then the game's code is built again when that is asked for.</summary>
    static int CodeTest()
    {
        foreach (var c in (Environment.GetEnvironmentVariable("CALYPSO_TEST_ENDS") ?? "").Split(',', StringSplitOptions.RemoveEmptyEntries)) Log.Write("test: " + c + " " + (StartTrouble.Why(unchecked((int)Convert.ToUInt32(c, 16)), TimeSpan.FromSeconds(9), false, false, true)?.ToJsonString() ?? "null"));
        if (Environment.GetEnvironmentVariable("CALYPSO_TEST_REBUILD") != "1") return 0;
        var no = PlayerSetup.Rebuild(); Log.Write("test: rebuild " + (no ?? "runs") + " " + PlayerSetup.Status().ToJsonString()); while (PlayerSetup.Running) Thread.Sleep(50); Thread.Sleep(300);
        Log.Write("test: after " + PlayerSetup.Status().ToJsonString()); return no == null ? 0 : 1;
    }
    /// <summary>Tests only (tools\test_evilhd.py): Evil HD begins, is ended for a game (how long does that take?), goes on, and is refused.</summary>
    static int EvilTest()
    {
        bool Till(Func<bool> f, int s) { for (int i = 0; i < s * 20; i++) { if (f()) return true; Thread.Sleep(50); } return false; }
        EvilHdMaker.Begin(); EvilHdMaker.Know(null); if (!Till(GameLauncher.BakeToolRuns, 90)) { Log.Write("test: it does not begin " + EvilHdMaker.Status()?.ToJsonString()); return 1; }
        Thread.Sleep(700); var t = System.Diagnostics.Stopwatch.StartNew(); EvilHdMaker.Hold(); Log.Write("test: ended for a game after " + t.ElapsedMilliseconds + " ms, still there: " + GameLauncher.BakeToolRuns());
        Thread.Sleep(10000); Log.Write("test: held: " + !EvilHdMaker.Running); if (!Till(GameLauncher.BakeToolRuns, 60)) { Log.Write("test: it does not go on"); return 1; }
        Log.Write("test: it goes on"); Thread.Sleep(700); EvilHdMaker.Hold(); Log.Write("test: room for an update: " + GameLauncher.Close()); Thread.Sleep(6000); Log.Write("test: held for the update: " + !EvilHdMaker.Running); GameLauncher.Open();
        if (!Till(GameLauncher.BakeToolRuns, 60)) { Log.Write("test: it does not go on after an update"); return 1; }
        EvilHdMaker.Tell("no"); Till(() => !Directory.Exists(Path.Combine(Paths.Root, "evilhd", "make")), 15); Log.Write("test: refused " + EvilHdMaker.Status()?.ToJsonString()); EvilHdMaker.End(); return 0;
    }
#endif

    /// <summary>--dry-run: what the Play button would start with the saved settings (GameLauncher.Describe: program, folder,
    /// every variable, the cleared ones, the after-game step, any problem); --dry-run --env: only the variables, as
    /// KEY=VALUE lines sorted by name. Nothing is started. Exit code 1 when Play would fail.</summary>
    static int DryRun(bool envOnly, string? buildOverride = null, bool careful = false)
    {
        var s = Settings.Load();
        if (buildOverride != null) { s.AutoSave = false; if (!s.Set("build", buildOverride)) Console.Error.WriteLine("--build: unknown choice '" + buildOverride + "'"); }
        if (s.LastError != null) Log.Write("settings: " + s.LastError);
        var r = GameLauncher.Launch(s, true, default, careful);
        var o = Console.Out;
        if (envOnly)
        {
            foreach (var kv in r.Env.OrderBy(k => k.Key, StringComparer.OrdinalIgnoreCase)) o.WriteLine(kv.Key + "=" + kv.Value);
            if (r.Error != null) Console.Error.WriteLine("problem: " + r.Error);
        }
        else
        {
            o.WriteLine("Calypso " + Bridge.Version + " --dry-run (settings: " + Safe(() => Paths.SettingsFile) + "; nothing is started)");
            o.Write(GameLauncher.Describe(s));
        }
        o.Flush();
        Log.Write("dry run: " + r.Env.Count + " variables" + (r.Error != null ? ", problem: " + r.Error : ""));
        return r.Error == null ? 0 : 1;
    }

    /// <summary>The page: ui\ next to Calypso.exe (copied there by the build); when run from somewhere else, the project's
    /// own launcher\ui.</summary>
    static string? FindUi()
    {
        var here = Path.Combine(AppContext.BaseDirectory, "ui");
        if (File.Exists(Path.Combine(here, "index.html"))) return here;
        try
        {
            var beside = Path.Combine(Paths.Root, "ui");                    // (Linux: the launcher lies in engine/linux)
            if (Os.Linux && File.Exists(Path.Combine(beside, "index.html"))) return beside;
            var dev = Path.Combine(Paths.Root, "launcher", "ui");
            if (File.Exists(Path.Combine(dev, "index.html"))) return dev;
        }
        catch { }
        return null;
    }

    /// <summary>WebView2's own data (cache, local storage): %LOCALAPPDATA%\Calypso\WebView2.</summary>
    static string DataDir() => Os.Linux ? Path.Combine(Environment.GetEnvironmentVariable("XDG_CACHE_HOME") is { Length: > 0 } c ? c : Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".cache"), "calypso", "window") :
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Calypso", "WebView2");

    static string SafeRoot() => Safe(() => Paths.Root);
    static string Safe(Func<string?> f)
    {
        try { return f() ?? "(none)"; } catch (Exception e) { return "(" + e.Message + ")"; }
    }
}

/// <summary>Calypso.exe is a windowed program (no console of its own). For --dry-run, --shot and --help it writes to where
/// it was started from: the pipe or file the caller redirected it to, else the console it was started in.</summary>
static class ConsoleOut
{
    public static void Attach()
    {
        try
        {
            bool outOk = Usable(GetStdHandle(-11)), errOk = Usable(GetStdHandle(-12));
            if (outOk && errOk) return;
            if (!AttachConsole(-1)) return;   // started from Explorer: nowhere to write (launcher.log has it all)
            var con = CreateFile("CONOUT$", 0x40000000 /* GENERIC_WRITE */, 2 /* FILE_SHARE_WRITE */, IntPtr.Zero, 3 /* OPEN_EXISTING */, 0, IntPtr.Zero);
            if (con.IsInvalid) return;
            var w = new StreamWriter(new FileStream(con, FileAccess.Write), new UTF8Encoding(false)) { AutoFlush = true };
            if (!outOk) Console.SetOut(w);
            if (!errOk) Console.SetError(w);
            w.WriteLine();   // (the shell's prompt is already on this line)
        }
        catch { }
    }

    static bool Usable(IntPtr h) => h != IntPtr.Zero && h != new IntPtr(-1) && GetFileType(h) is 1 or 2 or 3;

    [DllImport("kernel32")] static extern bool AttachConsole(int pid);
    [DllImport("kernel32")] static extern IntPtr GetStdHandle(int n);
    [DllImport("kernel32")] static extern uint GetFileType(IntPtr h);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern SafeFileHandle CreateFile(string name, uint access, uint share, IntPtr sa, uint disposition, uint flags, IntPtr template);
}
