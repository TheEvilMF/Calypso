// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Collections.Concurrent;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using Microsoft.Win32.SafeHandles;

namespace Calypso;

/// <summary>Our Windows programs on Linux: the game, calypso_pc.exe, the setup's python and compilers, Evil HD. The Wine that lies in the AppImage runs them (with DXVK for Direct3D 11 and vkd3d-proton for
/// Direct3D 12), in a Windows folder of Calypso's own (Root/wine): nothing of the player's Wine or Steam is touched. What a program is told are paths as Windows has them: Z: is the whole of Linux.
/// The runtime's folder (CALYPSO_RUNTIME; engine/linux/runtime, should an update ever bring one; usr/lib/calypso/runtime in the AppImage):
///   wine/bin/wine      dxvk/x64/*.dll      vkd3d/x64/*.dll      extra/*.dll (nothing yet)      film/x86_64-windows, x86_64-unix (tools/linux/film/film.h)      fonts/*.ttf + fonts/page.txt (the name of the one that stands for Bahnschrift)      id.txt</summary>
static class Wine
{
    static readonly object gate = new();
    static bool ready; static volatile bool making;

    public static string? Runtime { get; } = new[] { Environment.GetEnvironmentVariable("CALYPSO_RUNTIME"), Path.Combine(Paths.Root, "engine", "linux", "runtime"), LinuxStart.Carried is { } c ? Path.Combine(c, "runtime") : null }.FirstOrDefault(d => d is { Length: > 0 } && File.Exists(Path.Combine(d, "wine", "bin", "wine")));
    /// <summary>The wine program: ours, else the player's own (then it is up to him whether it is good enough: --check says it).</summary>
    public static string? Loader { get; } = Runtime != null ? Path.Combine(Runtime, "wine", "bin", "wine") : Desk.Which("wine");
    /// <summary>What stands before "wine": setarch, for places in memory that are the same at every start. Linux puts a program anywhere, and Proton's Wine ends every one whose place is below 0x700100000000 (its filter of
    /// system calls takes it for Windows code). Where vm.mmap_rnd_bits is 32 (Ubuntu 24.04 and other new ones) that was 5 of 4000 starts; one is enough to stop a setup, or to leave a game without its controllers. With this: 0 of 12000.
    /// Only for Wine and what runs in it, not for the launcher and its window. CALYPSO_ASLR=1: without.</summary>
    public static string[] Front { get; } = Steady();
    static string[] Steady()
    {
        if (Environment.GetEnvironmentVariable("CALYPSO_ASLR") == "1" || Desk.Which("setarch") is not { } s) return [];
        try { using var p = Process.Start(new ProcessStartInfo(s, ["x86_64", "-R", "/bin/sh", "-c", "exit 0"]) { RedirectStandardError = true, RedirectStandardOutput = true })!; return p.WaitForExit(3000) && p.ExitCode == 0 ? [s, "x86_64", "-R"] : []; }      // (a container may forbid it)
        catch (Exception) { return []; }
    }
    static ProcessStartInfo Program(string wine) { var p = new ProcessStartInfo(Front.Length > 0 ? Front[0] : wine); foreach (var a in Front.Skip(1)) p.ArgumentList.Add(a); if (Front.Length > 0) p.ArgumentList.Add(wine); return p; }
    static string? Server => Loader is { } l && File.Exists(Path.Combine(Path.GetDirectoryName(l)!, "wineserver")) ? Path.Combine(Path.GetDirectoryName(l)!, "wineserver") : null;
    public static string Prefix { get; } = Environment.GetEnvironmentVariable("CALYPSO_PREFIX") is { Length: > 0 } p ? p : Path.Combine(Paths.Root, "wine");
    public static string Id { get { try { return File.ReadAllText(Path.Combine(Runtime!, "id.txt")).Trim(); } catch (Exception) { return Loader ?? "none"; } } }

    /// <summary>The font of our pages is one of Windows' (Bahnschrift). A free one of the same build stands for it, in the launcher and in the game.</summary>
    public static string? PageFont { get; } = Runtime is { } r && Directory.Exists(Path.Combine(r, "fonts")) ? Directory.GetFiles(Path.Combine(r, "fonts"), "*.ttf").Order().FirstOrDefault() : null;

