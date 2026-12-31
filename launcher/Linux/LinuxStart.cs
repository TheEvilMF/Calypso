// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Runtime.Intrinsics.X86;
using System.Text;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>What only the Linux launcher is asked for on its command line (AppRun, the player): --seed, --repair, --check. And what has to be there before its first page.</summary>
static class LinuxStart
{
    /// <summary>What the AppImage carries: usr/lib/calypso in it (player/, runtime/, window/). Null: started without one.</summary>
    public static string? Carried { get; } = Environment.GetEnvironmentVariable("CALYPSO_CARRIED") is { Length: > 0 } c && Directory.Exists(c) ? c : null;

    /// <summary>The version of the AppImage itself (an update brings his folder further than that).</summary>
    public static string? CarriedVersion => Carried is { } c ? (string?)Release(Path.Combine(c, "player"))?["version"] : null;

    public static int? Take(string[] args) => args.Contains("--check") ? Check() : args.Contains("--seed") || args.Contains("--repair") ? Seed(args.Contains("--repair")) : args is ["--music", var dir] ? Players.Test(dir) : null;

    // ---------------- the player's folder ----------------
    static JsonObject? Release(string root) { try { return JsonNode.Parse(File.ReadAllText(Path.Combine(root, "engine", "release.json"))) as JsonObject; } catch (Exception) { return null; } }

    /// <summary>The Calypso in the AppImage cannot be written to, and the player's updates itself. So it lies in his folder (Paths.Root, ~/.local/share/calypso): copied there the first time, and again when the AppImage is
    /// the newer one. release.json comes last: a copy that was cut off is begun anew. His saves, designs, mods and game are never touched.</summary>
    static int Seed(bool repair)
    {
        if (Carried is not { } c || Release(Path.Combine(c, "player")) is not { } news) { Console.Error.WriteLine("Calypso: nothing to unpack here"); return 1; }
        var from = Path.Combine(c, "player"); var to = Paths.Root; var had = Release(to); var v = (string?)news["version"];
        if (had != null && !repair && !UpdateList.Newer(v!, (string?)had["version"])) return 0;
        const string own = " Its folder has to belong to you, on a drive that can be written to.";
        try { Directory.CreateDirectory(to); var probe = Path.Combine(to, "calypso-" + Environment.ProcessId + ".tmp"); File.WriteAllText(probe, "x"); File.Delete(probe); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Host.WinHost.ShowError(Os.FullDisc(e) ? "Calypso cannot work in " + to + ": the drive is full." : "Calypso cannot write in " + to + "." + own); return 1; }
        var one = OneLauncher.Take();
        for (var t = Stopwatch.StartNew(); one == null; Thread.Sleep(300), one = OneLauncher.Take())
        {
            if (repair) { Host.WinHost.ShowError("Calypso is open. Close it, then start it with --repair once more."); return 1; }
            if (Host.WinHost.ActivateExisting()) return 0;                                                                     // it is open: the next start (and this one goes to its window)
            if (t.Elapsed.TotalMinutes > 10) { Host.WinHost.ShowError("Calypso is being put in place by another start, and that one does not come to an end. Restart the PC, then start it again."); return 1; }
        }
        using var held = one; had = Release(to); if (had != null && !repair && !UpdateList.Newer(v!, (string?)had["version"])) return 0;      // two starts at the same moment: the other one has done it
        if (had != null && !repair && File.Exists(Path.Combine(to, "calypso-update", "journal.json"))) return 0;               // an update is not over yet: UpdateStep first
        var files = news["files"]!.AsObject(); var old = had?["files"] as JsonObject; var todo = new List<(string Name, long Bytes)>();
        foreach (var (n, w) in files)
        {
            if (!UpdateList.Ours(n)) { Console.Error.WriteLine("Calypso: not one of ours: " + n); return 1; }
            var f = new FileInfo(Path.Combine(to, n)); long z = (long)w![0]!; var sha = (string)w[1]!;
            if (f.Exists && f.Length == z && (repair ? Updater.Sha(f.FullName) == sha : old?[n] is JsonArray o && (string?)o[1] == sha)) continue;
            todo.Add((n, z));
        }
        long all = todo.Sum(t => t.Bytes), done = 0; if (repair) Wine.Forget(); int more = 200 + (Wine.Whole ? 0 : Wine.Megabytes);             // (Wine's folder comes right after this)
        if (Os.Drive(to).AvailableFreeSpace < all + ((long)more << 20)) { Host.WinHost.ShowError("Calypso needs " + ((all >> 20) + more) + " MB in " + to + " before the game itself (18 GB). There is not so much room."); return 1; }
        Log.Write("unpacking Calypso " + v + ": " + todo.Count + " files, " + all + " bytes"); Process? bar = null;
        try { if (Desk.Which("zenity") is { } z && all > 50 << 20) bar = Process.Start(new ProcessStartInfo(z) { RedirectStandardInput = true, RedirectStandardError = true, ArgumentList = { "--progress", "--title=Calypso", "--text=Calypso " + v + " is being unpacked.", "--auto-close", "--no-cancel" } }); } catch (Exception) { }
        try
        {
            foreach (var (n, z) in todo)
            {
                var f = Path.Combine(to, n); Directory.CreateDirectory(Path.GetDirectoryName(f)!); File.Copy(Path.Combine(from, n), f + ".new", true);
                File.SetUnixFileMode(f + ".new", (UnixFileMode)(n == UpdateList.Launcher ? 0b111_101_101 : 0b110_100_100)); File.Move(f + ".new", f, true); done += z;
                try { bar?.StandardInput.WriteLine(done * 100 / Math.Max(1, all)); bar?.StandardInput.Flush(); } catch (IOException) { bar = null; }
            }
            if (old != null) foreach (var (n, _) in old) if (!files.ContainsKey(n) && UpdateList.Ours(n)) File.Delete(Path.Combine(to, n));
            SafeFile.Write(Path.Combine(to, "engine", "release.json"), File.ReadAllBytes(Path.Combine(from, "engine", "release.json")));
            Log.Write("unpacked"); return 0;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("unpacking: " + e); Host.WinHost.ShowError("Calypso could not be unpacked into " + to + ": " + (Os.FullDisc(e) ? "the drive is full." : e.Message)); return 1; }
        finally { try { bar?.StandardInput.Close(); } catch (Exception) { } }
    }

