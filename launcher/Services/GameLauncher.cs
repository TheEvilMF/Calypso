// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.ComponentModel;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace Calypso;

/// <summary>What Play did. Started = the game is running (Pid); Error = why not (also filled on a dry run when Play
/// would fail; null when the player stopped it himself). Env = the variables the launcher sets for the game (play.bat's, for
/// the same choices). Notice = something the player should know although the game started. Folder = the error is about
/// Calypso's own folder.</summary>
public sealed record LaunchResult(bool Started, int Pid, string? Error, Dictionary<string, string> Env, string? Notice = null, bool Folder = false);

/// <summary>
/// Starts the game the way play.bat does: the same environment variables for the same choices, the same folders,
/// runs\play as the working folder with out.txt / err.txt, the same program and argument, and afterwards the
/// Evil HD bake when Evil HD was on and the game saved textures the pack does not have yet. The game gets no
/// console window. Events are raised on a background thread: marshal to the UI thread before touching WebView2.
/// </summary>
public static class GameLauncher
{
    /// <summary>The variables play.bat clears ("set X=") unless a choice sets them, so a value the launcher itself
    /// inherited (a developer's console) never reaches the game. Removed from the inherited environment, then
    /// <see cref="BuildEnv"/>'s values are added.</summary>
    public static IReadOnlyList<string> ClearedVars { get; } = new[]
    {
        "TM_NO_MLAA", "LD_TM_GPUFX", "LD_ALLOW_TEARING", "LD_PRESENT_INTERVAL", "PS3_FULLSCREEN",
        "LD_SCALE", "LD_EVIL_HD", "LD_TEX_DUMP", "LD_HDR", "LD_FXAA",
        // Calypso's own choices: play.bat passes these on from the console it runs in, but Calypso decides them (its
        // "Off" / default must mean off and default even when one is set in the player's environment)
        "LD_SHARPEN", "LD_SHADOW_SCALE", "LD_FSR", "LD_DLSS", "TM_DLSS5", "LD_UPSCALER", "LD_UPSCALE_QUALITY", "LD_REFLEX", "TM_WIDE", "TM_FOV", "TM_DETAIL", "LD_FPS_LIMIT", "PS3_MONITOR", "LD_HDR_PAPER", "LD_HDR_PEAK", "TM_BORDERS", "TM_BALANCE", "TM_BALANCE_FILE", "TM_MODS", "TM_MODS_DIR", "TM_LAUNCHER",
        "LD_ANISO", "LD_TM_AO", "LD_TM_MBLUR", "LD_TM_SOFT", "LD_TM_GLOW", "LD_HDR_DARK", "LD_HDR_MIDDLE", "LD_HDR_HIGHLIGHTS", "LD_HDR_COLOR",
        "PS3_REFRESH", "PS3_REFRESH_KEPT", "PS3_WINDOW", "TM_PC_TOOL", "TM_UPDATES",
        "TM_HUD", "TM_PERF", "TM_PERF_CORNER", "TM_PERF_KEY",
        "PS3_NET_ONLINE", "PS3_NET_LAN", "PS3_NP_ONLINE_ID", "TM_NET_BOTS", "TM_DESIGNS_OF_OTHERS",
        // test switches the online server does not let in (twistedmetal/src/tm_files.cpp has the same list): one that is left over in his own environment is gone before it counts
        "TM_GAME_FILE", "TM_POKE32", "TM_NEWCARS_DIR", "TM_OTHERCARS_DIR", "TM_NEWCAR", "TM_NEWCAR_BOTS", "TM_SLAM_TEST", "TM_MINION_TEST", "TM_PHYS_DT", "TM_VBLANK_HZ", "TM_FLIP_HZ", "TM_THROTTLE", "TM_RATE",
        "TM_CRANE", "TM_TALON", "TM_MASH", "TM_AIM_ARC", "TM_NET_CHECK", "TM_FULL_CARS", "TM_HANG_CMD", "TM_TOOLS", "TM_TEST_ROOM", "TM_TEST_WATCH", "TM_FILES_TEST", "TM_CHEAT_TEST", "TM_WATCH", "TM_NAME_LIE", "TM_SKY", "TM_SKY_SOUND_LOG", "TM_SKY_SOUND_OUT", "TM_SKY_LIVE", "LD_EVIL_SHADERS", "PS3_NET_PC",
    };
    /// <summary>The same for every variable that begins like this.</summary>
    static readonly string[] clearedKinds = { "TM_JOIN_", "TM_DOOR", "TM_WATCH_", "TM_E18_", "TM_REPORT", "TM_CAGE", "TM_LOCK", "LD_WX_" };

    static readonly object gate = new();
    static bool starting, running, baking;
    static int runningPid;
    static bool runningHd;           // the running game has Evil HD on: the bake follows it

    /// <summary>A bake's progress: Phase "start" (evilhd.exe is reading the new textures), "upscale" (Real-ESRGAN: Done
    /// of Total pictures), "finish" (Done of Total packed; Done = -1 when unknown, e.g. a bake another program started).</summary>
    public sealed record BakeInfo(string Phase, int Done, int Total);

    /// <summary>The Evil HD bake's progress, about once a second while it runs. Background thread.</summary>
    public static event Action<BakeInfo>? BakeProgress;

    /// <summary>Before a start: how many of how many pictures of the mods are ready, about ten times a second. Any thread.</summary>
    public static event Action<int, int>? Preparing;

    /// <summary>The game started (its process id). Raised on the thread that called Launch.</summary>
    public static event Action<int>? Started;

    /// <summary>The game ended (its exit code). Background thread.</summary>
    public static event Action<int>? Exited;

    /// <summary>The Evil HD bake started after a game (the number of new textures waiting). Background thread.</summary>
    public static event Action<int>? BakeStarted;

    /// <summary>The Evil HD bake ended (evilhd.exe's exit code; -1 = it could not be run). Background thread.</summary>
    public static event Action<int>? BakeFinished;

    /// <summary>One line for the launcher's log (what was started, how it ended, problems). Any thread.</summary>
    public static event Action<string>? LogLine;

    /// <summary>The game this launcher started is still running.</summary>
    public static bool IsRunning { get { lock (gate) return running; } }

    /// <summary>The running game's process id (0 when none).</summary>
    public static int Pid { get { lock (gate) return runningPid; } }

    /// <summary>The game this launcher started runs with Evil HD on: the bake follows it when it closes (if this launcher
    /// is still open then).</summary>
    public static bool BakeFollows { get { lock (gate) return running && runningHd; } }

    /// <summary>The Evil HD bake after the last game is still running (Play waits for it, as play.bat did).</summary>
    public static bool IsBaking { get { lock (gate) return baking; } }

    static string? guest;
    /// <summary>A mod with a program of its own plays (ModProgram.cs): until it has ended nothing of ours starts. Its name, or null: it has ended. The answer: why it cannot start now.</summary>
    public static string? Guest(string? name)
    {
        if (name != null && (PlayerSetup.Running ? "The setup is running. Stop it first." : Busy()) is { } busy) return busy;
        lock (gate) { if (name != null && (closed ? Updating : starting || running ? AlreadyRuns : baking ? StillMaking : guest != null ? guest + Runs_ : null) is { } why) return why; guest = name; return null; }
    }
    public static bool HasGuest { get { lock (gate) return guest != null; } }
    const string Runs_ = " runs. Close it first.";

    static volatile bool closed;
    /// <summary>For an update (Updater.cs): true = no game, no bake and no setup runs or is about to, and from now on none starts.</summary>
    public static bool Close()
    {
        lock (gate) { if (starting || running || baking || guest != null) return false; closed = true; }
        if (!PlayerSetup.Running && FindRunning() is (0, 0)) return true;
        Open(); return false;
    }
    public static void Open() { lock (gate) closed = false; }
    public static bool Closed => closed;

    // -------------------------------------------------------------------------------------------------------------
    // the environment