    /// <summary>What decodes the game's films: the FFmpeg that Electron brings, by calypso_film (tools/linux/film/film.h). Null: not in this package, the films are black, with their sound.</summary>
    public static string? Films { get; } = Runtime is { } r && File.Exists(Path.Combine(r, "film", "x86_64-unix", "calypso_film.so")) ? new[] { Path.Combine(LinuxStart.Carried ?? "/", "window", "libffmpeg.so"), Path.Combine(Paths.Root, "engine", "linux", "window", "libffmpeg.so") }.FirstOrDefault(File.Exists) : null;

    /// <summary>For the report he can send us. No names.</summary>
    public static string About
    {
        get
        {
            string os = "Linux"; try { os = Regex.Match(File.ReadAllText("/etc/os-release"), "^PRETTY_NAME=\"?([^\"\n]+)", RegexOptions.Multiline).Groups[1].Value; } catch (Exception) { }
            return os + (SteamOs ? " " + OsLine("VERSION_ID") + " (" + OsLine("BUILD_ID") + ")" : "") + ", kernel " + Environment.OSVersion.Version + ", " + (Environment.GetEnvironmentVariable("XDG_SESSION_TYPE") ?? "?") + ", " + (Runtime != null ? Id : "Wine of the player's");
        }
    }
    static string OsLine(string key) { try { return Regex.Match(File.ReadAllText("/etc/os-release"), "^" + key + "=\"?([^\"\n]+)", RegexOptions.Multiline).Groups[1].Value; } catch (Exception) { return ""; } }
    public static bool SteamOs { get; } = OsLine("ID") == "steamos";

    /// <summary>Which of these files is Wine's own and which is ours. Always in, whatever somebody has set: SteamOS' Gaming Mode gives every program WINEDLLOVERRIDES=dxgi=n. Until 1.1.4 that took the place of our list: DXVK's dxgi.dll then met Wine's own d3d11.dll,
    /// and the game ended before its window ("unimplemented function dxgi.dll.DXGID3D10CreateDevice"). What it says about other files (a player's own) stays.</summary>
    internal static string Overrides(string? had)
    {
        const string list = "mscoree,mshtml=;winemenubuilder.exe=d;d3d10core,d3d11,d3d12,d3d12core,dxgi=n,b"; static string Name(string n) { n = n.Trim().TrimStart('*').ToLowerInvariant(); return n.EndsWith(".dll") ? n[..^4] : n; }
        var own = list.Split(';').SelectMany(x => x.Split('=')[0].Split(',')).ToHashSet(); var all = list;
        foreach (var x in (had ?? "").Split(';'))
        {
            int i = x.IndexOf('='); if (i <= 0) continue; var names = x[..i].Split(',').Select(n => n.Trim()).Where(n => Name(n).Length > 0 && !own.Contains(Name(n))).ToArray(); if (names.Length > 0) all += ";" + string.Join(',', names) + x[i..].TrimEnd();
        }
        return all;
    }

    /// <summary>What another program has left in the environment for itself and what would lead our Wine astray: the library folders of Steam (it starts everything with them) and of an AppImage, and the words of another Wine.
    /// Library folders the player has set himself stay. Steam's overlay (LD_PRELOAD) stays for the game only, and not in the careful way.</summary>
    static void Tidy(IDictionary<string, string?> e, bool game)
    {
        foreach (var k in new[] { "WINEARCH", "WINELOADER", "WINESERVER", "WINEDLLPATH", "PYTHONHOME", "PYTHONPATH" }) e.Remove(k);
        if (e.TryGetValue("LD_LIBRARY_PATH", out var l) && l != null)
        {
            var own = l.Split(':').Where(d => d.Length > 0 && !Regex.IsMatch(d, "steam-runtime|ubuntu12_|SteamLinuxRuntime|/[Ss]team(/|$)|/\\.mount_|/appimage_extracted_")).ToArray(); if (own.Length == 0) e.Remove("LD_LIBRARY_PATH"); else e["LD_LIBRARY_PATH"] = string.Join(':', own);
        }
        if (!game || e.ContainsKey(StartTrouble.Mark)) e.Remove("LD_PRELOAD");
    }