    // ---------------- can it work here? ----------------
    /// <summary>Before the first page: what the game cannot do without.</summary>
    public static (string Head, string Text, string? Button, string? Page)? Trouble()
    {
        if (Wine.Loader == null) return ("PARTS OF CALYPSO ARE MISSING", "The Wine that comes with the AppImage is not there. Start the AppImage itself, not a file out of it.", null, null);
        var cards = Cards(); if (cards == null) return ("VULKAN IS MISSING", "The game draws with Vulkan. Install your graphics card\u2019s Vulkan driver: mesa-vulkan-drivers, or NVIDIA\u2019s own driver.", null, null);
        if (!cards.Any(c => c.Api >= 0x403000)) return ("THIS GRAPHICS DRIVER IS TOO OLD", "The game needs Vulkan 1.3. " + (cards.Count == 0 ? "No graphics card was found." : cards[0].Name + " has " + V(cards[0].Api) + ".") + " A newer driver may bring it.", null, null);
        return null;
    }

    public sealed record Card(string Name, uint Api, uint Driver, uint Vendor, bool Software);
    static string V(uint v) => (v >> 22) + "." + ((v >> 12) & 0x3FF) + "." + (v & 0xFFF);
    /// <summary>What DXVK 3 asks for (its page "Driver support"): Mesa 25.0, on Intel 25.1, NVIDIA 575.51. Null: this one is new enough, or nobody knows. It is no reason to stop anybody before a start has failed: old Radeons work without.</summary>
    public static string? OldFor(Card c)
    {
        uint major = c.Driver >> 22, minor = (c.Driver >> 12) & 0x3FF; if (c.Software || c.Api >= 0x404000) return null;
        return c.Vendor switch { 0x1002 when major < 25 => "Mesa 25.0", 0x8086 when major < 25 || major == 25 && minor < 1 => "Mesa 25.1", 0x10DE when major < 575 => "driver 575.51", _ => null };
    }
    public static string DriverOf(Card c) => c.Vendor == 0x10DE ? "driver " + (c.Driver >> 22) + "." + ((c.Driver >> 14) & 0xFF) : c.Vendor is 0x1002 or 0x8086 ? "Mesa " + V(c.Driver) : "driver " + V(c.Driver);

