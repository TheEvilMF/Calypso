// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Globalization;
using System.Runtime.InteropServices;
using Microsoft.Win32;

namespace Calypso;

/// <summary>While it is in front the game switches off the shortcuts of Windows' Sticky, Filter and Toggle Keys (Shift is
/// turbo, and five presses open Windows' question over the game) and gives them back when it leaves. A game that dies cannot:
/// after every end the shortcuts are what the registry, where the player's own choice is, says.</summary>
public static class KeyHelp
{
    const uint Shortcut = 0x4 | 0x8;               // the shortcut itself and its question: the only bits the game touches

    public static void Restore()
    {
        if (Os.Linux) return;                      // (under Wine they are Wine's own, not the player's)
        One(0x3A, "StickyKeys", 2);
        One(0x32, "Keyboard Response", 6);         // Filter Keys: four times follow the flags
        One(0x34, "ToggleKeys", 2);
    }

    /// <summary>The flags as they should be: everything as it is now, the shortcut as the registry has it.</summary>
    public static uint Wanted(uint now, uint registry) => (now & ~Shortcut) | (registry & Shortcut);

    static void One(uint get, string key, int words)
    {
        try
        {
            if (Registry.GetValue(@"HKEY_CURRENT_USER\Control Panel\Accessibility\" + key, "Flags", null) is not string s ||
                !uint.TryParse(s, NumberStyles.Integer, CultureInfo.InvariantCulture, out var registry)) return;
            var v = new uint[words];               // STICKYKEYS, FILTERKEYS, TOGGLEKEYS: size, flags, ...
            v[0] = (uint)words * 4;
            if (!SystemParametersInfo(get, v[0], v, 0) || Wanted(v[1], registry) == v[1]) return;
            v[1] = Wanted(v[1], registry);
            SystemParametersInfo(get + 1, v[0], v, 0);
        }
        catch (Exception e) { Log.Write(key + ": " + e.Message); }
    }

    [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", ExactSpelling = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    static extern bool SystemParametersInfo(uint action, uint size, [In, Out] uint[] data, uint winIni);
}
