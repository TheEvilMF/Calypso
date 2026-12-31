// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Globalization;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>GameBanana's own button "1-Click Install": it opens  calypso-tm:https://gamebanana.com/mmdl/FILE,Mod,MOD  , Windows or the Linux desktop starts Calypso with it, and the page MODS asks whether he wants that mod.
/// Only the two numbers are taken; the address in it is thrown away, everything else is asked from GameBanana and judged as always. Any website can fire such a link, so nothing is ever loaded without his yes.
/// Off until GameBanana has put Calypso among its programs. To switch it on: On = true; the name calypso-tm has to be made known at the start (HKCU\Software\Classes; on Linux a .desktop file with
/// x-scheme-handler/calypso-tm) and taken away by the uninstaller: neither is written yet.</summary>
public static partial class ModLink
{
#if UPDATE_TEST
    public static readonly bool On = true;
#else
    public static readonly bool On = false;
#endif
    [GeneratedRegex(@"\Acalypso-tm:https://gamebanana\.com/mmdl/([0-9]{1,9}),Mod,([0-9]{1,9})\z", RegexOptions.CultureInvariant)] private static partial Regex Form();
    static string Note => Path.Combine(Mods.Dir, "_hand", "link.txt");

    public static bool Is(string arg) => arg.StartsWith("calypso-tm:", StringComparison.OrdinalIgnoreCase);
    /// <summary>From the command line. It is put down for the window that is open, or for the one that opens now.</summary>
    public static void Take(string arg)
    {
        if (!On || Read(arg) is not { } l) { Log.Write("mods: a link that is left out"); return; }
        try { Directory.CreateDirectory(Path.GetDirectoryName(Note)!); SafeFile.Write(Note, System.Text.Encoding.ASCII.GetBytes(l.Mod.ToString(CultureInfo.InvariantCulture) + " " + l.File.ToString(CultureInfo.InvariantCulture))); Log.Write("mods: a link to " + l.Mod); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: the link: " + e.Message); }
    }
    public static (int Mod, int File)? Read(string arg) => arg.Length <= 100 && Form().Match(arg) is { Success: true } m ? (Number(m.Groups[2].Value), Number(m.Groups[1].Value)) is (> 0, > 0) l ? l : null : null;
    static int Number(string s) => int.Parse(s, NumberStyles.None, CultureInfo.InvariantCulture);

    /// <summary>The one that waits, once. Older than five minutes: forgotten.</summary>
    public static (int Mod, int File)? Waiting()
    {
        try
        {
            if (!On || !File.Exists(Note)) return null; var fresh = DateTime.UtcNow - File.GetLastWriteTimeUtc(Note) < TimeSpan.FromMinutes(5); var w = new FileInfo(Note).Length < 40 ? File.ReadAllText(Note).Split(' ') : []; File.Delete(Note);
            return fresh && w.Length == 2 && int.TryParse(w[0], NumberStyles.None, CultureInfo.InvariantCulture, out var m) && int.TryParse(w[1], NumberStyles.None, CultureInfo.InvariantCulture, out var f) ? (m, f) : null;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return null; }
    }
}