    /// <summary>Lines for the report about a start (StartTrouble.Report): the PC, how it was started, the cards, the screen.</summary>
    public static string ForReport()
    {
        static string Env(string k) => Environment.GetEnvironmentVariable(k) ?? ""; static string Read(string f) { try { return File.ReadAllText(f).Trim(); } catch (Exception) { return ""; } }
        var b = new StringBuilder(); var board = Read("/sys/class/dmi/id/product_name"); if (board is "Jupiter" or "Galileo") b.Append("Steam Deck " + (board == "Jupiter" ? "LCD" : "OLED") + ", ");
        b.Append(Env("GAMESCOPE_WAYLAND_DISPLAY") != "" || Env("XDG_CURRENT_DESKTOP") == "gamescope" ? "Gaming Mode (gamescope)" : "Desktop Mode (" + (Env("XDG_CURRENT_DESKTOP") is { Length: > 0 } d ? d : "?") + ")");
        b.Append(Env("SteamGameId") != "" || Env("SteamAppId") != "" || Env("LD_PRELOAD").Contains("gameoverlay") ? ", started by Steam" : ", not started by Steam").Append(Env("APPIMAGE_EXTRACT_AND_RUN") == "1" ? ", unpacked (no FUSE)" : "").Append('\n');
        var x = Env("DISPLAY"); b.Append("X server " + (x == "" ? "not named" : x + (Wine.XServer(x) switch { true => " answers", false => " DOES NOT ANSWER", _ => " not tried" })) + ", Wayland " + (Env("WAYLAND_DISPLAY") == "" ? "no" : Wine.Wayland ? "yes" : "yes, but Wine lacks a library for it") + "\n");
        try { var cards = Cards(); if (cards == null) b.Append("no Vulkan\n"); else if (cards.Count == 0) b.Append("Vulkan names no graphics card\n"); else foreach (var c in cards) b.Append(c.Name + ", Vulkan " + V(c.Api) + ", " + DriverOf(c) + (OldFor(c) is { } w ? " (OLD: " + w + ")" : "") + "\n"); } catch (Exception e) { b.Append("Vulkan: " + e.Message + "\n"); }
        var gone = Gone(); if (gone.Count > 0) b.Append("not there: " + string.Join(", ", gone.Select(g => g.File)) + "\n");
        b.Append("free memory " + System.Text.RegularExpressions.Regex.Match(Read("/proc/meminfo"), "MemAvailable:\\s*(\\d+)").Groups[1].Value + " kB, maps " + Read("/proc/sys/vm/max_map_count") + ", ntsync " + (File.Exists("/dev/ntsync") ? "yes" : "no") + ", Windows part " + (Wine.Whole ? "whole" : "NOT WHOLE") + "\n");
        var set = Environment.GetEnvironmentVariables().Cast<System.Collections.DictionaryEntry>().Select(x => x.Key + "=" + x.Value).Where(x => System.Text.RegularExpressions.Regex.IsMatch(x, "^(WINE|PROTON_|DXVK_|VKD3D_|MESA_|RADV_|VK_|LD_PRELOAD|LD_LIBRARY_PATH|ENABLE_)")).Order().ToList();      // (WINEDLLOVERRIDES=dxgi=n: Gaming Mode, 1.1.4 did not start with it)
        if (set.Count > 0) b.Append("set from outside: " + string.Join(", ", set) + "\n");
        return b.ToString();
    }

    /// <summary>What Wine takes from the system, and what for: those that are missing.</summary>
    static List<(string File, string For)> Gone() => new[] { ("libfreetype.so.6", "letters"), ("libfontconfig.so.1", "letters"), ("libgnutls.so.30", "secure connections"), ("libX11.so.6", "the window"), ("libXext.so.6", "the window"), ("libXrandr.so.2", "the screen"), ("libXi.so.6", "the mouse"), ("libXcursor.so.1", "the mouse"), ("libXfixes.so.3", "the mouse"), ("libudev.so.1", "controllers"), ("libSDL2-2.0.so.0", "controllers"), ("libpulse.so.0", "sound") }.Where(x => !NativeLibrary.TryLoad(x.Item1, out _)).ToList();