    /// <summary>
    /// The variables play.bat sets for the same choices, in play.bat's order, plus the launcher-only ones
    /// (README.md). Variables play.bat clears are simply absent (see <see cref="ClearedVars"/>).
    /// </summary>
    public static Dictionary<string, string> BuildEnv(Settings s)
    {
        ArgumentNullException.ThrowIfNull(s);
        var root = Paths.Root;
        var exe = Paths.GameExeFor(s.Build);
        var inv = CultureInfo.InvariantCulture;

        var env = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        // play.bat's own batch variables are environment variables too, so the game inherits them
        env["ROOT"] = root.EndsWith(Os.Slash) ? root : root + Os.Slash;               // %~dp0
        env["EXE"] = exe;
        env["TM_NO_MLAA"] = "1"; env["LD_TM_GPUFX"] = "1";                 // blur, glow and color on the graphics card, always: on the processor, as the PS3 did it, an older PC fell to 10 fps
        if (s.Present == "vrr") env["LD_ALLOW_TEARING"] = "1";
        if (s.Present == "vsync") env["LD_PRESENT_INTERVAL"] = "1";
        if (s.Present == "half") env["LD_PRESENT_INTERVAL"] = "2";
        if (s.Fullscreen) env["PS3_FULLSCREEN"] = "1";                       // "window" clears it
        env["LD_SCALE"] = s.Scale.ToString("0.##", inv);                      // 0.5x..6x (always chosen here)
        if (s.EvilHd) env["LD_EVIL_HD"] = Paths.EvilHdPack;                   // "hd"
        if (s.Sharpen > 0) env["LD_SHARPEN"] = s.Sharpen.ToString("0.###", inv);   // "sharp" (0.5) / set LD_SHARPEN=x
        if (s.Shadows > 1) env["LD_SHADOW_SCALE"] = s.Shadows.ToString(inv);
        if (s.Hdr != "off") env["LD_HDR"] = s.Hdr;                            // "hdr" = hdr10
        if (s.EvilHd) env["LD_TEX_DUMP"] = Paths.EvilHdNew;
        if (s.Aa == "fxaa") env["LD_FXAA"] = "1"; else if (s.Aa == "auto") env["LD_FXAA"] = "2";      // 2: the game decides by the picture's and the window's size
        if (s.Dlss && !Os.Linux) env["LD_DLSS"] = "1";                        // where it cannot run, the lines below count as if it were off
        if (s.Dlss5 && s.Dlss && !Os.Linux && Wrapper.Gone() is not [Wrapper.AddOn]) env["TM_DLSS5"] = "1";             // DLSS 5: the game loads wrapper\ReShade64.dll (Wrapper.cs)
        if (s.Upscaler == "fsr1") env["LD_FSR"] = "1";
        else if (s.Upscaler != "off") { env["LD_UPSCALER"] = s.Upscaler; env["LD_UPSCALE_QUALITY"] = s.UpscaleQuality; }
        if (s.Wide != "off") env["TM_WIDE"] = s.Wide;
        if (s.FarDetail) env["TM_DETAIL"] = "1";
        if (s.Fov != 100) env["TM_FOV"] = s.Fov.ToString(inv);
        if (s.Reflex != "off") env["LD_REFLEX"] = s.Reflex == "boost" ? "2" : "1";
        env["LD_SUBMIT_DRAWS"] = "128";
        env["PS3_VFS_ROOT"] = Paths.VfsRootFor(s.Build);                    // 1.06: game\disc106
        env["PS3_GAMEDATA_ROOT"] = Paths.SavesDir;
        env["RSX_LIVE_DRAW"] = "1";
        env["RSX_SHADER_CACHE_DIR"] = Paths.ShaderCacheDir;
        env["TM_JQ_WORKERS"] = "6";
        env["TM_JQ_EXTRA"] = "10";
        env["TM_JQ_KEEP_BASE_FREE"] = "0";
        env["SPU_MFC_LOOKUP_CACHE"] = "1";
        env["GCM_SEMA_ACQUIRE"] = "2";
        env["GCM_SEMA_ACQUIRE_OFFS"] = "420";
        env["GCM_SEMA_ACQUIRE_MS"] = "5000";
        env["GCM_SEMA_ACQUIRE_GIVEUP"] = "1";
        env["GCM_BLIT_WAIT_MS"] = "0";
        env["GCM_PRESENT_EACH_FLIP"] = "1";
        env["PS3_VERBOSE"] = "0";
        env["PAD_CONFIG"] = Paths.InputConfig;
        if (s.Language != "auto") env["PS3_LANG"] = s.Language;              // else Windows' own, or what the player has set

        // Launcher-only choices. play.bat has no word for these, but passes them on when they are set before it
        // runs (it does not clear them), so each equals "set X=... & play.bat".
        if (s.MonitorName.Length > 0) env["PS3_MONITOR"] = s.MonitorName; else if (s.Monitor > 0) env["PS3_MONITOR"] = s.Monitor.ToString(inv);
        if (s.Refresh > 0) env["PS3_REFRESH"] = s.Refresh.ToString(inv);
        if (s.Refresh > 0 && s.RefreshKept.Length > 0) env["PS3_REFRESH_KEPT"] = s.RefreshKept;
        if (s.WindowSize != "auto") env["PS3_WINDOW"] = s.WindowSize;
        if (File.Exists(Paths.PcTool)) env["TM_PC_TOOL"] = Paths.PcTool;      // the game starts it as the guard of a refresh rate
        if (s.FpsLimit >= 10) env["LD_FPS_LIMIT"] = s.FpsLimit.ToString(inv); else if (s.FpsLimit < 0) env["LD_FPS_LIMIT"] = "screen";
        if (s.Hdr != "off" && s.HdrPaper != 200) env["LD_HDR_PAPER"] = s.HdrPaper.ToString(inv);
        if (s.Hdr != "off" && s.HdrPeak is not (0 or 600)) env["LD_HDR_PEAK"] = s.HdrPeak.ToString(inv);
        if (s.Hdr != "off" && s.HdrDark != 0) env["LD_HDR_DARK"] = s.HdrDark.ToString(inv);
        if (s.Hdr != "off" && s.HdrMiddle != "auto") env["LD_HDR_MIDDLE"] = s.HdrMiddle;
        if (s.Hdr != "off" && s.HdrHighlights != 100) env["LD_HDR_HIGHLIGHTS"] = s.HdrHighlights.ToString(inv);
        if (s.Hdr != "off" && s.HdrColor != 100) env["LD_HDR_COLOR"] = s.HdrColor.ToString(inv);
        if (s.Aniso != 16) env["LD_ANISO"] = s.Aniso.ToString(inv);
        if (!s.Ao) env["LD_TM_AO"] = "0";
        if (!s.MotionBlur) env["LD_TM_MBLUR"] = "0";
        if (!s.DistanceBlur) env["LD_TM_SOFT"] = "0";
        if (s.Glow != 100) env["LD_TM_GLOW"] = s.Glow.ToString(inv);
        if (s.HudSize != 100 || s.HudSides != 0 || s.HudTopBottom != 0) env["TM_HUD"] = string.Create(inv, $"{s.HudSize},{s.HudSides},{s.HudTopBottom}");
        if (s.PerfDisplay != "off") env["TM_PERF"] = s.PerfDisplay;
        if (s.PerfPlace != "top right") env["TM_PERF_CORNER"] = s.PerfPlace;
        if (s.PerfKey != "F10") env["TM_PERF_KEY"] = s.PerfKey;
        if (s.Borders) env["TM_BORDERS"] = "1";
        // which of the title's tuning numbers are played (docs/tus/TUS_PLAN.md; twistedmetal/src/tm_balance.cpp); not set: as on the console
        if (s.Balance != "console") env["TM_BALANCE"] = s.Balance;
        Mods.AddTo(env);                                                      // TM_MODS, TM_MODS_DIR: the mods that are on
        if (!Os.Linux && Environment.ProcessPath is { } me) env["TM_LAUNCHER"] = me;      // the game's page MODS starts it as its hand when no launcher is open (ModsHand.cs; on Linux one always is)
        // online play: the title's LAN mode over the players' network (server\, ps3recomp\libs\network\np_vlan.h)
        if (s.PlayerName.Length > 0) env["PS3_NP_ONLINE_ID"] = s.PlayerName;
        var server = s.OnlineServer.Length > 0 ? s.OnlineServer : Paths.OnlineServer;
        if (Updater.On) env["TM_UPDATES"] = "1";                              // "too old for online play": then the game says that Calypso updates itself
        if (s.Online) { env["PS3_NET_ONLINE"] = "1"; env["PS3_NET_LAN"] = server.Length > 0 ? server : "none"; }      // none: the game's online pages open and say that there is no server yet
        if (s.DesignsOfOthers == "none") env["TM_DESIGNS_OF_OTHERS"] = "none";
        return env;
    }

