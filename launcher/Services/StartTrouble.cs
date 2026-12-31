// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Globalization;
using System.Text;
using System.Text.Json.Nodes;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>A start that does not end in a game never ends without a word. While the game starts, its own lines in err.txt say how far it is (Step: the page shows it); when no window has come after a while the page asks
/// (Waits); and when the game is gone, Why finds the sentence for it: what happened, what he can do. The page is ui/trouble.js. Steam Decks, December 2026: "you click Play and nothing happens".
/// The careful way (Careful) is one start with the smallest demands: a window of 1280 x 800, nothing optional, and on Linux with Wine's and the graphics parts' own words in the log. No setting is changed by it.</summary>
public static class StartTrouble
{
    /// <summary>What the game has said so far. Any: it runs at all (on Linux Wine comes first). Up: the graphics card works for it. Picture: its first screen to read was there.</summary>
    public sealed record Seen(bool Any, bool Window, bool Shaders, bool Up, bool Picture, bool Opened, bool ClosedByHim, bool NoCard, string Said, string Text, string Wine);
    static readonly Regex window = Line(@"^(\[start\] +\d+ ms: the window \(|\[present\] window )"), opened = Line(@"^\[start\] +\d+ ms: the window \("), shaders = Line(@"^\[start\] +\d+ ms: shaders"), picture = Line(@"^\[start\] +\d+ ms: the game's picture"), closed = Line(@"^\[start\] +\d+ ms: closed while"),
        said = Line(@"^\[start\] ([A-Z][A-Z' ,]{7,}): ([^\r\n]+(?:\r?\n[^\[\r\n][^\r\n]*)?)"), wine = Line(@"^wine: ((?!configuration in|created the|using )[^\r\n]+)"), stop = Line(@"^\[stop\] ([^\r\n]+)");
    /// <summary>DXVK found no card it can work with: it says so in the careful way only; without a word its dxgi.dll ends the program.</summary>
    static readonly Regex noCard = Line(@"^(warn: +DXVK: No adapters found|err: +Failed to initialize DXVK|\[CRASH\] +#0 +dxgi\.dll)");
    static Regex Line(string s) => new(s, RegexOptions.Multiline | RegexOptions.CultureInvariant);

    public static Seen Look()
    {
        var err = Read(Paths.ErrLog, 2 << 20, false); var s = said.Matches(err).LastOrDefault();
        return new(err.Contains("[calypso] ", StringComparison.Ordinal), window.IsMatch(err), shaders.IsMatch(err), err.Contains("[rsx] backend init OK", StringComparison.Ordinal), picture.IsMatch(err), opened.IsMatch(err) && !picture.IsMatch(err), closed.IsMatch(err), noCard.IsMatch(err),
            s?.Groups[1].Value ?? "", s?.Groups[2].Value.Replace("\r", "") ?? "", wine.Match(err).Groups[1].Value);
    }