    /// <summary>Which way Wine gets its window. DISPLAY that names an X server that is gone (or none, where one is there) means no window at all, so it is tried; when there is none, Wine takes its Wayland driver.</summary>
    static void Screen(IDictionary<string, string?> e)
    {
        string? Has(string k) => e.TryGetValue(k, out var v) && !string.IsNullOrEmpty(v) ? v : null;
        var x = Has("DISPLAY"); if (x != null && XServer(x) != false) return;
        foreach (var d in new[] { ":0", ":1" }) if (d != x && XServer(d) == true) { e["DISPLAY"] = d; Log.Write("Wine: DISPLAY " + (x ?? "is missing, ") + " gives no answer, " + d + " does"); return; }
        if (x != null && Has("WAYLAND_DISPLAY") != null && Wayland) { e.Remove("DISPLAY"); Log.Write("Wine: DISPLAY " + x + " gives no answer: it draws by Wayland"); }
    }
    /// <summary>Wine's Wayland driver has what it needs from the system.</summary>
    public static bool Wayland { get; } = NativeLibrary.TryLoad("libwayland-client.so.0", out _) && NativeLibrary.TryLoad("libxkbcommon.so.0", out _) && NativeLibrary.TryLoad("libxkbregistry.so.0", out _);
    /// <summary>Does this X server let us in? null: not known (no libX11, or it is on another PC).</summary>
    public static bool? XServer(string display)
    {
        if (!display.StartsWith(':') || !NativeLibrary.TryLoad("libX11.so.6", out var lib)) return null;
        try
        {
            unsafe
            {
                var name = Marshal.StringToCoTaskMemUTF8(display); var d = ((delegate* unmanaged<nint, nint>)NativeLibrary.GetExport(lib, "XOpenDisplay"))(name); Marshal.FreeCoTaskMem(name);
                if (d != 0) ((delegate* unmanaged<nint, int>)NativeLibrary.GetExport(lib, "XCloseDisplay"))(d); return d != 0;
            }
        }
        catch (EntryPointNotFoundException) { return null; }
    }

    /// <summary>"0x1E71/0x170E,...": what the kernel lists as hidraw and what neither is a joystick or gamepad (by its own description) nor comes from a maker of
    /// controllers we read that way (Sony, Nintendo, Valve). A device of which one part is a controller is none of them.</summary>
    internal static string NoPads(string root = "/sys/class/hidraw")
    {
        var no = new SortedSet<string>(StringComparer.Ordinal); var yes = new HashSet<string>();
        try
        {
            foreach (var h in Directory.GetDirectories(root))
            {
                try
                {
                    var m = Regex.Match(File.ReadAllText(Path.Combine(h, "device", "uevent")), "HID_ID=[0-9A-Fa-f]+:0000([0-9A-Fa-f]{4}):0000([0-9A-Fa-f]{4})"); if (!m.Success) continue;
                    var id = "0x" + m.Groups[1].Value.ToUpperInvariant() + "/0x" + m.Groups[2].Value.ToUpperInvariant();
                    var d = File.ReadAllBytes(Path.Combine(h, "device", "report_descriptor"));
                    (m.Groups[1].Value.ToUpperInvariant() is "054C" or "057E" or "28DE" || d.Length == 0 || IsPad(d) ? yes : (ICollection<string>)no).Add(id);
                }
                catch (Exception x) when (x is IOException or UnauthorizedAccessException) { }
            }
        }
        catch (Exception x) when (x is IOException or UnauthorizedAccessException) { }
        no.ExceptWith(yes); return string.Join(",", no.Take(40));
    }
    /// <summary>Does this HID description hold a joystick, a gamepad, a wheel or pedals (pages 1, 2 and 5; usages 4, 5 and 8 of page 1)?</summary>
    static bool IsPad(byte[] d)
    {
        uint page = 0;
        for (int i = 0; i < d.Length;)
        {
            if (d[i] == 0xFE) { i += 3 + (i + 1 < d.Length ? d[i + 1] : 0); continue; }
            int n = (d[i] & 3) == 3 ? 4 : d[i] & 3; uint v = 0; for (int k = 0; k < n && i + 1 + k < d.Length; k++) v |= (uint)d[i + 1 + k] << (8 * k);
            var tag = d[i] & 0xFC; i += 1 + n;
            if (tag == 0x04) page = v;
            else if (tag == 0x08) { var p = n == 4 ? v >> 16 : page; var u = v & 0xFFFF; if (p is 2 or 5 || p == 1 && u is 4 or 5 or 8) return true; }
        }
        return false;
    }