    // -------------------------------------------------------------------------------------------------------------
    // Play

    /// <summary>
    /// Starts the game (dryRun: only works out what would be started; nothing is created or run). Refused while the
    /// game this launcher started is running, while the Evil HD bake after the last game runs, when the game files or
    /// the game build are missing, and when a folder the game writes to cannot be written. `stop` ends it while the
    /// mods are prepared.
    /// </summary>
    /// <param name="careful">this one start with the smallest demands (StartTrouble.Careful)</param>
    public static LaunchResult Launch(Settings s, bool dryRun, CancellationToken stop = default, bool careful = false)
    {
        ArgumentNullException.ThrowIfNull(s);
        Dictionary<string, string> Env() { var e = BuildEnv(s); if (careful) StartTrouble.Careful(e); return e; }
        var env = Env();
        if (dryRun) return new LaunchResult(false, 0, Problem(env["EXE"], s.Build) ?? Busy(), env);
        EvilHdMaker.Hold();                            // the graphics card is the game's (EvilHdMaker.cs)
        lock (gate)
        {
            var why = starting ? "Twisted Metal is already starting." : WhyNot(env["EXE"], s.Build);
            if (why != null) return new LaunchResult(false, runningPid, why, env);
            starting = true;
        }

        int pid;
        IntPtr process;
        Dictionary<string, string> childEnv;
        try
        {
            if (CannotWrite() is { } which) return new LaunchResult(false, 0, which, env, Folder: true);
            if (env.ContainsKey("LD_EVIL_HD")) Directory.CreateDirectory(Paths.EvilHdNew);
            // the mods' pictures: with many of them this takes a while, so the lock is free meanwhile
            if (!careful) Mods.Prepare(PrepareStep(), stop);
            env = Env();                               // (with what was changed meanwhile)
#if LINUX
            WindowsPart(stop);
#endif
            EvilHdMaker.Hold();
            if (env.ContainsKey("TM_DLSS5")) { Wrapper.Lay(); if (Wrapper.Idle) { env.Remove("TM_DLSS5"); Log.Write("wrapper: " + Wrapper.AddOn + " is gone, the game starts without DLSS 5"); } }      // (what else does not go: the game says so and starts without it)
            var exe = env["EXE"];
            lock (gate)
            {
                if (WhyNot(exe, s.Build) is { } why) return new LaunchResult(false, runningPid, why, env);
                childEnv = ChildEnvironment(env);
                // "%EXE%" "%ROOT%twistedmetal\input\EBOOT.ELF" > out.txt 2> err.txt, in runs\play
                pid = Spawn(exe, new[] { exe, Paths.EbootFor(s.Build) }, Paths.RunDir, childEnv, Paths.OutLog, Paths.ErrLog, out process);
                running = true;
                runningPid = pid;
                runningHd = env.ContainsKey("LD_EVIL_HD"); endedByHim = false; lastEnv = env;
            }
            Note("play: started " + exe + " (pid " + pid.ToString(CultureInfo.InvariantCulture) + ")" + (careful ? ", the careful way" : ""));
        }
        catch (OperationCanceledException)
        {
            Note("play: stopped by the player while the mods were prepared");
            return new LaunchResult(false, 0, null, env);
        }
        catch (Exception e)
        {
            Note("play: " + e.Message);
            return new LaunchResult(false, 0, Os.Name + " did not start the game: " + e.Message, env);
        }
        finally { lock (gate) starting = false; }
        Raise(Started, pid);
        StartTrouble.Follow(pid);
        Watch(process, env.ContainsKey("LD_EVIL_HD"), childEnv, careful);
        return new LaunchResult(true, pid, null, env, LittleRoom());
    }

#if LINUX
    /// <summary>Wine's folder is made before the first start (and anew for another Wine): the page says so every few seconds, it waits for an answer meanwhile.</summary>
    static void WindowsPart(CancellationToken stop)
    {
        if (Wine.Whole) return;
        using var tell = new System.Threading.Timer(_ => StartTrouble.Tell("windows"), null, 0, 5000); Wine.Ready(); stop.ThrowIfCancellationRequested();
    }
#endif

    /// <summary>The game that has just ended asked for a new start: its mods are different (ModsHand.cs). Evil HD's new textures wait for the next time.</summary>
    public static bool Again { get; private set; }
    /// <summary>Or it made room for a mod that brings its own program: its number, else 0.</summary>
    public static (int Mod, string What) NextMod { get; private set; }

    static volatile bool endedByHim; static Dictionary<string, string>? lastEnv;
    /// <summary>His name in the game at the last start.</summary>
    public static string? PlayedAs => lastEnv is { } e && e.TryGetValue("PS3_NP_ONLINE_ID", out var v) ? v : null;
    /// <summary>He does not want to wait any longer for a game that shows no window: it goes at once, with what it has started. False: none of ours runs.</summary>
    public static bool End()
    {
        int pid; lock (gate) { if (!running) return false; pid = runningPid; endedByHim = true; }
        Note("play: ended by the player, it showed no window");
        try { using var p = System.Diagnostics.Process.GetProcessById(pid); p.Kill(true); return true; }
        catch (Exception e) when (e is ArgumentException or InvalidOperationException or System.ComponentModel.Win32Exception or AggregateException) { Note("play: " + e.Message); return false; }
    }

    /// <summary>For the report: what the last start was told that may matter to a graphics card. No names, no folders.</summary>
    public static string Choices()
    {
        if (lastEnv is not { } env) return "no start yet"; var o = new List<string>();
        foreach (var k in new[] { "PS3_FULLSCREEN", "PS3_WINDOW", "PS3_REFRESH", "LD_SCALE", "LD_ALLOW_TEARING", "LD_PRESENT_INTERVAL", "LD_FPS_LIMIT", "LD_HDR", "LD_DLSS", "TM_DLSS5", "LD_UPSCALER", "LD_FSR", "LD_SHADOW_SCALE", "LD_REFLEX", "TM_WIDE", "LD_CAREFUL", "TM_START_SCREEN" }) if (env.TryGetValue(k, out var v)) o.Add(k + "=" + v);
        if (env.ContainsKey("LD_EVIL_HD")) o.Add("Evil HD"); if (env.ContainsKey("TM_MODS")) o.Add("mods"); return string.Join(", ", o);
    }

    const string Updating = "One moment: Calypso is being updated.", AlreadyRuns = "Twisted Metal is already running. Close it first.", StillMaking = "Evil HD is still making new textures. Play when it is done.";

    /// <summary>Why the game cannot start now (null: it can). Under the lock.</summary>
    static string? WhyNot(string exe, string? build) => closed ? Updating : running ? AlreadyRuns : guest != null ? guest + Runs_ : baking ? StillMaking : Problem(exe, build) ?? Busy();

    static string? Problem(string exe, string? build)
    {
        var missing = Paths.DiscRoot == null ? "the disc" : !File.Exists(exe) ? exe : !File.Exists(Paths.EbootFor(build)) ? Paths.EbootFor(build) : null;
        if (missing == null && Paths.Player && !PlayerSetup.Done) missing = "the game's code (setup)";
        if (missing == null) return null;
        Note("play: " + missing + " is missing");
        return "Calypso is not set up yet. Open Setup.";
    }

