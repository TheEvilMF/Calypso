// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
namespace Calypso;

/// <summary>
/// Where everything is. The launcher lives inside the project folder (the folder that holds play.bat) and reads
/// the player's own game files from there at run time; nothing of the game is shipped with it.
/// </summary>
public static class Paths
{
    /// <summary>host[:port] of Calypso's own server for online play (server\; on the box since 2026-12-23). "" = there is none: the launcher and the
    /// game's online pages then say so, unless the player names a server in the settings.</summary>
    public const string OnlineServer = "57.129.104.146";

    /// <summary>Where new versions of Calypso lie: "https://.../", with update-list.txt and its packs right in it (tools\update_list.py). "" = nothing is asked and nothing is shown.</summary>
    public const string UpdateServer = "https://github.com/TheEvilMF/Calypso/releases/latest/download/";
    /// <summary>The public half of the key every version is signed with (tools\update_list.py newkey prints it). "" = no updates. The private half lies nowhere in our folders.</summary>
    public const string UpdateKey = "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEo8NuBCFj9GMMP6M5O0ECoUlV+lnXbE6H9fdBuAFaeSCcUTBFEnRUo71ctxH7UVa+9doiMzVzNWG+ahE2fp0/og==";

    static string? root, designs;

    /// <summary>A player's Calypso (tools\make_release.py): engine\release.json beside Calypso.exe, no play.bat. Everything of ours is in engine\, everything of his beside it.</summary>
    public static bool Player => player ??= File.Exists(Path.Combine(Root, "engine", "release.json")) && !File.Exists(Path.Combine(Root, "play.bat"));
    static bool? player;
    static string Engine(params string[] p) => Path.Combine(p.Prepend(Path.Combine(Root, "engine")).ToArray());

    /// <summary>The project root: the folder that holds play.bat, found by walking up from the launcher's own
    /// folder. The environment variable CALYPSO_ROOT overrides it. Not found: the launcher's own folder.
    /// Never ends with a separator (except for a bare drive root such as "E:\").</summary>
    public static string Root => root ??= FindRoot();

    /// <summary>The player's extracted disc: Root\game\disc\PS3_GAME. Null while it is missing (no USRDIR in it),
    /// which is when the launcher shows its first-run page. Looked up on every call, so files copied in while the
    /// launcher is open are seen.</summary>
    public static string? DiscRoot
    {
        get
        {
            var d = Path.Combine(Root, "game", "disc", "PS3_GAME");
            return Directory.Exists(Path.Combine(d, "USRDIR")) ? d : null;
        }
    }

    /// <summary>The folder above PS3_GAME, what the game sees as its disc (play.bat: PS3_VFS_ROOT).</summary>
    public static string VfsRoot => Path.Combine(Root, "game", "disc");

    /// <summary>The game program, as play.bat picks it: the Rust build, or the C++ reference build when the Rust
    /// one is not there. The path is returned even when neither exists (check File.Exists for "built").</summary>
    public static string GameExe => GameExeFor("rust");

    /// <summary>The Rust build of the game code (play.bat's default).</summary>
    public static string RustExe => Player ? Engine("TwistedMetal.exe") : Path.Combine(Root, "twistedmetal", "build-rust", "twistedmetal.exe");

    /// <summary>The C++ reference build (play.bat ref).</summary>
    public static string RefExe => Path.Combine(Root, "twistedmetal", "build", "twistedmetal.exe");

    /// <summary>The small program that knows this PC (twistedmetal\src\calypso_pc.cpp): beside Calypso.exe where a player
    /// has it, else where the game's build puts it.</summary>
    public static string PcTool
    {
        get
        {
            var here = Path.Combine(AppContext.BaseDirectory, "calypso_pc.exe");
            return File.Exists(here) ? here : Player ? Engine("calypso_pc.exe") : Path.Combine(Root, "twistedmetal", "build-rust", "calypso_pc.exe");
        }
    }

    /// <summary>The exe for a build choice ("rust" or "ref"), with play.bat's fallback: a missing exe falls back to
    /// the reference build. A player has only the one: "ref" is where the "Install ..." files of some mods put their own program, and after an update PLAY would go on starting that old one.</summary>
    public static string GameExeFor(string? build)
    {
        var exe = !Player && string.Equals(build, "ref", StringComparison.OrdinalIgnoreCase) ? RefExe : RustExe;
        return File.Exists(exe) || Player ? exe : RefExe;
    }

    /// <summary>The game's executable image the program is started with (play.bat's one argument): the game updated to
    /// 1.06, the only version (its files: the disc plus the official updates in game\disc\game\BCUS98106).</summary>
    public static string Eboot => Player ? Path.Combine(Root, "game", "program", "EBOOT.ELF") : Path.Combine(Root, "twistedmetal", "input", "EBOOT.ELF");

    /// <summary>The program and the game files a build choice runs with (every build plays 1.06).</summary>
    public static string EbootFor(string? build) => Eboot;
    public static string VfsRootFor(string? build) => VfsRoot;

    /// <summary>The launcher's settings: Root\Calypso.json.</summary>
    public static string SettingsFile => Path.Combine(Root, "Calypso.json");

    /// <summary>The old Rust launcher's settings (TwistedMetal.cfg), read once when Calypso.json does not exist yet.</summary>
    public static string LegacySettingsFile => Path.Combine(Root, "TwistedMetal.cfg");

