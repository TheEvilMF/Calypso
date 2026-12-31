// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>Evil HD on a player's PC: when his game is set up, its textures are redrawn in the background, from his own files (engine\evilhd\setup_evilhd.py says how, and what
/// it prints). It waits for nobody and nobody waits for it: PLAY ends it at once (<see cref="Hold"/>), and it goes on where it was after the game, after a new start of
/// Calypso, after a restart of the PC. He can pause and refuse it; what he chose stays in evilhd\make.txt. In our own folder (play.bat) tools\setup.ps1 makes the pack.</summary>
public static class EvilHdMaker
{
    const string Recipe = "3";                                   // as in setup_evilhd.py
    const long Room = 11L << 30, RoomBlock = 3L << 29;           // as there: while it is made; the pack itself is 8.4 GB
    const int CardMB = 3500;                                     // a card of 4 GB: with less the game has no use for the pack (2.0 to 2.4 GB in use with it)
    const int Wait = 30;                                         // seconds after the start and after the setup: he reads what comes, and the PC has come to rest

    static readonly object gate = new();
    static Process? proc;
    static Thread? thread;
    static string choice = "";                                   // "" = by itself, "yes" = he wants it whatever it takes, "pause", "no"
    static string phase = "", said = "";
    static int permille = -1, left = -1;
    static JsonObject? stop;
    static long holdUntil, since;
    static int cardMB = -1;                                      // -1: not asked yet, 0: nobody knows (then the upscaler itself is tried)
    static bool shared, quit, asked;

    static string Dir => Path.Combine(Paths.Root, "evilhd");
    static string ChoiceFile => Path.Combine(Dir, "make.txt");
    static string Script => Path.Combine(Path.GetDirectoryName(Paths.EvilHdTool)!, "setup_evilhd.py");
    static string Python => Path.Combine(Paths.Root, "engine", "kit", "python", "python.exe");
    static string LogFile => Path.Combine(Paths.Root, "logs", "evilhd_setup.txt");

    /// <summary>Something the page shows has changed; true = all of it is made. Any thread.</summary>
    public static event Action<bool>? Changed;

    /// <summary>All textures are made.</summary>
    public static bool Whole { get { try { return File.ReadAllText(Path.Combine(Paths.EvilHdPack, "recipe.txt")).Trim() == Recipe; } catch (Exception) { return false; } } }

    public static bool Running { get { lock (gate) return proc is { HasExited: false }; } }

    /// <summary>It makes the textures a game has shown, too (the bake after the game would hold PLAY).</summary>
    public static bool TakesNew => Paths.Player && !Whole && (WhyNot() is "" or "battery");

    /// <summary>With the window: from now on it works when it can.</summary>
    public static void Begin()
    {
        if (!Paths.Player || thread != null || Environment.GetEnvironmentVariable("CALYPSO_NO_EVILHD") == "1") return;
        try { choice = File.ReadAllText(ChoiceFile).Trim(); } catch (Exception) { }
        since = Environment.TickCount64;
        thread = new Thread(Watch) { IsBackground = true, Name = "Calypso Evil HD" }; thread.Start();
    }

    /// <summary>What calypso_pc.exe says about the graphics card (null: no answer).</summary>
    public static void Know(JsonObject? pc)
    {
        var card = pc?["card"] as JsonObject; int mb = 0; bool own = true;
        try { mb = (int?)card?["memory"] ?? 0; own = (bool?)card?["shared"] != true; } catch (Exception) { }
        if (int.TryParse(Environment.GetEnvironmentVariable("CALYPSO_CARD_MB"), out var made)) mb = made;      // tests
        lock (gate) { cardMB = mb; shared = !own; }
        Changed?.Invoke(false);
    }

    /// <summary>The window has closed. (If this program is killed instead, the script sees its input close.)</summary>
    public static void End() { quit = true; Kill(); }

    /// <summary>Before the game starts: the graphics card is free when this returns, and stays free until the game runs.</summary>
    public static void Hold()
    {
        lock (gate) holdUntil = Environment.TickCount64 + 15000;
        Kill();
    }

    /// <summary>go (also: whatever it takes) | pause | no</summary>
    public static void Tell(string word)
    {
        lock (gate)
        {
            bool much = phase == "slow" || Few || choice == "yes";
            choice = word == "go" ? (much ? "yes" : "") : word is "pause" or "no" ? word : choice;
            try { if (word == "no") { Directory.CreateDirectory(Dir); File.WriteAllText(AwayFile, ""); } else if (word == "go") File.Delete(AwayFile); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("Evil HD: " + e.Message); }
            stop = null; if (word == "go") { since = noRoomUntil = 0; if (phase == "slow") phase = ""; }
            try { Directory.CreateDirectory(Dir); File.WriteAllText(ChoiceFile, choice); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("Evil HD: " + e.Message); }
        }
        if (word != "go") Kill();
        Changed?.Invoke(false);
    }