    /// <summary>Why Play must wait for a program this launcher did not start (play.bat, or a Calypso closed while one ran; null
    /// when none runs): two games would share the saves and the shader cache, and a game during a bake could read a
    /// half-written texture.</summary>
    static string? Busy()
    {
        var (game, bake) = FindRunning();
        return game != 0 ? AlreadyRuns : bake != 0 ? StillMaking : null;
    }

    /// <summary>The folders the game writes to are made and tried out: a game that cannot write there loses its saves without a
    /// word. Null, or which one it is and why.</summary>
    static string? CannotWrite()
    {
        foreach (var dir in new[] { Paths.SavesDir, Paths.ShaderCacheDir, Paths.RunDir })
        {
            try
            {
                Directory.CreateDirectory(dir);
                var f = Path.Combine(dir, "calypso.tmp");
                File.WriteAllBytes(f, new byte[4096]);
                File.Delete(f);
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException)
            {
                Note("play: " + dir + ": " + e.Message);
                return "Calypso cannot write to its folder \u201c" + Path.GetRelativePath(Paths.Root, dir) + "\u201d: " +
                       (e is UnauthorizedAccessException ? "it is write-protected." : Os.FullDisc(e) ? "the drive is full." : e.Message);
            }
        }
        return null;
    }

    /// <summary>Less than 500 MB free where Calypso is: the game starts, but the player should know. (CALYPSO_FREE_MB: a made-up number, for tests.)</summary>
    static string? LittleRoom()
    {
        try
        {
            var mb = long.TryParse(Environment.GetEnvironmentVariable("CALYPSO_FREE_MB"), NumberStyles.None, CultureInfo.InvariantCulture, out var made) ? made : Os.Drive(Paths.Root).AvailableFreeSpace >> 20;
            return mb >= 500 ? null : Os.DriveName(Paths.Root) + " has only " + mb.ToString(CultureInfo.InvariantCulture) + " MB left. When it is full, the game cannot save.";
        }
        catch (Exception) { return null; }             // (a network folder: nobody knows)
    }

    /// <summary>Tells <see cref="Preparing"/>, not more often than the page can draw it and never backwards.</summary>
    static Action<int, int> PrepareStep()
    {
        var one = new object(); long last = -1000; var shown = -1;
        return (done, all) =>
        {
            lock (one)
            {
                if (done <= shown || (done < all && Environment.TickCount64 - last < 100)) return;
                shown = done; last = Environment.TickCount64;
                Preparing?.Invoke(done, all);
            }
        };
    }

    /// <summary>A game (either build in this project folder) and an Evil HD bake (this project's evilhd.exe) running on this
    /// PC, whoever started them: their process ids, 0 = none. A program of that name whose path cannot be read counts
    /// (the safe side); the old launcher (Root\TwistedMetal.exe) does not.</summary>
    public static (int GamePid, int BakePid) FindRunning()
    {
        int game = 0, bake = 0;
        try
        {
            game = FindProcess("twistedmetal", new[] { Paths.RustExe, Paths.RefExe });
            bake = EvilHdMaker.Running ? 0 : FindProcess("evilhd", new[] { Paths.EvilHdTool });      // (what works in the background holds nobody up)
        }
        catch (Exception e) { Note("process list: " + e.Message); }
        return (game, bake);
    }

    /// <summary>evilhd.exe or its upscaler runs, whoever started it.</summary>
    public static bool BakeToolRuns() => FindProcess("evilhd", new[] { Paths.EvilHdTool }) != 0 || FindProcess(Path.GetFileNameWithoutExtension(Paths.EsrganExe), new[] { Paths.EsrganExe }) != 0;

    /// <summary>The last net when they outlive the script that started them.</summary>
    public static void EndBakeTools()
    {
        foreach (var (name, exe) in new[] { ("evilhd", Paths.EvilHdTool), (Path.GetFileNameWithoutExtension(Paths.EsrganExe), Paths.EsrganExe) })
            for (int i = 0; i < 8 && FindProcess(name, new[] { exe }) is var pid and not 0; i++)
                try { using var p = System.Diagnostics.Process.GetProcessById(pid); p.Kill(); p.WaitForExit(500); Note("Evil HD: " + name + " was still there"); } catch (Exception) { }
    }

    static int FindProcess(string name, string[] exes)
    {
#if LINUX
        return Wine.Find(exes);
#else
        System.Diagnostics.Process[] list;
        try { list = System.Diagnostics.Process.GetProcessesByName(name); }
        catch (Exception) { return 0; }
        int found = 0;
        foreach (var p in list)
        {
            using (p)
            {
                if (found != 0) continue;
                try
                {
                    var path = ImagePath(p.Id);
                    if (path == null)
                    {
                        if (string.Equals(p.ProcessName, name, StringComparison.Ordinal)) found = p.Id;   // unreadable: count it
                        continue;
                    }
                    foreach (var exe in exes)
                        if (string.Equals(Path.GetFullPath(exe), path, StringComparison.OrdinalIgnoreCase)) { found = p.Id; break; }
                }
                catch (Exception) { }
            }
        }
        return found;
#endif
    }