    static void Vars(IDictionary<string, string?> e, bool game = false)
    {
        Tidy(e, game);
        void Set(string k, string v) { if (!e.TryGetValue(k, out var had) || string.IsNullOrEmpty(had)) e[k] = v; }      // (who sets one himself knows why)
        e["WINEPREFIX"] = making ? New : Prefix;
        // Devices that are no controllers stay out of Wine's sight: with some of them (a water cooler whose driver lets every user open it) Wine's hidraw reader
        // stops, and then no controller is there either (Proton issue 9468). Whoever sets the variable himself has his own on top.
        if (NoPads() is { Length: > 0 } no) { var his = e.TryGetValue("PROTON_DISABLE_HIDRAW", out var h) ? h ?? "" : ""; if (his != "1") e["PROTON_DISABLE_HIDRAW"] = his.Length == 0 ? no : his.Contains(no) ? his : his + "," + no; }
        if (e.ContainsKey(StartTrouble.Mark))      // the careful way: what Wine and the graphics parts have to say goes into err.txt; waits as every Linux has them
        {
            e["WINEDEBUG"] = "err+all,fixme-all"; e["DXVK_LOG_LEVEL"] = "info"; e["VKD3D_DEBUG"] = "warn"; e["PROTON_NO_NTSYNC"] = "1";
        }
        // no questions about Mono and Gecko, no entries in his menu; Direct3D by DXVK and vkd3d-proton
        e["WINEDLLOVERRIDES"] = Overrides(e.TryGetValue("WINEDLLOVERRIDES", out var had) ? had : null);
        Set("WINEDEBUG", "-all"); Set("DXVK_LOG_LEVEL", "none"); Set("DXVK_LOG_PATH", "none"); Set("VKD3D_DEBUG", "none"); Set("VKD3D_SHADER_DEBUG", "none");
        if (Films is { } film) { e["WINEDLLPATH"] = Path.Combine(Runtime!, "film"); Set("CALYPSO_FFMPEG", film); }
        Set("VKD3D_SHADER_CACHE_PATH", Path.Combine(Paths.Root, "cache", "shaders")); Set("DXVK_STATE_CACHE_PATH", Path.Combine(Paths.Root, "cache", "shaders"));
        if (e.TryGetValue("LD_HDR", out var hdr) && !string.IsNullOrEmpty(hdr))
        {
            Set("DXVK_HDR", "1");
            if (e.TryGetValue("GAMESCOPE_WAYLAND_DISPLAY", out var g) && !string.IsNullOrEmpty(g)) Set("ENABLE_GAMESCOPE_WSI", "1");      // a Steam Deck, or gamescope on a desktop
            else if (e.TryGetValue("WAYLAND_DISPLAY", out var w) && !string.IsNullOrEmpty(w) && Wayland && Environment.GetEnvironmentVariable("CALYPSO_X11") != "1") { e.Remove("DISPLAY"); return; }      // X11 knows no HDR: Wine then draws by its Wayland driver
        }
        if (game) Screen(e);
    }

    /// <summary>To start one of our Windows programs; its arguments follow (Os.Arg for paths).</summary>
    public static ProcessStartInfo Start(string exe)
    {
        Ready(); var p = Program(Loader ?? throw new IOException("no Wine")); p.ArgumentList.Add(Os.Arg(exe)); Vars(p.Environment); return p;
    }