    /// <summary>He does not want it: what is made so far goes (several GB), as soon as no game has it open; after a new start, too, while this file is there.</summary>
    static string AwayFile => Path.Combine(Dir, "away.txt");
    /// <summary>What it needed while it worked. refused: also the textures it has made for a pack that is not complete; one that was there before, and what is not ours, stays.</summary>
    static void Clear(bool refused)
    {
        try
        {
            var make = new DirectoryInfo(Path.Combine(Dir, "make")); var pack = new DirectoryInfo(Paths.EvilHdPack);
            if (refused && make.Exists && pack.Exists && !File.Exists(Path.Combine(pack.FullName, "recipe.txt")))
            {
                foreach (var f in pack.EnumerateFiles().Where(f => f.Extension.ToLowerInvariant() is ".dds" or ".tmp" || f.Name == "skip.txt")) if (f.LastWriteTimeUtc >= make.CreationTimeUtc) { f.Delete(); if (quit) return; }
                if (pack.LinkTarget == null && !pack.EnumerateFileSystemInfos().Any()) pack.Delete();
            }
            foreach (var d in new[] { "pack_new", "pack_old", "make" }) { var i = new DirectoryInfo(Path.Combine(Dir, d)); if (i.Exists) { Log.Write("Evil HD: clearing away " + d); i.Delete(i.LinkTarget == null); } }
            var links = new DirectoryInfo(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData), "Calypso"));                // evilhd.cpp, plain(): links only, never what is behind them
            if (!Os.Linux && links.Exists) foreach (var l in links.EnumerateDirectories("hd*")) if (l.LinkTarget is { } to && to.Replace("\\??\\", "").StartsWith(Dir + "\\", StringComparison.OrdinalIgnoreCase)) l.Delete();
            if (refused) File.Delete(AwayFile);
            lock (gate) { permille = -1; left = -1; } needsAt = -100000; Changed?.Invoke(false);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("Evil HD: clearing away: " + e.Message); Thread.Sleep(5000); }
    }
    static bool tidy;

    [StructLayout(LayoutKind.Sequential)] struct Power { public byte Line, Battery, Percent, Saver; public int Left, Full; }
    [DllImport("kernel32")] static extern bool GetSystemPowerStatus(out Power p);
    /// <summary>A notebook without its cable: an hour of full load would empty it.</summary>
    static bool OnBattery => Environment.GetEnvironmentVariable("CALYPSO_BATTERY") == "1" || Os.Linux && Os.OnBattery() || !Os.Linux && GetSystemPowerStatus(out var p) && p.Line == 0;

    static bool Few => cardMB >= 0 && (shared || cardMB is > 0 and < CardMB);

    /// <summary>Why it does not work now: "" = it does or will, else no | pause | stop | slow | card | battery | room.</summary>
    static string WhyNot()
    {
        lock (gate)
        {
            if (choice is "no" or "pause") return choice;
            if (stop != null) return "stop";
            if (phase == "slow" && choice != "yes") return "slow";
            if (Few && choice != "yes") return "card";
        }
        if (OnBattery) return "battery";
        return Running || (Free() >= Needs() && Environment.TickCount64 >= noRoomUntil) ? "" : "room";
    }

    static long Free()
    {
        try { return long.TryParse(Environment.GetEnvironmentVariable("CALYPSO_FREE_MB"), NumberStyles.None, CultureInfo.InvariantCulture, out var made) ? made << 20 : Os.Drive(Paths.Root).AvailableFreeSpace; }
        catch (Exception) { return long.MaxValue; }                         // a network folder: the script finds out
    }
    static long needs = Room, have, needsAt = -100000, noRoomUntil;
    /// <summary>What is still needed on the drive: all of it less what is made already (looked up every half a minute).</summary>
    static long Needs()
    {
        if (Environment.TickCount64 - needsAt < 30000) return needs;
        int done; lock (gate) done = permille;
        try { if (Directory.Exists(Paths.EvilHdPack)) have = new DirectoryInfo(Paths.EvilHdPack).EnumerateFiles("*.dds").Sum(f => f.Length); else have = 0; } catch (Exception) { }
        needsAt = Environment.TickCount64; return needs = Math.Max(RoomBlock, done > 0 ? Math.Min(Room - have, (long)(Room * (1 - done / 1000.0)) + RoomBlock) : Room - have);
    }

    static void Watch()
    {
        for (var was = ""; !quit; Thread.Sleep(1000))
        {
            try
            {
                if (Running) { if (GameLauncher.IsRunning || GameLauncher.HasGuest || GameLauncher.FindRunning().GamePid != 0) { Log.Write("Evil HD: a game runs, it waits"); Kill(); } else if (GameLauncher.Closed || OnBattery) { Log.Write("Evil HD: " + (GameLauncher.Closed ? "an update, it waits" : "on battery, it waits")); Kill(); Changed?.Invoke(false); } continue; }
                if (GameLauncher.Closed) continue;                                      // an update is being put in place
                if (File.Exists(AwayFile)) { if (!GameLauncher.IsRunning && !GameLauncher.HasGuest && !GameLauncher.IsBaking && GameLauncher.FindRunning() is (0, 0)) Clear(true); continue; }
                bool ready = PlayerSetup.Done && !PlayerSetup.Running;
                if (!ready) { if (since != 0) since = Environment.TickCount64; continue; }
                if (Whole) { if (!tidy && !GameLauncher.IsRunning && !GameLauncher.HasGuest && !GameLauncher.IsBaking && GameLauncher.FindRunning() is (0, 0)) { tidy = true; if (new[] { "make", "pack_new", "pack_old" }.Any(d => Directory.Exists(Path.Combine(Dir, d)))) Clear(false); } Thread.Sleep(4000); continue; }      // (ended in the middle of clearing up)
                var why = WhyNot(); if (why != was) { was = why; Changed?.Invoke(false); }
                lock (gate) if (why != "" || Environment.TickCount64 < holdUntil || Environment.TickCount64 - since < Wait * 1000 || (cardMB < 0 && Environment.TickCount64 - since < 60000)) continue;
                if (GameLauncher.IsRunning || GameLauncher.HasGuest || GameLauncher.IsBaking || GameLauncher.FindRunning() is not (0, 0)) continue;
                Start();
            }
            catch (Exception e) { Log.Write("Evil HD: " + e.Message); Thread.Sleep(10000); }
        }
    }

    static void Start()
    {
        if (!File.Exists(Python) || !File.Exists(Script)) { Stopped(7, "PARTS OF CALYPSO ARE MISSING", "Unzip Calypso again over this folder. Your game and your saves are safe."); return; }
        var psi = Os.Program(Python); psi.WorkingDirectory = Paths.Root; psi.UseShellExecute = false; psi.CreateNoWindow = psi.RedirectStandardInput = psi.RedirectStandardOutput = psi.RedirectStandardError = true;
        psi.StandardOutputEncoding = psi.StandardErrorEncoding = Encoding.UTF8; var p = new Process { StartInfo = psi };
        foreach (var a in new[] { "-I", "-X", "utf8", Script, "--home", Paths.Root, "--tool", Paths.EvilHdTool, "--esrgan", Paths.EsrganExe, "--talk" }) p.StartInfo.ArgumentList.Add(Os.Arg(a));
        lock (gate)
        {
            if (choice == "yes") p.StartInfo.ArgumentList.Add("--yes");
            if (cardMB > 0) { p.StartInfo.ArgumentList.Add("--card"); p.StartInfo.ArgumentList.Add(cardMB.ToString(CultureInfo.InvariantCulture)); }      // with less than 8 GB: 2x at most
            if (quit || Environment.TickCount64 < holdUntil || choice is "no" or "pause") return;
            Directory.CreateDirectory(Path.GetDirectoryName(LogFile)!);
            if (File.Exists(LogFile) && new FileInfo(LogFile).Length > 1 << 20) File.Delete(LogFile);
            phase = "start"; left = -1; asked = false;
            p.OutputDataReceived += (_, e) => Take(e.Data);
            p.ErrorDataReceived += (_, e) => Keep(e.Data);
            try { p.Start(); }
            catch (Exception e) { Log.Write("Evil HD: " + e.Message); stop = No(1, "EVIL HD COULD NOT START", Os.Linux ? "Wine did not start it. The log is logs/launcher.log." : "Windows did not let it start. A virus scanner may be in the way."); return; }
            p.BeginOutputReadLine(); p.BeginErrorReadLine(); proc = p;
        }
        Log.Write("Evil HD: at work, pid " + p.Id); Keep("---- " + DateTime.Now.ToString("s") + " Calypso " + Bridge.Version);
        Changed?.Invoke(false);
        new Thread(() => Ended(p)) { IsBackground = true, Name = "Calypso Evil HD end" }.Start();
    }

    static void Ended(Process p)
    {
        int code = -1; try { p.WaitForExit(); code = p.ExitCode; } catch (Exception) { }
        bool all = code == 0 && Whole;
        lock (gate)
        {
            if (proc == p) proc = null;
            if (code == 6) holdUntil = Environment.TickCount64 + 60000;                                          // another Calypso (somebody else who is logged on) makes it
            else if (!asked && !all && code != 5 && stop == null) stop = No(1, "EVIL HD STOPPED", "It ended without a word. Restart the PC and open Calypso again: it goes on from there.");
            if (stop != null && (string?)stop["code"] == "4") { stop = null; needsAt = -100000; noRoomUntil = Environment.TickCount64 + 60000; }          // no room: looked at again every minute, it goes on by itself
            if (all) { permille = 1000; left = 0; phase = ""; }
        }
        Log.Write("Evil HD: " + (all ? "all of it is made" : "ended, " + code));
        Changed?.Invoke(all);
    }

    static JsonObject No(int code, string head, string text) => new() { ["code"] = code.ToString(CultureInfo.InvariantCulture), ["head"] = head, ["text"] = text };
    static void Stopped(int code, string head, string text) { lock (gate) stop = No(code, head, text); Changed?.Invoke(false); }

    static readonly object logGate = new();
    static void Keep(string? line) { if (line == null) return; lock (logGate) try { File.AppendAllText(LogFile, line + "\n"); } catch (Exception) { } }

    static void Take(string? line)
    {
        if (string.IsNullOrWhiteSpace(line)) return;
        var w = line.Split(' ', 3);
        lock (gate)
        {
            switch (w[0])
            {
                case "scan": phase = "scan"; said = w.Length > 2 && int.TryParse(w[1], out var a) && int.TryParse(w[2], out var b) && b > 0 ? (100 * a / b).ToString(CultureInfo.InvariantCulture) : ""; break;
                case "make": phase = "make"; if (w.Length > 2 && int.TryParse(w[1], out var m) && int.TryParse(w[2], out var s)) { permille = m; left = s; } break;
                case "slow": phase = "slow"; if (w.Length > 1 && int.TryParse(w[1], out var l)) left = l; break;
                case "stop": var t = (w.Length > 2 ? w[2] : "EVIL HD STOPPED|").Split('|', 2); stop = No(int.TryParse(w[1], out var c) ? c : 1, t[0], t.Length > 1 ? t[1] : ""); Keep(line); break;
                default: Keep(line); return;
            }
        }
        Changed?.Invoke(false);
    }

    /// <summary>Ends it and all it started. Returns when nothing of it runs any more (0.1 s; at worst two seconds).</summary>
    static void Kill()
    {
        Process? p; lock (gate) { p = proc; asked = true; }
        if (p == null) return;
        try { p.StandardInput.Close(); } catch (Exception) { }                       // the script ends, its job object takes the rest along
        try { if (!p.WaitForExit(1000)) p.Kill(true); p.WaitForExit(1000); } catch (Exception) { }
        for (int i = 0; i < 20 && GameLauncher.BakeToolRuns(); i++) Thread.Sleep(50);
        GameLauncher.EndBakeTools();
        lock (gate) if (proc == p) proc = null;
    }

    /// <summary>For the page: {state, percent, left (seconds, -1: not known), reading (percent), needs, free (bytes), drive, card (MB), shared, head, text}. Null in our own folder.
    /// state: whole | work | next | game | no | pause | stop | slow | card | battery | room | setup.</summary>
    public static JsonObject? Status()
    {
        if (!Paths.Player || thread == null) return null;
        var why = Whole ? "whole" : !PlayerSetup.Done ? "setup" : WhyNot(); var needs = Needs(); var free = Free();
        if (why == "") why = Running ? "work" : GameLauncher.IsRunning ? "game" : "next";
        lock (gate)
            return new JsonObject
            {
                ["state"] = why, ["percent"] = permille < 0 ? (int)Math.Min(99, have * 100 / (6600L << 20)) : permille / 10, ["left"] = left, ["reading"] = phase == "scan" ? said : "", ["needs"] = needs, ["free"] = free == long.MaxValue ? -1 : free,
                ["drive"] = Os.Linux ? "" : (Path.GetPathRoot(Paths.Root) ?? "").TrimEnd('\\'), ["card"] = cardMB, ["shared"] = shared, ["head"] = (string?)stop?["head"] ?? "", ["text"] = (string?)stop?["text"] ?? "",
            };
    }
}