    /// <summary>A process's program file (QueryFullProcessImageName: works for other users' and elevated processes too).</summary>
    internal static string? ImagePath(int pid)
    {
#if LINUX
        return Wine.ImageOf(pid);
#else
        var h = Win32.OpenProcess(Win32.PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
        if (h == IntPtr.Zero) return null;
        try
        {
            var sb = new StringBuilder(1024);
            int n = sb.Capacity;
            return Win32.QueryFullProcessImageName(h, 0, sb, ref n) ? sb.ToString(0, n) : null;
        }
        finally { Win32.CloseHandle(h); }
#endif
    }

    /// <summary>The game this launcher started, or one started elsewhere, is running (its process id; 0 = none).</summary>
    public static int RunningGamePid()
    {
        lock (gate) if (running) return runningPid;
        return FindRunning().GamePid;
    }

    /// <summary>Starts the Evil HD bake now (the Evil HD page's "Make them now"; also what a Calypso closed during a game
    /// left waiting). Null = started; otherwise why not. Background thread; BakeStarted / BakeProgress / BakeFinished
    /// follow as after a game.</summary>
    public static string? BakeNow(Settings s)
    {
        ArgumentNullException.ThrowIfNull(s);
        int waiting = CountFiles(Paths.EvilHdNew, "*.dds");
        if (waiting == 0) return "No new textures are waiting.";
        if (!File.Exists(Paths.EvilHdTool)) return "New textures cannot be made: a part of Calypso is missing. " + (Paths.Player ? "Unzip it again over this folder." : "Run the setup again.");
        Dictionary<string, string> childEnv;
        lock (gate)
        {
            var (game, bake) = FindRunning();
            if (running || game != 0) return "Close the game first. The new textures are made then.";
            if (closed) return Updating; if (guest != null) return guest + Runs_;
            if (baking || bake != 0 || EvilHdMaker.Running) return "Evil HD is already making them.";
            childEnv = ChildEnvironment(BuildEnv(s));
            baking = true;
        }
        var t = new Thread(() => Bake(childEnv)) { IsBackground = true, Name = "Calypso Evil HD bake" };
        t.Start();
        return null;
    }

    /// <summary>How far the running bake is (null when none runs). Read from what evilhd.exe leaves behind: its log
    /// (runs\play\evilhd.txt): the last "evilhd: at 12 of 34", in textures. Counting Real-ESRGAN's pictures said "finishing" for a
    /// long time, and for ever when an earlier Calypso had begun it: a normal map is two pictures, and it was all made in one go.</summary>
    public static BakeInfo? BakeProgressNow()
    {
        bool ours; lock (gate) ours = baking;
        if (!ours && FindRunning().BakePid == 0) return null;
        int toMake = -1, at = 0;
        try
        {
            if (File.Exists(Paths.BakeLog))
            {
                using var f = new FileStream(Paths.BakeLog, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                using var r = new StreamReader(f);
                for (string? line; (line = r.ReadLine()) != null;)
                {
                    var m = System.Text.RegularExpressions.Regex.Match(line, @"^evilhd: at (\d+) of (\d+)");
                    if (m.Success) { at = int.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture); toMake = int.Parse(m.Groups[2].Value, CultureInfo.InvariantCulture); }
                }
            }
        }
        catch (Exception) { }
        if (toMake < 0) return new BakeInfo("start", 0, CountFiles(Paths.EvilHdNew, "*.dds"));
        return new BakeInfo(at < toMake ? "upscale" : "finish", Math.Min(at, toMake), toMake);
    }

    /// <summary>The launcher's own environment, minus what play.bat clears, plus <paramref name="env"/>.</summary>
    internal static Dictionary<string, string> ChildEnvironment(Dictionary<string, string> env)
    {
        var all = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (System.Collections.DictionaryEntry e in Environment.GetEnvironmentVariables())
            if (e.Key is string k && k.Length > 0 && e.Value is string v) all[k] = v;
        foreach (var k in ClearedVars) all.Remove(k);
        foreach (var k in all.Keys.Where(k => clearedKinds.Any(c => k.StartsWith(c, StringComparison.OrdinalIgnoreCase))).ToList()) all.Remove(k);
        foreach (var kv in env) all[kv.Key] = kv.Value;
        return all;
    }

    /// <summary>A screen that still runs at the rate of a game that is gone goes back to Windows' own (twistedmetal\src\tm_screens.h:
    /// the notes). The third net after the game itself and its guard; without such a note nothing happens.</summary>
    public static void ScreenBack()
    {
        try
        {
            var tool = Paths.PcTool;
            if (!File.Exists(tool)) return;
            var psi = Os.Program(tool); psi.ArgumentList.Add("back"); psi.UseShellExecute = false; psi.CreateNoWindow = true;
            System.Diagnostics.Process.Start(psi)?.Dispose();
        }
        catch (Exception e) { Note("calypso_pc.exe back: " + e.Message); }
    }

    /// <summary>Waits for the game on a background thread; then Exited, then the Evil HD bake when play.bat would run it.</summary>
    static void Watch(IntPtr process, bool evilHd, Dictionary<string, string> childEnv, bool careful)
    {
        var t = new Thread(() =>
        {
            try
            {
                int ofPid; lock (gate) ofPid = runningPid;
                var since = System.Diagnostics.Stopwatch.StartNew();
                int code = WaitExit(process);
                ScreenBack();
                KeyHelp.Restore();
                AddLine(Paths.ErrLog, EndLine(code, since.Elapsed));
                var trouble = StartTrouble.Why(code, since.Elapsed, careful, endedByHim, childEnv.ContainsKey("TM_MODS"));
                if (Crashed(code) || trouble != null || code == 1 && Stopped())
                {
                    KeepCrashLogs();
                    if (!Os.Linux && Crashed(code)) new Thread(() => AskWindows(ofPid)) { IsBackground = true, Name = "Calypso crash report" }.Start();
                }
                // play.bat: if defined LD_EVIL_HD if exist "%ROOT%evilhd\new\*.dds" -> evilhd.exe bake
                // (not while another evilhd.exe works on the same folders, e.g. one a closed Calypso left running: the
                // new textures then wait for the next bake)
                bool bake = evilHd && CountFiles(Paths.EvilHdNew, "*.dds") > 0 && !EvilHdMaker.TakesNew;
                Again = code == 0 && ModsHand.Again(); NextMod = code == 0 ? ModsHand.Next() : default; if (Again || NextMod.Mod != 0) bake = false;
                if (bake && FindRunning().BakePid != 0)
                {
                    Note("Evil HD: another evilhd.exe is running; the new textures wait in " + Paths.EvilHdNew);
                    bake = false;
                }
                lock (gate) { running = false; runningPid = 0; baking = bake; }
                Note("game ended (exit code " + code.ToString(CultureInfo.InvariantCulture) + ")");
                Raise(Exited, code);
                if (bake) Bake(childEnv);
            }
            catch (Exception e)
            {
                lock (gate) { running = false; runningPid = 0; baking = false; }
                Note("game watch: " + e.Message);
            }
        })
        { IsBackground = true, Name = "Calypso game watch" };
        t.Start();
    }

    /// <summary>0 = closed as it should, 1 = it stopped and has told the player why. Everything else is a crash.</summary>
    static bool Crashed(int code) => code is not (0 or 1);

    /// <summary>The game stopped itself with a sentence ("[stop] The graphics card stopped answering."): its logs are kept like those of a
    /// crash, or they are gone with the next start, and that is the first thing a player does.</summary>
    static bool Stopped()
    {
        try
        {
            using var f = new FileStream(Paths.OutLog, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
            f.Seek(-Math.Min(f.Length, 8192), SeekOrigin.End);
            return new StreamReader(f).ReadToEnd().Contains("[stop] ", StringComparison.Ordinal);
        }
        catch { return false; }
    }

    /// <summary>The last line of err.txt: how the game ended. A game that Windows stops hard (memory damage, a driver or a
    /// program stopping itself) cannot write a word about it any more; without this line its log just stops.</summary>
    static string EndLine(int code, TimeSpan played)
    {
        string what = unchecked((uint)code) switch
        {
            0 => "closed as it should",
            1 => "stopped with a message, or ended from outside",
            3 => "the game gave up (abort)",
            7 => "the game gave up (it says why above)",
            0xC0000005 => "crash: access violation",
            0xC00000FD => "crash: stack overflow",
            0xC0000374 => "crash: heap corruption",
            0xC0000409 => "crash: a part of the program stopped itself",
            0xC000001D => "crash: illegal instruction",
            0x40010004 or 0xC000013A => "ended from outside",
            0x887A0005 or 0x887A0006 or 0x887A0007 or 0x887A0020 => "crash: the graphics driver was reset",
            _ => "unexpected",
        };
        return string.Create(CultureInfo.InvariantCulture, $"[ended] exit code 0x{unchecked((uint)code):X8} ({what}) after {(int)played.TotalSeconds} s");
    }

    static void AddLine(string file, string line)
    {
        try
        {
            if (!File.Exists(file)) return;
            using var f = new FileStream(file, FileMode.Append, FileAccess.Write, FileShare.ReadWrite | FileShare.Delete);
            f.Write(System.Text.Encoding.UTF8.GetBytes("\r\n" + line + "\r\n"));
        }
        catch (Exception e) { Note("the game's log: " + e.Message); }
    }

    /// <summary>What Windows noted about the crash of this process, for the report: the module and the place in it. No paths.</summary>
    static void AskWindows(int pid)
    {
        try
        {
            for (int i = 0; i < 10; i++)
            {
                Thread.Sleep(1000);
                var psi = new System.Diagnostics.ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "wevtutil.exe")) { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true };
                foreach (var a in new[] { "qe", "Application", "/q:*[System[Provider[@Name='Application Error'] and TimeCreated[timediff(@SystemTime) <= 60000]]]", "/rd:true", "/c:8", "/f:xml", "/e:Events" }) psi.ArgumentList.Add(a);
                using var p = System.Diagnostics.Process.Start(psi)!;
                var xml = p.StandardOutput.ReadToEnd(); p.WaitForExit(3000);
                if (xml.Length == 0) continue;
                foreach (var ev in System.Xml.Linq.XDocument.Parse(xml).Root!.Elements())
                {
                    var d = ev.Descendants().Where(x => x.Name.LocalName == "Data").Select(x => x.Value).ToArray();      // name, version, stamp, module, version, stamp, code, offset, pid
                    if (d.Length < 9 || !long.TryParse(d[8].Replace("0x", "", StringComparison.OrdinalIgnoreCase), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out var of) || of != pid) continue;
                    var line = "[ended] Windows: module " + Path.GetFileName(d[3]) + " " + d[4] + ", code " + d[6] + ", offset " + d[7];
                    AddLine(Path.Combine(Paths.CrashDir, "err.txt"), line);
                    bool other; lock (gate) other = running;
                    if (!other) AddLine(Paths.ErrLog, line);
                    Note(line);
                    return;
                }
            }
        }
        catch (Exception e) { Note("the crash report: " + e.Message); }
    }