    /// <summary>The graphics cards as Vulkan names them. Null: no Vulkan at all.</summary>
    public static List<Card>? Cards()
    {
        if (!NativeLibrary.TryLoad("libvulkan.so.1", out var lib)) return null;
        var l = new List<Card>();
        unsafe
        {
            var make = (delegate* unmanaged<void*, void*, nint*, int>)NativeLibrary.GetExport(lib, "vkCreateInstance"); var list = (delegate* unmanaged<nint, uint*, nint*, int>)NativeLibrary.GetExport(lib, "vkEnumeratePhysicalDevices");
            var look = (delegate* unmanaged<nint, byte*, void>)NativeLibrary.GetExport(lib, "vkGetPhysicalDeviceProperties"); var end = (delegate* unmanaged<nint, void*, void>)NativeLibrary.GetExport(lib, "vkDestroyInstance");
            var app = stackalloc ulong[6]; for (int i = 0; i < 6; i++) app[i] = 0; ((uint*)app)[11] = 0x403000;                  // VkApplicationInfo: the last word is the version asked for
            var info = stackalloc ulong[8]; for (int i = 0; i < 8; i++) info[i] = 0; ((uint*)info)[0] = 1; info[3] = (ulong)app; // VkInstanceCreateInfo
            nint inst; if (make(info, null, &inst) != 0) return l;
            uint n = 0; list(inst, &n, null); var all = stackalloc nint[(int)Math.Clamp(n, 1, 16)]; n = Math.Min(n, 16); list(inst, &n, all); var b = stackalloc byte[2048];
            for (int i = 0; i < n; i++) { look(all[i], b); var w = (uint*)b; l.Add(new(Marshal.PtrToStringUTF8((nint)(b + 20)) ?? "", w[0], w[1], w[2], w[4] == 4)); }
            end(inst, null);
        }
        return l.OrderBy(c => c.Software).ToList();
    }

    static readonly Dictionary<string, string> pads = new() { ["054C:0CE6"] = "DualSense", ["054C:0DF2"] = "DualSense Edge", ["054C:05C4"] = "DualShock 4", ["054C:09CC"] = "DualShock 4", ["28DE:1205"] = "Steam Deck" };
    [DllImport("libc", CharSet = CharSet.Ansi)] static extern int access([MarshalAs(UnmanagedType.LPUTF8Str)] string path, int mode);
    [DllImport("libc")] static extern nint gnu_get_libc_version();