    /// <summary>The first or the last part of a file that may still be written to.</summary>
    static string Read(string path, int most, bool end)
    {
        try
        {
            using var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete); if (end && f.Length > most) f.Seek(-most, SeekOrigin.End);
            var b = new byte[Math.Min(most, f.Length)]; int n = f.ReadAtLeast(b, b.Length, false); return Encoding.UTF8.GetString(b, 0, n);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return ""; }
    }

    // ---------------- while it starts ----------------
    /// <summary>"windows" (Linux: Wine's folder is being made), "opening", "shaders", "game", "up". Any thread.</summary>
    public static event Action<string>? Step;
    /// <summary>true: it runs, and after <see cref="Patience"/> seconds there is still no window; false: now there is one.</summary>
    public static event Action<bool>? Waits;
    /// <summary>A start from a cold drive takes a few seconds; on Linux Wine's own start comes to it. (CALYPSO_PATIENCE: for tests.)</summary>
    static int Patience { get; } = int.TryParse(Environment.GetEnvironmentVariable("CALYPSO_PATIENCE"), NumberStyles.None, CultureInfo.InvariantCulture, out var s) && s > 0 ? s : 25;

    public static void Tell(string step) { try { Step?.Invoke(step); } catch (Exception e) { Log.Write("start: " + e.Message); } }

    /// <summary>Follows a game that was just started until its graphics are up or it is gone.</summary>
    public static void Follow(int pid) => new Thread(() =>
    {
        try
        {
            var t = System.Diagnostics.Stopwatch.StartNew(); string was = ""; bool asked = false;
            for (; GameLauncher.Pid == pid; Thread.Sleep(400))
            {
                var s = Look(); var now = s.Up ? "up" : s.Shaders ? "shaders" : s.Window ? "game" : "opening";
                if (now != was) { was = now; Log.Write("start: " + now + " after " + Sec(t.Elapsed)); Tell(now); }
                if (!asked && !s.Window && !s.Up && t.Elapsed.TotalSeconds > Patience) { asked = true; Log.Write("start: no window after " + Sec(t.Elapsed)); Waits?.Invoke(true); }
                else if (asked && (s.Window || s.Up)) { asked = false; Waits?.Invoke(false); }
                if (s.Up) return;
            }
        }
        catch (Exception e) { Log.Write("start: " + e.Message); }
    }) { IsBackground = true, Name = "Calypso start" }.Start();
    static string Sec(TimeSpan t) => t.TotalSeconds.ToString("0.0", CultureInfo.InvariantCulture) + " s";

    // ---------------- the careful way ----------------
    public const string Mark = "CALYPSO_CAREFUL";
    /// <summary>What a start can do without goes; nothing is saved. LD_CAREFUL: rsx_careful.h.</summary>
    public static void Careful(IDictionary<string, string> env)
    {
        foreach (var k in env.Keys.Where(k => k is "PS3_FULLSCREEN" or "LD_ALLOW_TEARING" or "LD_EVIL_HD" or "LD_TEX_DUMP" or "LD_SHARPEN" or "LD_SHADOW_SCALE" or "LD_FSR" or "LD_DLSS" or "TM_DLSS5" or "LD_UPSCALER" or "LD_UPSCALE_QUALITY" or "LD_REFLEX"
            or "PS3_MONITOR" or "PS3_REFRESH" or "PS3_REFRESH_KEPT" or "TM_MODS" or "TM_MODS_DIR" || k.StartsWith("LD_HDR", StringComparison.Ordinal)).ToList()) env.Remove(k);
        env["PS3_WINDOW"] = "1280x800"; env["LD_SCALE"] = "1"; env["LD_CAREFUL"] = "all"; env["TM_START_SCREEN"] = "2"; env[Mark] = "1";
    }

    // ---------------- when it is gone ----------------
    /// <summary>The last trouble, as the page gets it, and the report that belongs to it (the next start writes the logs anew).</summary>
    public static JsonObject? Last { get; private set; }
    static string? report;

    /// <summary>Why a game ended that should not have. Null: all is well, or nobody knows more than that it ended.
    /// {head, text, late (it was up before), careful (it was the careful way already), can (the careful way may help), deed ("folder", "anew", "code" or none),
    /// mods (one was on, and the game never came to its first picture: a start without them is offered)}</summary>
    public static JsonObject? Why(int code, TimeSpan ran, bool careful, bool byHim, bool mods = false)
    {
        Last = null; report = null; var s = Look(); if (byHim || s.ClosedByHim) return null;
        bool late = s.Picture || careful && s.Up && ran.TotalSeconds > 60;
        var out_ = stop.Matches(Read(Paths.OutLog, 8192, true)).LastOrDefault()?.Groups[1].Value ?? "";
        var (head, text, deed, can) = Find(unchecked((uint)code), s, late, out_); if (head == null) return null;
        Last = new JsonObject { ["head"] = head, ["text"] = text, ["late"] = late, ["careful"] = careful, ["can"] = can && !careful, ["deed"] = deed, ["mods"] = mods && !late && !(deed == "code" && s.Said.Length > 0) };
        report = Report("ended with 0x" + unchecked((uint)code).ToString("X8") + " after " + Sec(ran) + (careful ? ", the careful way" : ""), s);
        Log.Write("trouble: " + head + (deed != "" ? " (" + deed + ")" : "")); return (JsonObject)Last.DeepClone();
    }

    const string Send = " If it stays like this, copy the report and send it to us.", Try = "Try the careful way: a small window, and nothing that a graphics card or a desktop may stumble over.";
    /// <summary>The setup of this Calypso can make the game's code again (PlayerSetup.Rebuild).</summary>
    static bool Rebuilds => Paths.Player && PlayerSetup.WasDone;
    const string Building = "It takes 10 to 30 minutes, without your disc, and you can use the PC meanwhile. Your saves and settings stay.", Memory = " If this comes back afterwards, the memory of this PC should be tested.";
    static (string? Head, string Text, string Deed, bool Can) Find(uint code, Seen s, bool late, string stopped)
    {
        if (s.Said.Length > 0)      // the game has said it itself
        {
            var folder = "Delete the folder \u201cprogram\u201d in Calypso\u2019s folder \u201cgame\u201d. Then close Calypso and open it again: it makes the right one.";
            if (s.Said.StartsWith("NO WINDOW", StringComparison.Ordinal)) return ("Your desktop gave the game no window", "Log out of your desktop and in again, or restart the PC. Then press Play once more." + (Os.Linux ? " If HDR is on in Calypso, switch it off." : "") + Send, "", true);
            if (s.Said.Contains("GRAPHICS CARD", StringComparison.Ordinal)) return OldDriver() is { } old ? ("Your graphics driver may be too old", old, "", true) : (Low(s.Said), Flat(s.Text), "", true);
            if (s.Said.Contains("PROGRAM IS MISSING", StringComparison.Ordinal) || s.Said.Contains("ANOTHER VERSION", StringComparison.Ordinal)) return (Low(s.Said), folder, "folder", false);
            if (s.Said.Contains("CODE IS MISSING", StringComparison.Ordinal) && Rebuilds) return (Low(s.Said), "Calypso can build it again. " + Building + Memory, "code", false);      // (tm_gamefile.cpp: it promises that Calypso puts this right)
            return (Low(s.Said), Flat(s.Text), "", false);
        }
        if (stopped.Length > 0) return ("Twisted Metal had to stop", stopped, "", true);
        if (late && code is 0 or 1) return (null, "", "", false);
        if (Os.Linux && !s.Any && code is not (137 or 143 or 0x40010004))      // Wine never came to our program
        {
            if (s.Wine.Contains("not owned by you", StringComparison.Ordinal)) return ("This folder is not yours", "Calypso\u2019s folder \u201cwine\u201d belongs to another user of this PC. That happens when Calypso was once started as root. Give the folder back to yourself, or delete it: Calypso makes it again.", "folder", false);
            return ("The game\u2019s Windows part does not run", "The game is a Windows program, and Calypso brings a part that runs it here. Make that part anew: it takes about a minute, and your saves stay." + Send, "anew", true);
        }
        if (code == 0x80000100 || s.Wine.Contains("unimplemented function", StringComparison.Ordinal))      // Wine has no such function: mostly one of its files met one of another make (a Steam Deck's Gaming Mode and 1.1.4)
            return ("The game\u2019s Windows part lacks something", "The game is a Windows program, and the part that runs it here does not have all it asked for. Make that part anew: it takes about a minute, and your saves stay. If it does not help, try the careful way." + Send, "anew", true);
        switch (code)
        {
            case 0 when s.Opened: return ("Twisted Metal ended while it was starting", Try + Send, "", true);      // (its start screen was there, its own picture never came, and he did not close it)
            case 0: return s.Window ? (null, "", "", false) : ("Twisted Metal ended without a window", Try + Send, "", true);
            case 137 or 143 or 0x40010004 or 0xC000013A: return late ? (null, "", "", false) : ("Something ended Twisted Metal", "It was ended from outside while it was starting. Often the memory is full: close other programs, then play again." + Send, "", true);
            case 0xC000001D when Rebuilds: return ("Twisted Metal stopped unexpectedly", "A part of the game\u2019s code on this PC is most likely damaged. Calypso can build it again. " + Building + Memory, "code", true);      // (illegal instruction: every start compares the file's checksum, but a part can be damaged before that is made)
            case 0x887A0005 or 0x887A0006 or 0x887A0007 or 0x887A0020: return ("The graphics driver stopped", "The driver was reset while the game ran. A newer driver may help. " + Try, "", true);
        }
        if (late) return ("Twisted Metal stopped unexpectedly", "Your settings stay as they are. Copy the report and send it to us: it says what the game did last.", "", true);
        if (!s.Up && s.NoCard && Os.Linux) return ("The game found no graphics card it can use", OldDriver() ?? "Your graphics driver may be too old, or a part of it is missing. " + Newer + Send, "", true);
        if (!s.Up && OldDriver() is { } driver) return ("Your graphics driver may be too old", driver, "", true);
        return ("Twisted Metal stopped while it was starting", Try + Send, "", true);
    }
    static string Flat(string s) => s.Replace("\n", " ").Replace('\'', '\u2019');
    static string Low(string s) => s[..1] + Flat(s[1..].ToLowerInvariant());

    /// <summary>A driver that DXVK 3 may refuse (its own page asks for Mesa 25.0, on Intel 25.1, NVIDIA 575.51). Only said when a start has failed: old Radeons work without.</summary>
    static string? OldDriver()
    {
#if LINUX
        var all = LinuxStart.Cards(); if (all == null || all.Count == 0) return "Calypso found no graphics card that speaks Vulkan. " + Newer; var c = all[0];
        return LinuxStart.OldFor(c) is { } wants ? c.Name + " has " + LinuxStart.DriverOf(c) + ". The game may need " + wants + " or newer. " + Newer : null;
#else
        return null;
#endif
    }