    static void KeepCrashLogs()
    {
        try
        {
            Directory.CreateDirectory(Paths.CrashDir);
            foreach (var log in new[] { Paths.OutLog, Paths.ErrLog })
                if (File.Exists(log)) File.Copy(log, Path.Combine(Paths.CrashDir, Path.GetFileName(log)), overwrite: true);
        }
        catch (Exception e) { Note("the crashed game's logs: " + e.Message); }
    }

    /// <summary>evilhd.exe bake "evilhd\new" "evilhd\pack" --esrgan "...realesrgan-ncnn-vulkan.exe" --clean 1, in runs\play
    /// with the game's environment, as play.bat runs it after the game. Its output goes to runs\play\evilhd.txt.</summary>
    static void Bake(Dictionary<string, string> childEnv)
    {
        int code = -1;
        try
        {
            int waiting = CountFiles(Paths.EvilHdNew, "*.dds");
            var tool = Paths.EvilHdTool;
            if (!File.Exists(tool))
            {
                Note("Evil HD: " + tool + " is missing; the new textures stay in " + Paths.EvilHdNew);
                return;
            }
            Directory.CreateDirectory(Paths.RunDir);
            int pid = Spawn(tool, BakeArgs(tool), Paths.RunDir, childEnv, Paths.BakeLog, Paths.BakeLog, out var process);
            Note("Evil HD: making the " + waiting.ToString(CultureInfo.InvariantCulture) + " textures this session showed for the first time (pid " +
                 pid.ToString(CultureInfo.InvariantCulture) + ")");
            Raise(BakeStarted, waiting);
            try
            {
                // its progress about once a second while it runs (the page's progress bar)
                while (Runs(process, 1000))
                {
                    var info = BakeProgressNow();
                    if (info != null) RaiseProgress(info);
                }
            }
            finally
            {
                code = WaitExit(process);   // (exited: returns at once; closes the handle)
            }
            Note("Evil HD: done (exit code " + code.ToString(CultureInfo.InvariantCulture) + ")");
            foreach (var l in Reasons()) Note("Evil HD: " + l);
        }
        catch (Exception e)
        {
            Note("Evil HD: " + e.Message);
        }
        finally
        {
            lock (gate) { baking = false; }
            Raise(BakeFinished, code);
        }
    }

    static void RaiseProgress(BakeInfo info)
    {
        var h = BakeProgress;
        if (h == null) return;
        foreach (var d in h.GetInvocationList())
        {
            try { ((Action<BakeInfo>)d)(info); }
            catch (Exception e) { Note("event handler failed: " + e.Message); }
        }
    }

    /// <summary>What evilhd.exe said about what it could not do, or not the usual way (at most 12 lines).</summary>
    static List<string> Reasons()
    {
        try { using var f = new FileStream(Paths.BakeLog, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete); return new StreamReader(f).ReadToEnd().Split('\n').Select(l => l.Trim()).Where(l => l.Length > 0 && !l.StartsWith("evilhd: at ", StringComparison.Ordinal) && !l.Contains(" to make, ") && !l.Contains("dumps cleared")).TakeLast(12).ToList(); }
        catch (Exception) { return new(); }
    }

    static string[] BakeArgs(string tool) => new[]
    {
        tool, "bake", Paths.EvilHdNew, Paths.EvilHdPack, "--esrgan", Paths.EsrganExe, "--clean", "1", "--part", "40",      // (what is made stays when it is ended in the middle)
    };

#if LINUX
    internal static bool Runs(IntPtr process, int ms) => Wine.Runs(process, ms);
    internal static int WaitExit(IntPtr process) => Wine.WaitExit(process);
#else
    internal static bool Runs(IntPtr process, int ms) => Win32.WaitForSingleObject(process, (uint)ms) == Win32.WAIT_TIMEOUT;
    internal static int WaitExit(IntPtr process)
    {
        try
        {
            Win32.WaitForSingleObject(process, Win32.INFINITE);
            return Win32.GetExitCodeProcess(process, out var c) ? unchecked((int)c) : -1;
        }
        finally
        {
            Win32.CloseHandle(process);
        }
    }
#endif

    // -------------------------------------------------------------------------------------------------------------
    // what --dry-run prints

    /// <summary>A readable account of what Play would do with these settings (for --dry-run): program, folder, logs,
    /// every variable, the cleared ones, the folders made, the after-game step and any problem.</summary>
    public static string Describe(Settings s)
    {
        var r = Launch(s, dryRun: true);
        var exe = r.Env["EXE"];
        var sb = new StringBuilder();
        sb.AppendLine("Calypso: what Play starts (play.bat, same choices)");
        sb.AppendLine("  root      " + Paths.Root);
        sb.AppendLine("  program   " + CommandLine(new[] { exe, Paths.EbootFor(s.Build) }));
        sb.AppendLine("  folder    " + Paths.RunDir + "   (output > out.txt, errors > err.txt)");
        sb.AppendLine("  folders   " + string.Join(", ", (s.EvilHd ? new[] { Paths.EvilHdNew } : Array.Empty<string>())
                                                     .Concat(new[] { Paths.SavesDir, Paths.ShaderCacheDir, Paths.RunDir })) + " (made when missing)");
        sb.AppendLine("  set:");
        foreach (var kv in r.Env) sb.AppendLine("    " + kv.Key + "=" + kv.Value);
        var cleared = ClearedVars.Where(k => !r.Env.ContainsKey(k)).ToArray();
        if (cleared.Length > 0) sb.AppendLine("  cleared:  " + string.Join(" ", cleared));
        sb.AppendLine("  after     " + (s.EvilHd
            ? "if " + Path.Combine(Paths.EvilHdNew, "*.dds") + " exist: " + CommandLine(BakeArgs(Paths.EvilHdTool)) + "  > " + Paths.BakeLog
            : "nothing (Evil HD is off)"));
        sb.AppendLine("  console   none (the game's output goes to the files above)");
        if (r.Error != null) sb.AppendLine("  PROBLEM   " + r.Error);
        return sb.ToString();
    }

    // -------------------------------------------------------------------------------------------------------------
    // things the pages show

    /// <summary>The Evil HD pack (textures made on this PC, their size) and the textures waiting to be made.</summary>
    public sealed record EvilHdInfo(bool PackFound, int PackTextures, long PackBytes, int Waiting)
    {
        /// <summary>tools\evilhd\evilhd.exe is there (it makes new textures).</summary>
        public bool ToolFound { get; init; }
        /// <summary>Real-ESRGAN (tools\realesrgan\realesrgan-ncnn-vulkan.exe) is there (evilhd.exe runs it).</summary>
        public bool EsrganFound { get; init; }
    }

    public static EvilHdInfo EvilHdStatus()
    {
        int n = 0;
        long bytes = 0;
        var pack = Paths.EvilHdPack;
        bool found = Directory.Exists(pack);
        if (found)
        {
            try
            {
                foreach (var f in new DirectoryInfo(pack).EnumerateFiles("*.dds"))
                {
                    n++;
                    bytes += f.Length;
                }
            }
            catch (Exception) { }
        }
        return new EvilHdInfo(found, n, bytes, CountFiles(Paths.EvilHdNew, "*.dds"))
        {
            ToolFound = File.Exists(Paths.EvilHdTool),
            EsrganFound = File.Exists(Paths.EsrganExe),
        };
    }