    /// <summary>Calypso.AppImage --check: everything the game needs or would like, one line each. 0: it can work.</summary>
    static int Check()
    {
        int bad = 0; void L(char how, string what, string is_) { if (how == '-') bad++; Console.Out.WriteLine((how == '+' ? "  ok    " : how == '-' ? "  NO    " : "  note  ") + what.PadRight(18) + is_); }
        static string Read(string f) { try { return File.ReadAllText(f).Trim(); } catch (Exception) { return ""; } }
        Console.Out.WriteLine("Calypso " + Bridge.Version + " on " + Wine.About);
        L(Avx2.IsSupported && Fma.IsSupported && Bmi2.IsSupported && Lzcnt.IsSupported ? '+' : '-', "processor", "AVX2, FMA, BMI" + (Avx2.IsSupported ? "" : " are missing"));
        var glibc = Marshal.PtrToStringAnsi(gnu_get_libc_version()) ?? "0"; L(Version.TryParse(glibc, out var gv) && gv >= new Version(2, 31) ? '+' : '-', "glibc", glibc + " (2.31 or newer)");
        L(Wine.Runtime != null ? '+' : Wine.Loader != null ? '.' : '-', "Wine", Wine.Loader is { } w ? Wine.Id + " (" + w + ")" : "not there");
        if (Wine.Runtime is { } r) foreach (var (d, f) in new[] { ("dxvk/x64", "d3d11.dll"), ("vkd3d/x64", "d3d12.dll"), ("fonts", "page.txt") }) L(File.Exists(Path.Combine(r, d, f)) ? '+' : d is "fonts" ? '.' : '-', "  " + d, File.Exists(Path.Combine(r, d, f)) ? f : f + " is missing");
        if (Wine.Loader != null) { if (!Wine.Any) L('.', "Windows part", "is made at the first start"); else if (!Wine.Whole) L('.', "Windows part", "was not finished, or is of another version: the next start makes it anew"); else { var yes = Wine.Answers(); L(yes ? '+' : '-', "Windows part", yes ? "a program runs in it" : "no program runs in it: start Calypso once with --repair"); } }
        var cards = Cards(); if (cards == null) L('-', "Vulkan", "no libvulkan.so.1");
        else { if (cards.Count == 0) L('-', "Vulkan", "no graphics card"); foreach (var c in cards) L(c.Software || OldFor(c) != null && c.Api >= 0x403000 ? '.' : c.Api >= 0x403000 ? '+' : '-', "graphics", c.Name + ", Vulkan " + V(c.Api) + ", " + DriverOf(c) + (OldFor(c) is { } wants ? ": the game may not start, it wants " + wants + " or newer" : c.Vendor == 0x1002 ? " (26.1 or newer is best)" : "")); if (cards.Count > 0 && cards.All(c => c.Software)) L('-', "graphics", "only a processor that plays the card: far too slow"); }
        L(Host.WinHost.RuntimeVersion() is { } e ? '+' : '-', "window", Host.WinHost.RuntimeVersion() ?? "no engine, no browser");
        // what Wine takes from the system and cannot do without, and what only one thing needs
        var gone = Gone();
        L(gone.Count == 0 ? '+' : '.', "libraries", gone.Count == 0 ? "all that Wine asks for" : string.Join(", ", gone.Select(x => x.File + " (" + x.For + ")")) + " not there: install them");
        L(Wine.Films != null ? '+' : '.', "films", Wine.Films != null ? "with their pictures" : "black, with their sound: this package lacks its decoder");
        L(Wine.Front.Length > 0 ? '+' : '.', "program starts", Wine.Front.Length > 0 ? "steady (setarch)" : "no setarch (util-linux), or it is forbidden here: now and then Wine loses a program while it starts");
        long maps = long.TryParse(Read("/proc/sys/vm/max_map_count"), out var mm) ? mm : 0; L(maps >= 1048576 ? '+' : '.', "vm.max_map_count", maps + (maps < 1048576 ? ": may be too few for the game, 1048576 is usual (sudo sysctl vm.max_map_count=1048576)" : ""));
        L(File.Exists("/dev/ntsync") ? '+' : '.', "ntsync", File.Exists("/dev/ntsync") ? "there" : "not there (kernel 6.14 or newer): waits cost a little more");
        L(File.Exists("/dev/fuse") ? '+' : '.', "FUSE", File.Exists("/dev/fuse") ? "there" : "not there: start the AppImage with --appimage-extract-and-run");
        L(Environment.GetEnvironmentVariable("WAYLAND_DISPLAY") is { Length: > 0 } || Environment.GetEnvironmentVariable("DISPLAY") is { Length: > 0 } ? '+' : '-', "desktop", (Environment.GetEnvironmentVariable("XDG_CURRENT_DESKTOP") ?? "?") + ", " + (Environment.GetEnvironmentVariable("XDG_SESSION_TYPE") ?? "?"));
        var xd = Environment.GetEnvironmentVariable("DISPLAY") ?? ""; var way = Environment.GetEnvironmentVariable("WAYLAND_DISPLAY") is { Length: > 0 } && Wine.Wayland; var xs = xd == "" ? false : Wine.XServer(xd);
        L(xs == true ? '+' : xs == null || way ? '.' : '-', "the game's window", xs == true ? "X server " + xd + " answers" : (xd == "" ? "DISPLAY is not set" : "X server " + xd + (xs == null ? " was not tried" : " does not answer")) + (way ? ": by Wayland then" : ""));
        L(Desk.Which("zenity") != null || Desk.Which("kdialog") != null || Host.WinHost.RuntimeVersion()?.StartsWith("electron") == true ? '+' : '.', "file window", Desk.Which("zenity") ?? Desk.Which("kdialog") ?? "by our own window only");
        var music = Players.Check(); L(music.Ok ? '+' : '.', "own music", music.Text);
        try
        {
            foreach (var h in Directory.GetDirectories("/sys/class/hidraw"))
            {
                var m = System.Text.RegularExpressions.Regex.Match(Read(Path.Combine(h, "device", "uevent")), "HID_ID=\\w+:0000(\\w{4}):0000(\\w{4})"); if (!m.Success || !pads.TryGetValue(m.Groups[1].Value + ":" + m.Groups[2].Value, out var name)) continue;
                var ok = access("/dev/" + Path.GetFileName(h), 6) == 0; L(ok ? '+' : '.', "controller", name + (ok ? "" : ": this user may not open /dev/" + Path.GetFileName(h) + " (triggers and touchpad then stay off): install 70-calypso-controllers.rules, or Steam, which brings its own"));
            }
        }
        catch (Exception) { }
        L('+', "folder", Paths.Root + ", " + (Os.Drive(Directory.Exists(Paths.Root) ? Paths.Root : "/").AvailableFreeSpace >> 30) + " GB free");
        Console.Out.WriteLine(bad == 0 ? "It can work here." : bad + " thing" + (bad == 1 ? "" : "s") + " in the way."); return bad == 0 ? 0 : 1;
    }
}
