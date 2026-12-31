// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Runtime.InteropServices;
using System.Runtime.Intrinsics.X86;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>Before the first page of a player's Calypso: can it work here at all? (DESIGN.md 9.1.) Everything that would otherwise end half an hour later with a message nobody
/// understands, or not end at all. Takes a few hundredths of a second; what needs the graphics card is asked by calypso_pc.exe when the disc is known (PlayerSetup.Card).</summary>
public static class FirstLook
{
    /// <summary>Null: all is well. Else headline, sentence and, when Windows has a page for it, that page.</summary>
    public static (string Head, string Text, string? Button, string? Page)? Trouble()
    {
#if LINUX
        if (!Paths.Player) return null;
        if (Missing() is { Count: > 0 } lost) return ("PARTS OF CALYPSO ARE MISSING", (lost.Count == 1 ? lost[0] + " is" : lost.Count + " files are") + " gone or damaged. Start the AppImage once more with --repair. Your game and your saves are safe.", null, null);
        if (!Writable()) return ("CALYPSO CANNOT WRITE", "Its folder is " + Paths.Root + ". It has to belong to you.", null, null);
        if (!Avx2.IsSupported || !Fma.IsSupported || !Bmi1.IsSupported || !Bmi2.IsSupported || !Lzcnt.IsSupported) return ("THIS PROCESSOR IS TOO OLD", "The game needs an Intel Core from 2013 or newer, or an AMD Ryzen.", null, null);
        return LinuxStart.Trouble();
#else
        var here = Path.TrimEndingDirectorySeparator(AppContext.BaseDirectory);
        var alone = !File.Exists(Path.Combine(here, "ui", "index.html")) && !File.Exists(Path.Combine(Paths.Root, "play.bat"));
        // Windows shows a zip file as a folder: a program started in it is unpacked alone, into %TEMP%
        if (alone && !File.Exists(Path.Combine(here, "engine", "release.json")) || !File.Exists(Path.Combine(Paths.Root, "play.bat")) && Under(here, Path.GetTempPath()))
            return ("UNZIP CALYPSO FIRST", "It was started from inside the zip file, or without the files beside it. Right-click the zip file, choose \u201cExtract All\u201d, then start Calypso from the new folder.", null, null);
        if (!Paths.Player) return null;                                    // ours, with play.bat
        if (Environment.OSVersion.Version.Build < 19041)
            return ("THIS WINDOWS IS TOO OLD", "Calypso needs Windows 11, or Windows 10 of May 2020 or newer. Windows Update brings the newer one, free of charge.", "Open Windows Update", "ms-settings:windowsupdate");
        if (Missing() is { Count: > 0 } gone)
            return ("PARTS OF CALYPSO ARE MISSING", (gone.Count == 1 ? gone[0] + " is gone or damaged." : gone.Count + " files are gone or damaged, " + gone[0] + " is one of them.") + " A virus scanner may have taken them away. Start Calypso-Setup.exe once more, or unzip Calypso again over this folder. Your game and your saves are safe.", null, null);
        if (Paths.Root.Length > 140 || !Writable())
            return ("CALYPSO CANNOT WORK FROM HERE", "Move the folder Calypso to a place of its own, for example C:\\Games, and start it there.", null, null);
        if (!Avx2.IsSupported || !Fma.IsSupported || !Bmi1.IsSupported || !Bmi2.IsSupported || !Lzcnt.IsSupported)
            return ("THIS PROCESSOR IS TOO OLD", "The game needs an Intel Core from 2013 or newer, or an AMD Ryzen.", null, null);
        if (!NativeLibrary.TryLoad("mfplat.dll", typeof(FirstLook).Assembly, DllImportSearchPath.System32, out _))
            return ("THIS WINDOWS LACKS A PART THE GAME NEEDS", "It is called Media Feature Pack and comes free from Microsoft. Add it under Optional features, restart the PC, then start Calypso again.", "Open the setting", "ms-settings:optionalfeatures");
        return null;
#endif
    }

    static bool Under(string dir, string top) => (dir + "\\").StartsWith(Path.TrimEndingDirectorySeparator(Path.GetFullPath(top)) + "\\", StringComparison.OrdinalIgnoreCase);

    /// <summary>Our own files that are not there or not as long as they were (engine\release.json: every file with its size). The parts of DLSS 5 (engine\wrapper) do not count: a virus scanner
    /// may well take them away, they hook into other programs' code, and without them only DLSS 5 is gone. Its page says so (Wrapper.Gone).</summary>
    static List<string> Missing()
    {
        var gone = new List<string>(); var five = new List<string>();
        try
        {
            foreach (var (name, what) in JsonNode.Parse(File.ReadAllText(Path.Combine(Paths.Root, "engine", "release.json")))!["files"]!.AsObject())
            {
                var f = new FileInfo(Path.Combine(Paths.Root, Os.Native(name)));
                if (!f.Exists || f.Length != what![0]!.GetValue<long>()) (name.StartsWith("engine/wrapper/", StringComparison.OrdinalIgnoreCase) ? five : gone).Add(f.Name);
            }
        }
        catch (Exception e) { Log.Write("release.json: " + e.Message); gone.Add("release.json"); }
        if (five.Count > 0) Log.Write("missing or changed, only DLSS 5 needs it: " + string.Join(", ", five));
        if (gone.Count > 0) Log.Write("missing or changed: " + string.Join(", ", gone.Take(20)));
        return gone;
    }

    static bool Writable()
    {
        var f = Path.Combine(Paths.Root, "calypso-" + Environment.ProcessId + ".tmp");
        try { File.WriteAllText(f, "x"); File.Move(f, f + "2", true); File.Delete(f + "2"); return true; }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("cannot write: " + e.Message); return false; }
    }
}