#if !LINUX
    static string Newer => "Install the newest driver for your card, then restart the PC.";
#else
    static string Newer => Wine.SteamOs ? "Update SteamOS: STEAM button, Settings, System." : "Update your system, then restart the PC.";
#endif

    // ---------------- the report ----------------
    /// <summary>His name now: the one he picked in the game may be another than the one it was started with (Bridge sets this).</summary>
    public static Func<string?> Name { get; set; } = () => null;
    /// <summary>The game's lines about the network name him as a player, the others, and where they are: none of that goes along.</summary>
    static string Strangers(string s)
    {
        foreach (var name in new[] { GameLauncher.PlayedAs, Name() }.OfType<string>().Where(n => n.Length > 2).Distinct().OrderByDescending(n => n.Length)) s = s.Replace(name, "<player>", StringComparison.OrdinalIgnoreCase);
        s = Regex.Replace(s, "^(\\[(?:psnr|sceNp|vlan|online|lobby|name|join|door|watch|voice|sys_net|design|cellHttp)\\][^\"\n]*)\"[^\n]*\"", "$1<name>", RegexOptions.Multiline);
        return Regex.Replace(s, @"^\[[^\n]*", l => Regex.Replace(l.Value, @"(?<![\d.])\d{1,3}(\.\d{1,3}){3}(?![\d.])", "<address>"), RegexOptions.Multiline);      // (the game's own lines: a kernel is called 6.6.87.2 too)
    }
    /// <summary>For us, without his name and folders. After trouble the one that was made then; else of the game as it is now.</summary>
    public static string Report() => report ?? Report(GameLauncher.IsRunning ? "it runs" : "no trouble noted", Look());
    static string Report(string how, Seen s)
    {
        var b = new StringBuilder("Calypso " + Bridge.Version + ", the start of the game\n");
        b.Append(Os.About).Append('\n');
#if LINUX
        b.Append(LinuxStart.ForReport());
#endif
        b.Append(Environment.ProcessorCount + " threads, " + (GC.GetGCMemoryInfo().TotalAvailableMemoryBytes >> 20) + " MB memory\n");
        b.Append(how + "; seen: " + (s.Any ? "program " : "no program ") + (s.Window ? "window " : "no window ") + (s.Shaders ? "shaders " : "") + (s.Up ? "graphics up " : "graphics not up ") + (s.Picture ? "picture" : "no picture") + "\n");
        b.Append(GameLauncher.Choices()).Append('\n');
        var err = Read(Paths.ErrLog, 1 << 20, false).Replace("\r", "").Split('\n').Where(l => l.Length > 0 && !l.StartsWith("ALSA lib", StringComparison.Ordinal)).Select(l => l.Length > 400 ? l[..400] : l).ToList();
        var parts = err.Where(l => Regex.IsMatch(l, @"^(wine: |err:|warn:|info:|[0-9a-f]{4}:(err|fixme|warn):)")).Distinct().ToList();      // Wine, DXVK, vkd3d-proton
        if (parts.Count > 0) b.Append("--- Wine and the graphics parts\n").AppendJoin('\n', parts.Count > 50 ? parts.Take(20).Concat(parts.TakeLast(30)) : parts).Append('\n');
        b.Append("--- err.txt\n").AppendJoin('\n', err.Count > 70 ? err.Take(12).Append("...").Concat(Read(Paths.ErrLog, 1 << 16, true).Replace("\r", "").Split('\n').Where(l => l.Length > 0).TakeLast(55)) : err);
        b.Append("\n--- out.txt\n").Append(string.Join('\n', Read(Paths.OutLog, 1 << 16, true).Replace("\r", "").Split('\n').Where(l => l.Length > 0).TakeLast(20)));
        b.Append("\n--- launcher.log\n").Append(string.Join('\n', Read(Log.FilePath ?? "", 1 << 15, true).Replace("\r", "").Split('\n').Where(l => l.Length > 0).TakeLast(20)));
        return PlayerSetup.Nameless(Strangers(b.ToString())) + "\n";
    }
}