    /// <summary>Wine's Windows folder is there and whole. Made the first time, and anew for another runtime (10 to 20 seconds). Any thread; whoever comes second waits. An IOException has a sentence for the player.</summary>
    public static void Ready()
    {
        lock (gate)
        {
            if (ready || Loader == null) return; if (Whole) { ready = true; return; }
            if (failed != null && Environment.TickCount64 - failedAt < 10000) throw new IOException(failed);             // (several ask one after the other: not half a minute for each)
            try { Make(); ready = true; failed = null; }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException)
            {
                Log.Write("Wine: its folder was not made: " + e.Message); failed = Os.FullDisc(e) ? NoRoom : e is Said ? e.Message : "It could not be made in " + Prefix + ". Start the AppImage once more with --repair."; failedAt = Environment.TickCount64;
                if (!leaving) Clear(New); throw new IOException(failed);
            }
            finally { making = false; }
        }
    }
    static string? failed; static long failedAt; static volatile bool leaving;
    sealed class Said(string text) : IOException(text);
    static string NoRoom => "Calypso needs " + Megabytes + " MB in " + Paths.Root + " for it. There is not so much room.";
    /// <summary>What Wine's folder takes, with some air.</summary>
    public const int Megabytes = 800;

    static string Stamp => Path.Combine(Prefix, "calypso.txt");
    static string New => Prefix + ".new";
    /// <summary>The folder was finished, for this runtime and by this recipe.</summary>
    public static bool Whole { get { try { return File.ReadAllText(Stamp) == Id + "\n" + Recipe; } catch (Exception) { return false; } } }
    /// <summary>Some folder is there, finished or not.</summary>
    public static bool Any => Directory.Exists(Prefix);

    /// <summary>It is made beside its place under another name, always from nothing, and gets its name when a Windows program has run in it: whatever cuts this off (the window closed, a crash, the power), what has the name is whole.
    /// (Until 24 December 2026 the next start went on with what was there: Wine takes a folder with half of its files for a finished one, and no program ran in it.)</summary>
    static void Make()
    {
        Log.Write("Wine: making its folder " + Prefix + " for " + Id); var t = Stopwatch.StartNew(); Clear(Prefix, look: true);
        // a launcher that was ended from outside has left its Wine at work in there: that goes first
        if (Server is { } old) { if (Any) RunPlain(old, 10, "-k"); making = true; if (Directory.Exists(New)) RunPlain(old, 10, "-k"); }
        Clear(New);
        if (Os.Drive(Paths.Root).AvailableFreeSpace < (long)Megabytes << 20 && Directory.Exists(Paths.Root)) throw new Said(NoRoom);
        Directory.CreateDirectory(New); making = true; int code = Run(180, "wineboot", "-u"); if (Server is { } s) RunPlain(s, 60, "-w");
        var system = Path.Combine(New, "drive_c", "windows", "system32"); if (!Directory.Exists(system)) throw new IOException("wineboot ended with " + code);
        if (Runtime is { } r)
            foreach (var from in new[] { Path.Combine(r, "dxvk", "x64"), Path.Combine(r, "vkd3d", "x64"), Path.Combine(r, "film", "x86_64-windows"), Path.Combine(r, "extra") })
                if (Directory.Exists(from)) foreach (var f in Directory.GetFiles(from, "*.dll")) { var to = Path.Combine(system, Path.GetFileName(f)); File.Delete(to); File.Copy(f, to); File.SetUnixFileMode(to, (UnixFileMode)0b110_100_100); }      // (deleted first: Wine's own are links into its folder)
        if (PageFont != null) { var fonts = Path.Combine(New, "drive_c", "windows", "Fonts"); Directory.CreateDirectory(fonts); foreach (var f in Directory.GetFiles(Path.Combine(Runtime!, "fonts"), "*.ttf")) File.Copy(f, Path.Combine(fonts, Path.GetFileName(f)), true); }
        var reg = Path.Combine(New, "calypso.reg"); File.WriteAllText(reg, Registry(), new System.Text.UnicodeEncoding(false, true)); Run(60, "regedit", "/S", Os.Arg(reg));
        if (!Answered()) throw new IOException("no Windows program runs in it (wineboot ended with " + code + ")");
        if (Server is { } s2) RunPlain(s2, 60, "-w"); if (leaving) throw new IOException("Calypso was closed meanwhile");
        File.WriteAllText(Path.Combine(New, "calypso.txt"), Id + "\n" + Recipe); using (var all = File.OpenHandle(reg)) syncfs(all);      // down to the drive, and only then the name
        making = false; Clear(Prefix); Directory.Move(New, Prefix); Log.Write("Wine: ready after " + (t.ElapsedMilliseconds / 1000.0).ToString("0.0", CultureInfo.InvariantCulture) + " s");
    }
    [DllImport("libc")] static extern int syncfs(SafeFileHandle any);

    /// <summary>Takes such a folder away. In it are links to "/" and to the player's own folders: a link goes, what it leads to stays. A folder that is none of ours (CALYPSO_PREFIX names it) is left alone; look: only that is asked.</summary>
    static void Clear(string dir, bool look = false)
    {
        if (!Directory.Exists(dir)) return;
        if (Environment.GetEnvironmentVariable("CALYPSO_PREFIX") is { Length: > 0 } && dir == Prefix && !File.Exists(Path.Combine(dir, "calypso.txt")) && Directory.EnumerateFileSystemEntries(dir).Any()) throw new Said("The folder " + dir + " (CALYPSO_PREFIX) belongs to something else. Name an empty one.");
        if (look) return; var links = Path.Combine(dir, "dosdevices"); if (Directory.Exists(links)) foreach (var f in Directory.EnumerateFileSystemEntries(links).ToList()) File.Delete(f);
        Directory.Delete(dir, true);
    }
    /// <summary>--repair, and the page after a start that failed: the next start makes it anew.</summary>
    public static void Forget()
    {
        lock (gate) { ready = false; failed = null; Gone(); }
    }
    static void Gone()
    {
        if (Loader == null) return; if (Any && Server is { } s) RunPlain(s, 10, "-k");
        try { Clear(Prefix, look: true); File.Delete(Stamp); Clear(Prefix); Clear(New); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("Wine: " + e.Message); }
    }

    const string Answer = "it answers";
    /// <summary>Does a Windows program run in the finished folder? (The setup's Python, with the parts of Windows that our programs ask for; without a kit Wine's own command line.)</summary>
    public static bool Answers() { lock (gate) return Loader != null && Whole && Answered(); }
    static bool Answered()
    {
        var python = Path.Combine(Paths.Root, "engine", "kit", "python", "python.exe"); if (!File.Exists(python)) python = Path.Combine(LinuxStart.Carried ?? "/", "player", "engine", "kit", "python", "python.exe");
        var p = Program(Loader!); foreach (var a in File.Exists(python) ? new[] { Os.Arg(python), "-I", "-c", "import ctypes\nfor d in ('vcruntime140', 'msvcp140', 'd3dcompiler_47', 'dxgi', 'd3d12'): ctypes.WinDLL(d)\nprint('" + Answer + "')" } : ["cmd", "/c", "echo " + Answer]) p.ArgumentList.Add(a);
        Vars(p.Environment); var said = new System.Text.StringBuilder(); int code = Wait(p, 60, said); if (said.ToString().Contains(Answer)) return true;
        Log.Write("Wine: a program in its folder does not answer (" + code + "): " + said.ToString().Trim()); return false;
    }

    const string Recipe = "4";                               // another number: every player's folder is made anew

    static string Registry()
    {
        string font = ""; try { font = File.ReadAllText(Path.Combine(Runtime ?? "/", "fonts", "page.txt")).Trim(); } catch (Exception) { }
        if (font.Length == 0) { var have = Desk.Fonts(); font = new[] { "Barlow Semi Condensed", "D-DIN Condensed", "Roboto Condensed", "Liberation Sans Narrow", "DejaVu Sans Condensed", "Noto Sans", "Liberation Sans", "DejaVu Sans" }.FirstOrDefault(have.Contains) ?? ""; }
        return "Windows Registry Editor Version 5.00\n\n" +
               // controllers: a DualSense as it is (hidraw: adaptive triggers, touchpad, light), everything else by SDL
               "[HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Services\\winebus]\n\"DisableHidraw\"=dword:00000000\n\"Enable SDL\"=dword:00000001\n\n" +
               // a crash ends the program at once: no window of Wine's over the game, the launcher sees it and keeps the logs
               "[HKEY_CURRENT_USER\\Software\\Wine\\WineDbg]\n\"ShowCrashDialog\"=dword:00000000\n\n" +
               // (DirectWrite, which draws the pages in the game, knows only the files that are named here)
               "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Fonts]\n" + (PageFont == null ? "" : string.Concat(Directory.GetFiles(Path.Combine(Runtime!, "fonts"), "*.ttf").Order().Select(f => "\"" + Path.GetFileNameWithoutExtension(f) + " (TrueType)\"=\"" + Path.GetFileName(f) + "\"\n"))) + "\n" +
               "[HKEY_CURRENT_USER\\Software\\Wine\\Fonts\\Replacements]\n" + (font.Length > 0 ? "\"Bahnschrift\"=\"" + font + "\"\n" : "") + "\n";
    }

    static int Run(int seconds, params string[] args) { var p = Program(Loader!); foreach (var a in args) p.ArgumentList.Add(a); Vars(p.Environment); return Wait(p, seconds); }
    static void RunPlain(string program, int seconds, params string[] args) { var p = new ProcessStartInfo(program, args); Vars(p.Environment); Wait(p, seconds); }
    static int Wait(ProcessStartInfo p, int seconds, System.Text.StringBuilder? said = null)
    {
        if (leaving && making && !p.ArgumentList.Contains("-k")) return -1;
        try
        {
            p.RedirectStandardOutput = p.RedirectStandardError = p.RedirectStandardInput = true; using var q = Process.Start(p)!; q.StandardInput.Close(); var text = q.StandardOutput.ReadToEndAsync(); _ = q.StandardError.ReadToEndAsync();
            if (q.WaitForExit(seconds * 1000)) { if (said != null && text.Wait(3000)) said.Append(text.Result); return q.ExitCode; } q.Kill(); return -1;
        }
        catch (Exception e) { Log.Write("Wine: " + e.Message); return -1; }
    }

    /// <summary>The launcher ends: what Wine keeps running for a while goes first, or the AppImage's folder could not be let go.</summary>
    public static void Leave() { if (Server is { } s && LinuxStart.Carried != null) if (making) { leaving = true; RunPlain(s, 6, "-k"); } else if (ready) RunPlain(s, 6, "-w"); }      // (-k: he closed it while the folder was being made; the next start begins it anew)

    // ---------------- the game, and what works after it (GameLauncher.cs) ----------------
    static readonly ConcurrentDictionary<nint, Process> started = new(); static readonly ConcurrentDictionary<nint, string> outputs = new(); static int lastStarted;
    static readonly Regex ours = new("^(ROOT|EXE|TM_|LD_(?!LIBRARY_PATH$|PRELOAD$)|PS3_|RSX_|PAD_)", RegexOptions.CultureInvariant);

    /// <summary>With its output in these files, its folder, and exactly these variables; paths in ours become Windows' ones.</summary>
    public static int Spawn(string exe, IReadOnlyList<string> argv, string workDir, Dictionary<string, string> env, string stdoutPath, string stderrPath, out nint process)
    {
        Ready(); var p = new ProcessStartInfo("/bin/sh") { WorkingDirectory = workDir };
        // sh becomes the program: the number of the process is the game's
        foreach (var a in new[] { "-c", stdoutPath == stderrPath ? "o=$1; shift 2; exec \"$@\" </dev/null >\"$o\" 2>&1" : "o=$1; e=$2; shift 2; exec \"$@\" </dev/null >\"$o\" 2>\"$e\"", "calypso", stdoutPath, stderrPath }.Concat(Front).Concat(new[] { Loader ?? throw new IOException("no Wine"), Os.Arg(exe) })) p.ArgumentList.Add(a);
        foreach (var a in argv.Skip(1)) p.ArgumentList.Add(Os.Arg(a));
        p.Environment.Clear(); foreach (var (k, v) in env) p.Environment[k] = ours.IsMatch(k) ? string.Join('|', v.Split('|').Select(Os.Arg)) : v;
        Vars(p.Environment, true);
        foreach (var log in new[] { stdoutPath, stderrPath }) try { File.WriteAllText(log, ""); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }      // (sh empties them a moment later: until then the lines of the last game would be taken for this one's)
        var q = Process.Start(p)!; process = Interlocked.Increment(ref lastStarted); started[process] = q; outputs[process] = stdoutPath; return q.Id;
    }
    public static bool Runs(nint process, int ms) => started.TryGetValue(process, out var p) && !p.WaitForExit(ms);
    public static int WaitExit(nint process)
    {
        if (!started.TryRemove(process, out var p)) return -1; outputs.TryRemove(process, out var output);
        using (p) { p.WaitForExit(); int code = p.ExitCode; if (code is 137 or 143 && Goodbye(output) is { } own) { Log.Write("Wine: the game had ended by itself (" + own + "); what was left of its process was ended while it cleared up"); code = own & 255; } return Code(code); }
    }
    /// <summary>The code with which the game said goodbye by itself, the last thing it writes; null: it did not. Needed because its process can still be killed after that, while it clears up (seen on 24 December 2026: QUIT GAME, then signal 9 seven seconds later).</summary>
    static int? Goodbye(string? output)
    {
        try
        {
            using var f = new FileStream(output!, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete); f.Seek(-Math.Min(f.Length, 4096), SeekOrigin.End); using var r = new StreamReader(f);
            var m = Regex.Match(r.ReadToEnd(), @"sys_process_exit\(code=(-?\d+)\)", RegexOptions.RightToLeft); return m.Success && int.TryParse(m.Groups[1].Value, out var c) ? c : null;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or ArgumentNullException) { return null; }
    }

    /// <summary>Linux hands on only the last eight bits of how a program ended. The crashes that are known are told by them; 128 and more: a signal, ended from outside.</summary>
    static int Code(int low) => unchecked((int)(low switch { 0x05 => 0xC0000005u, 0xFD => 0xC00000FDu, 0x74 => 0xC0000374u, 0x09 => 0xC0000409u, 0x1D => 0xC000001Du, 137 or 143 => 0x40010004u, _ => (uint)low }));

    /// <summary>The program file of a process: of a Windows program its .exe, else the Linux one. Null: none of ours to see.</summary>
    public static string? ImageOf(int pid)
    {
        try
        {
            var a = File.ReadAllText("/proc/" + pid + "/cmdline").Split('\0', 5);
            foreach (var x in a.Take(4)) if (x.EndsWith(".exe", StringComparison.OrdinalIgnoreCase) && x.Length > 2 && (x[1] == ':' || x[0] == '/')) return Os.Back(x);
            return new FileInfo("/proc/" + pid + "/exe").LinkTarget;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return null; }
    }
    /// <summary>A running process of one of these programs; 0: none.</summary>
    public static int Find(string[] exes)
    {
        try { foreach (var d in Directory.EnumerateDirectories("/proc")) if (int.TryParse(Path.GetFileName(d), out var pid) && ImageOf(pid) is { } f && exes.Any(e => e.Equals(f, StringComparison.OrdinalIgnoreCase))) return pid; } catch (IOException) { }
        return 0;
    }

    /// <summary>The screens that are connected, with the size they would like (the kernel knows them, whatever desktop runs). Their places only the desktop knows: calypso_pc.exe asks for them.</summary>
    public static IReadOnlyList<GameLauncher.Display> Displays()
    {
        var l = new List<GameLauncher.Display>();
        try
        {
            foreach (var d in Directory.GetDirectories("/sys/class/drm", "card*-*").Order())
            {
                if (File.ReadAllText(Path.Combine(d, "status")).Trim() != "connected") continue;
                var m = File.ReadLines(Path.Combine(d, "modes")).FirstOrDefault()?.Split('x'); if (m?.Length != 2 || !int.TryParse(m[0], out var w) || !int.TryParse(new string(m[1].TakeWhile(char.IsAsciiDigit).ToArray()), out var h)) continue;
                l.Add(new(l.Count + 1, Path.GetFileName(d), l.Count == 0, 0, 0, w, h, 0));
            }
        }
        catch (Exception) { }
        return l;
    }
}