    /// <summary>The folder the game runs in, with its logs: Root\runs\play.</summary>
    public static string RunDir => Player ? Path.Combine(Root, "logs") : Path.Combine(Root, "runs", "play");

    /// <summary>The game's standard output (runs\play\out.txt).</summary>
    public static string OutLog => Path.Combine(RunDir, "out.txt");

    /// <summary>The game's standard error (runs\play\err.txt).</summary>
    public static string ErrLog => Path.Combine(RunDir, "err.txt");

    /// <summary>The logs of the last game that crashed (runs\play\crash), kept while newer games write theirs.</summary>
    public static string CrashDir => Path.Combine(RunDir, "crash");

    /// <summary>What the Evil HD bake after a game prints (runs\play\evilhd.txt; play.bat showed it in its console).</summary>
    public static string BakeLog => Path.Combine(RunDir, "evilhd.txt");

    /// <summary>Saves and trophies (play.bat: PS3_GAMEDATA_ROOT).</summary>
    public static string SavesDir => Path.Combine(Root, "saves");

    /// <summary>The one shader cache every build shares (play.bat: RSX_SHADER_CACHE_DIR).</summary>
    public static string ShaderCacheDir => Path.Combine(Root, "cache", "shaders");

    /// <summary>The controller settings next to play.bat (PAD_CONFIG). Set for the game even when the file is not there.</summary>
    public static string InputConfig => Path.Combine(Root, "input.cfg");
    /// <summary>The control layout picked in the game, written by the game beside input.cfg.</summary>
    public static string InputLayout => Path.Combine(Root, "input_layout.txt");

    /// <summary>The commented template input.cfg starts from (every setting, all commented out).</summary>
    public static string InputConfigExample => Path.Combine(Root, "input.cfg.example");

    /// <summary>The Evil HD pack: the game's textures redrawn on this PC (play.bat hd: LD_EVIL_HD).</summary>
    public static string EvilHdPack => Path.Combine(Root, "evilhd", "pack");

    /// <summary>Textures the pack does not have yet, saved while playing (LD_TEX_DUMP) and made after the game closes.</summary>
    public static string EvilHdNew => Path.Combine(Root, "evilhd", "new");

    /// <summary>evilhd.exe's scratch folder (its --work default, pack\_work): x4\ fills with one PNG per texture as
    /// Real-ESRGAN works through them, which is how the launcher shows a bake's progress.</summary>
    public static string EvilHdWork => Path.Combine(EvilHdPack, "_work");

    /// <summary>The tool that makes the pack from evilhd\new.</summary>
    public static string EvilHdTool => Player ? Engine("evilhd", "evilhd.exe") : Path.Combine(Root, "tools", "evilhd", "evilhd.exe");

    /// <summary>The upscaler evilhd.exe runs (--esrgan).</summary>
    public static string EsrganExe => Player ? Engine("evilhd", "realesrgan", "realesrgan-ncnn-vulkan.exe") : Path.Combine(Root, "tools", "realesrgan", "realesrgan-ncnn-vulkan.exe");

    /// <summary>The player's official updates, extracted (one folder per version: v0101, v0102 ...). Not used by the
    /// game yet.</summary>
    public static string UpdatesDir => Path.Combine(Root, "updates", "extract");

    /// <summary>The player's own paint jobs and what he put on his cars (PaintStore.cs); the game reads them there, too.
    /// CALYPSO_DESIGNS, tests only: another folder, the one a test copy of the game reads.</summary>
    public static string DesignsDir => designs ??=
        Environment.GetEnvironmentVariable("CALYPSO_DESIGNS") is { Length: > 0 } d ? Path.GetFullPath(d) : Path.Combine(Root, "designs");

    /// <summary>The files of the new cars, where the game finds them, too: newcars\ (with its stamp) beside the
    /// program or up to five folders above it. Null: a Calypso without them. TM_NEWCARS_DIR, tests only: another folder.</summary>
    public static string? NewCarsDir
    {
        get
        {
            if (Environment.GetEnvironmentVariable("TM_NEWCARS_DIR") is { Length: > 0 } e) return e;
            var at = Path.GetDirectoryName(GameExe);
            for (int i = 0; i < 5 && at != null; i++, at = Path.GetDirectoryName(at))
                if (File.Exists(Path.Combine(at, "newcars", "newcars.stamp"))) return Path.Combine(at, "newcars");
            return null;
        }
    }

    static string FindRoot()
    {
        var env = Environment.GetEnvironmentVariable("CALYPSO_ROOT");
        if (!string.IsNullOrWhiteSpace(env))
        {
            try { return Clean(Path.GetFullPath(env.Trim().Trim('"'))); }
            catch (Exception) { /* not a usable path: look for play.bat instead */ }
        }
        for (var d = new DirectoryInfo(AppContext.BaseDirectory); d != null; d = d.Parent)
        {
            try
            {
                if (File.Exists(Path.Combine(d.FullName, "play.bat")) || File.Exists(Path.Combine(d.FullName, "engine", "release.json"))) return Clean(d.FullName);
            }
            catch (Exception) { /* an unreadable folder on the way up: keep going */ }
        }
        return Clean(AppContext.BaseDirectory);
    }

    static string Clean(string p) => Path.TrimEndingDirectorySeparator(p);
}