    /// <summary>A display as the game numbers them for PS3_MONITOR (the "monitor" setting): Index 1 = the first one
    /// Windows lists. Settings value 0 = the primary display.</summary>
    public sealed record Display(int Index, string Device, bool Primary, int X, int Y, int Width, int Height, int RefreshHz);

    /// <summary>The displays, in the order the game counts them (EnumDisplayMonitors).</summary>
    public static IReadOnlyList<Display> Displays()
    {
#if LINUX
        return Wine.Displays();
#else
        var list = new List<Display>();
        try
        {
            Win32.MonitorEnumProc proc = (hMonitor, hdc, rect, data) =>
            {
                var mi = new Win32.MONITORINFOEX { cbSize = Marshal.SizeOf<Win32.MONITORINFOEX>() };
                if (Win32.GetMonitorInfo(hMonitor, ref mi))
                {
                    int hz = 0;
                    var dm = new Win32.DEVMODE { dmSize = (short)Marshal.SizeOf<Win32.DEVMODE>() };
                    if (!string.IsNullOrEmpty(mi.szDevice) && Win32.EnumDisplaySettings(mi.szDevice, Win32.ENUM_CURRENT_SETTINGS, ref dm))
                        hz = dm.dmDisplayFrequency;
                    list.Add(new Display(list.Count + 1, mi.szDevice ?? "", (mi.dwFlags & Win32.MONITORINFOF_PRIMARY) != 0,
                        mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, hz));
                }
                else
                {
                    list.Add(new Display(list.Count + 1, "", false, 0, 0, 0, 0, 0));   // keeps the numbering in step with the game's
                }
                return true;
            };
            Win32.EnumDisplayMonitors(IntPtr.Zero, IntPtr.Zero, proc, IntPtr.Zero);
            GC.KeepAlive(proc);
        }
        catch (Exception e)
        {
            Note("displays: " + e.Message);
        }
        return list;
#endif
    }

    // -------------------------------------------------------------------------------------------------------------
    // starting a program with its output in files and no console window (CreateProcess, as cmd's "> file" does)

    internal static int Spawn(string exe, IReadOnlyList<string> argv, string workDir, Dictionary<string, string> env,
                     string stdoutPath, string stderrPath, out IntPtr process)
    {
#if LINUX
        return Wine.Spawn(exe, argv, workDir, env, stdoutPath, stderrPath, out process);
#else
        process = IntPtr.Zero;
        var sa = new Win32.SECURITY_ATTRIBUTES { nLength = Marshal.SizeOf<Win32.SECURITY_ATTRIBUTES>(), bInheritHandle = 1 };
        using var stdin = Win32.CreateFile("NUL", Win32.GENERIC_READ, Win32.FILE_SHARE_READ | Win32.FILE_SHARE_WRITE, ref sa,
                                           Win32.OPEN_EXISTING, 0, IntPtr.Zero);
        if (stdin.IsInvalid) throw Fail("could not open NUL");
        using var stdout = OpenOutput(stdoutPath, ref sa);
        bool oneFile = string.Equals(Path.GetFullPath(stdoutPath), Path.GetFullPath(stderrPath), StringComparison.OrdinalIgnoreCase);
        using var stderr = oneFile ? null : OpenOutput(stderrPath, ref sa);

        IntPtr hIn = stdin.DangerousGetHandle(), hOut = stdout.DangerousGetHandle();
        IntPtr hErr = stderr != null ? stderr.DangerousGetHandle() : hOut;
        var inherit = new List<IntPtr> { hIn, hOut };
        if (hErr != hOut) inherit.Add(hErr);

        IntPtr attrs = IntPtr.Zero, handleArray = IntPtr.Zero, envBlock = IntPtr.Zero, cmdLine = IntPtr.Zero;
        bool attrsReady = false;
        try
        {
            // Only these three handles go to the child, not whatever else in the launcher happens to be inheritable.
            IntPtr size = IntPtr.Zero;
            Win32.InitializeProcThreadAttributeList(IntPtr.Zero, 1, 0, ref size);
            if (size != IntPtr.Zero)
            {
                attrs = Marshal.AllocHGlobal(size);
                if (Win32.InitializeProcThreadAttributeList(attrs, 1, 0, ref size))
                {
                    attrsReady = true;
                    handleArray = Marshal.AllocHGlobal(IntPtr.Size * inherit.Count);
                    for (int i = 0; i < inherit.Count; i++) Marshal.WriteIntPtr(handleArray, i * IntPtr.Size, inherit[i]);
                    if (!Win32.UpdateProcThreadAttribute(attrs, 0, Win32.PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handleArray,
                                                         (IntPtr)(IntPtr.Size * inherit.Count), IntPtr.Zero, IntPtr.Zero))
                    {
                        Win32.DeleteProcThreadAttributeList(attrs);
                        attrsReady = false;   // plain inheritance instead
                    }
                }
            }

            var si = new Win32.STARTUPINFOEX();
            si.StartupInfo.cb = attrsReady ? Marshal.SizeOf<Win32.STARTUPINFOEX>() : Marshal.SizeOf<Win32.STARTUPINFO>();
            si.StartupInfo.dwFlags = Win32.STARTF_USESTDHANDLES;
            si.StartupInfo.hStdInput = hIn;
            si.StartupInfo.hStdOutput = hOut;
            si.StartupInfo.hStdError = hErr;
            si.lpAttributeList = attrsReady ? attrs : IntPtr.Zero;
            int flags = Win32.CREATE_NO_WINDOW | Win32.CREATE_UNICODE_ENVIRONMENT | (attrsReady ? Win32.EXTENDED_STARTUPINFO_PRESENT : 0);

            envBlock = Marshal.StringToHGlobalUni(EnvironmentBlock(env));
            cmdLine = Marshal.StringToHGlobalUni(CommandLine(argv));   // CreateProcessW may write to it: our own copy
            if (!Win32.CreateProcess(exe, cmdLine, IntPtr.Zero, IntPtr.Zero, true, flags, envBlock, workDir, ref si, out var pi))
                throw Fail("could not start " + exe);
            Win32.CloseHandle(pi.hThread);
            process = pi.hProcess;
            return pi.dwProcessId;
        }
        finally
        {
            if (attrsReady) Win32.DeleteProcThreadAttributeList(attrs);
            if (attrs != IntPtr.Zero) Marshal.FreeHGlobal(attrs);
            if (handleArray != IntPtr.Zero) Marshal.FreeHGlobal(handleArray);
            if (envBlock != IntPtr.Zero) Marshal.FreeHGlobal(envBlock);
            if (cmdLine != IntPtr.Zero) Marshal.FreeHGlobal(cmdLine);
        }
#endif
    }

    /// <summary>A new, empty output file (like cmd's "> file"), readable by others while the program writes it. Not
    /// shared for writing: while a game this launcher started still has its out.txt open, a second start cannot empty it.</summary>
    static SafeFileHandle OpenOutput(string path, ref Win32.SECURITY_ATTRIBUTES sa)
    {
        var h = Win32.CreateFile(path, Win32.GENERIC_WRITE, Win32.FILE_SHARE_READ | Win32.FILE_SHARE_DELETE,
                                 ref sa, Win32.CREATE_ALWAYS, Win32.FILE_ATTRIBUTE_NORMAL, IntPtr.Zero);
        if (h.IsInvalid)
        {
            var e = Fail("could not create " + path + " (is the game already running?)");
            h.Dispose();
            throw e;
        }
        return h;
    }

    static IOException Fail(string what)
    {
        int err = Marshal.GetLastPInvokeError();
        return new IOException(what + ": " + new Win32Exception(err).Message);
    }

    /// <summary>KEY=VALUE\0...\0\0, sorted by name as CreateProcess wants it.</summary>
    internal static string EnvironmentBlock(Dictionary<string, string> env)
    {
        var sb = new StringBuilder();
        foreach (var kv in env.OrderBy(e => e.Key, StringComparer.OrdinalIgnoreCase))
        {
            if (kv.Key.Length == 0 || kv.Key.IndexOf('=', 1) >= 0 || kv.Key.Contains('\0') || kv.Value.Contains('\0')) continue;
            sb.Append(kv.Key).Append('=').Append(kv.Value).Append('\0');
        }
        sb.Append('\0');
        return sb.ToString();
    }

    /// <summary>A command line the C runtime splits back into exactly <paramref name="argv"/>; the program is always quoted.</summary>
    static string CommandLine(IReadOnlyList<string> argv)
    {
        var sb = new StringBuilder();
        for (int i = 0; i < argv.Count; i++)
        {
            if (i > 0) sb.Append(' ');
            AppendArg(sb, argv[i], force: i == 0);
        }
        return sb.ToString();
    }

    static void AppendArg(StringBuilder sb, string a, bool force)
    {
        if (!force && a.Length > 0 && a.IndexOfAny(new[] { ' ', '\t', '\n', '\v', '"' }) < 0)
        {
            sb.Append(a);
            return;
        }
        sb.Append('"');
        int slashes = 0;
        foreach (var c in a)
        {
            if (c == '\\') { slashes++; continue; }
            if (c == '"') sb.Append('\\', slashes * 2 + 1);
            else sb.Append('\\', slashes);
            sb.Append(c);
            slashes = 0;
        }
        sb.Append('\\', slashes * 2);
        sb.Append('"');
    }

    static int CountFiles(string dir, string pattern)
    {
        try { return Directory.Exists(dir) ? Directory.EnumerateFiles(dir, pattern).Count() : 0; }
        catch (Exception) { return 0; }
    }

    static void Note(string line)
    {
        var h = LogLine;
        if (h == null) return;
        foreach (var d in h.GetInvocationList())
        {
            try { ((Action<string>)d)(line); } catch (Exception) { }
        }
    }

    static void Raise(Action<int>? ev, int value)
    {
        if (ev == null) return;
        foreach (var d in ev.GetInvocationList())
        {
            try { ((Action<int>)d)(value); }
            catch (Exception e) { Note("event handler failed: " + e.Message); }
        }
    }

    // -------------------------------------------------------------------------------------------------------------

    static class Win32
    {
        internal const int CREATE_UNICODE_ENVIRONMENT = 0x00000400;
        internal const int EXTENDED_STARTUPINFO_PRESENT = 0x00080000;
        internal const int CREATE_NO_WINDOW = 0x08000000;
        internal const int STARTF_USESTDHANDLES = 0x00000100;
        internal static readonly IntPtr PROC_THREAD_ATTRIBUTE_HANDLE_LIST = (IntPtr)0x00020002;
        internal const uint GENERIC_READ = 0x80000000;
        internal const uint GENERIC_WRITE = 0x40000000;
        internal const uint FILE_SHARE_READ = 1, FILE_SHARE_WRITE = 2, FILE_SHARE_DELETE = 4;
        internal const uint CREATE_ALWAYS = 2, OPEN_EXISTING = 3;
        internal const uint FILE_ATTRIBUTE_NORMAL = 0x80;
        internal const uint INFINITE = 0xFFFFFFFF;
        internal const uint WAIT_TIMEOUT = 0x102;
        internal const uint PROCESS_QUERY_LIMITED_INFORMATION = 0x1000;
        internal const int ENUM_CURRENT_SETTINGS = -1;
        internal const int MONITORINFOF_PRIMARY = 1;

        [StructLayout(LayoutKind.Sequential)]
        internal struct SECURITY_ATTRIBUTES
        {
            public int nLength;
            public IntPtr lpSecurityDescriptor;
            public int bInheritHandle;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct STARTUPINFO
        {
            public int cb;
            public IntPtr lpReserved, lpDesktop, lpTitle;
            public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute;
            public int dwFlags;
            public short wShowWindow, cbReserved2;
            public IntPtr lpReserved2;
            public IntPtr hStdInput, hStdOutput, hStdError;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct STARTUPINFOEX
        {
            public STARTUPINFO StartupInfo;
            public IntPtr lpAttributeList;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct PROCESS_INFORMATION
        {
            public IntPtr hProcess, hThread;
            public int dwProcessId, dwThreadId;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct RECT
        {
            public int left, top, right, bottom;
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        internal struct MONITORINFOEX
        {
            public int cbSize;
            public RECT rcMonitor, rcWork;
            public int dwFlags;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string? szDevice;
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        internal struct DEVMODE
        {
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string? dmDeviceName;
            public short dmSpecVersion, dmDriverVersion, dmSize, dmDriverExtra;
            public int dmFields;
            public int dmPositionX, dmPositionY, dmDisplayOrientation, dmDisplayFixedOutput;
            public short dmColor, dmDuplex, dmYResolution, dmTTOption, dmCollate;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string? dmFormName;
            public short dmLogPixels;
            public int dmBitsPerPel, dmPelsWidth, dmPelsHeight, dmDisplayFlags, dmDisplayFrequency;
            public int dmICMMethod, dmICMIntent, dmMediaType, dmDitherType, dmReserved1, dmReserved2, dmPanningWidth, dmPanningHeight;
        }

        internal delegate bool MonitorEnumProc(IntPtr hMonitor, IntPtr hdc, IntPtr lprcMonitor, IntPtr dwData);

        [DllImport("kernel32.dll", EntryPoint = "CreateProcessW", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool CreateProcess(string lpApplicationName, IntPtr lpCommandLine, IntPtr lpProcessAttributes,
            IntPtr lpThreadAttributes, [MarshalAs(UnmanagedType.Bool)] bool bInheritHandles, int dwCreationFlags,
            IntPtr lpEnvironment, string lpCurrentDirectory, ref STARTUPINFOEX lpStartupInfo, out PROCESS_INFORMATION lpProcessInformation);

        [DllImport("kernel32.dll", EntryPoint = "CreateFileW", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
        internal static extern SafeFileHandle CreateFile(string lpFileName, uint dwDesiredAccess, uint dwShareMode,
            ref SECURITY_ATTRIBUTES lpSecurityAttributes, uint dwCreationDisposition, uint dwFlagsAndAttributes, IntPtr hTemplateFile);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool InitializeProcThreadAttributeList(IntPtr lpAttributeList, int dwAttributeCount, int dwFlags, ref IntPtr lpSize);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool UpdateProcThreadAttribute(IntPtr lpAttributeList, uint dwFlags, IntPtr attribute, IntPtr lpValue,
            IntPtr cbSize, IntPtr lpPreviousValue, IntPtr lpReturnSize);

        [DllImport("kernel32.dll", ExactSpelling = true)]
        internal static extern void DeleteProcThreadAttributeList(IntPtr lpAttributeList);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        internal static extern uint WaitForSingleObject(IntPtr hHandle, uint dwMilliseconds);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool GetExitCodeProcess(IntPtr hProcess, out uint lpExitCode);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool CloseHandle(IntPtr hObject);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        internal static extern IntPtr OpenProcess(uint dwDesiredAccess, [MarshalAs(UnmanagedType.Bool)] bool bInheritHandle, int dwProcessId);

        [DllImport("kernel32.dll", EntryPoint = "QueryFullProcessImageNameW", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool QueryFullProcessImageName(IntPtr hProcess, int dwFlags, StringBuilder lpExeName, ref int lpdwSize);

        [DllImport("user32.dll", ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool EnumDisplayMonitors(IntPtr hdc, IntPtr lprcClip, MonitorEnumProc lpfnEnum, IntPtr dwData);

        [DllImport("user32.dll", EntryPoint = "GetMonitorInfoW", CharSet = CharSet.Unicode, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool GetMonitorInfo(IntPtr hMonitor, ref MONITORINFOEX lpmi);

        [DllImport("user32.dll", EntryPoint = "EnumDisplaySettingsW", CharSet = CharSet.Unicode, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool EnumDisplaySettings(string lpszDeviceName, int iModeNum, ref DEVMODE lpDevMode);
    }
}
