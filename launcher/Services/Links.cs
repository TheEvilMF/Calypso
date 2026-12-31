// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace Calypso;

/// <summary>A second name for a file, a folder that stands for another one, and a way to clear a folder away that ends at such a link and never goes through it (ModHouse.cs: behind one of them lies the player's disc).</summary>
public static class Links
{
#if UPDATE_TEST
    static bool None => Environment.GetEnvironmentVariable("CALYPSO_NO_LINKS") == "1";      // (a drive without them)
#else
    const bool None = false;
#endif
    /// <summary>The same file under a second name, on the same drive. What is written into one is in the other.</summary>
    public static void Hard(string from, string to)
    {
        if (None) throw new IOException("no links in this test");
#if LINUX
        if (link(from, to) != 0) throw new IOException(to + ": no second name for a file, error " + Marshal.GetLastPInvokeError());
#else
        if (!CreateHardLink(Long(to), Long(from), IntPtr.Zero)) throw Failed(to + ": no second name for a file");
#endif
    }

    /// <summary>A folder that is another one. (Windows: a junction, no right of an administrator is needed for it.)</summary>
    public static void Folder(string at, string target)
    {
        if (None) throw new IOException("no links in this test"); target = Path.TrimEndingDirectorySeparator(Path.GetFullPath(target));
#if LINUX
        Directory.CreateSymbolicLink(at, target);
#else
        if (target.StartsWith(@"\\", StringComparison.Ordinal)) throw new IOException(target + " is no drive of this PC"); Directory.CreateDirectory(at);
        try
        {
            using var h = CreateFile(Long(at), 0x40000000, 7, IntPtr.Zero, 3, 0x02200000, IntPtr.Zero); if (h.IsInvalid) throw Failed(at);
            byte[] to = Encoding.Unicode.GetBytes(@"\??\" + target), show = Encoding.Unicode.GetBytes(target); var b = new byte[16 + to.Length + 2 + show.Length + 2];
            BitConverter.TryWriteBytes(b.AsSpan(0), 0xA0000003u); BitConverter.TryWriteBytes(b.AsSpan(4), (ushort)(b.Length - 8));
            BitConverter.TryWriteBytes(b.AsSpan(10), (ushort)to.Length); BitConverter.TryWriteBytes(b.AsSpan(12), (ushort)(to.Length + 2)); BitConverter.TryWriteBytes(b.AsSpan(14), (ushort)show.Length);
            to.CopyTo(b, 16); show.CopyTo(b, 16 + to.Length + 2);
            if (!DeviceIoControl(h, 0x000900A4, b, b.Length, IntPtr.Zero, 0, out _, IntPtr.Zero)) throw Failed(at + ": no link to a folder");
        }
        catch { Directory.Delete(at); throw; }
#endif
    }

    public static bool Is(string path) { try { return (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0; } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return false; } }
    /// <summary>Does this link lead there?</summary>
    public static bool To(string at, string target) => Is(at) && new DirectoryInfo(at).LinkTarget is { } t && Path.TrimEndingDirectorySeparator(t).Equals(Path.TrimEndingDirectorySeparator(Path.GetFullPath(target)), Os.Linux ? StringComparison.Ordinal : StringComparison.OrdinalIgnoreCase);

    /// <summary>A folder and all that is in it goes. A link in it goes as a link: nothing behind it is looked at.</summary>
    public static void Clear(string dir)
    {
        var d = new DirectoryInfo(dir); if (Is(dir)) { d.Delete(); return; } if (!d.Exists) return;
        foreach (var x in d.GetFileSystemInfos())
            if (x is DirectoryInfo s) { if ((x.Attributes & FileAttributes.ReparsePoint) != 0) s.Delete(); else Clear(x.FullName); }
            else { if (!Os.Linux && (x.Attributes & FileAttributes.ReadOnly) != 0) x.Attributes = FileAttributes.Normal; x.Delete(); }
        if ((d.Attributes & FileAttributes.ReadOnly) != 0 && !Os.Linux) d.Attributes = FileAttributes.Directory; d.Delete();
    }
    /// <summary>The same with patience: a virus scanner or an open window of Windows' own may hold something for a moment. False: something is still held.</summary>
    public static bool Gone(string dir) { for (int i = 0; ; i++) try { Clear(dir); return true; } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { if (i == 5) { Log.Write("mods: " + e.Message); return false; } Thread.Sleep(200); } }

    /// <summary>Every file below a folder, "/" between the names, without going through a link.</summary>
    public static IEnumerable<(string Name, FileInfo File)> Below(string dir, string before = "")
    {
        var d = new DirectoryInfo(dir); if (!d.Exists) yield break;
        foreach (var x in d.EnumerateFileSystemInfos())
            if (x is FileInfo f) yield return (before + f.Name, f); else if ((x.Attributes & FileAttributes.ReparsePoint) == 0) foreach (var y in Below(x.FullName, before + x.Name + "/")) yield return y;
    }

    /// <summary>A folder's name as Windows itself has it: what a running program says of its file, and what the makers' own checks compare with.</summary>
    public static string Real(string dir)
    {
#if !LINUX
        using var h = CreateFile(Long(dir), 0, 7, IntPtr.Zero, 3, 0x02000000, IntPtr.Zero); var b = new char[2048];
        if (!h.IsInvalid && GetFinalPathNameByHandle(h, b, b.Length, 0) is > 0 and < 2048 and var n) { var s = new string(b, 0, n); if (s.StartsWith(@"\\?\", StringComparison.Ordinal) && !s.StartsWith(@"\\?\UNC\", StringComparison.Ordinal)) return s[4..]; }
#endif
        return Path.GetFullPath(dir);
    }

#if LINUX
    [DllImport("libc", SetLastError = true, CharSet = CharSet.Ansi)] static extern int link([MarshalAs(UnmanagedType.LPUTF8Str)] string from, [MarshalAs(UnmanagedType.LPUTF8Str)] string to);
#else
    static IOException Failed(string what) { int e = Marshal.GetLastPInvokeError(); return new IOException(what + ": " + new Win32Exception(e).Message, unchecked((int)0x80070000) | e); }
    static string Long(string p) => p.StartsWith(@"\\", StringComparison.Ordinal) ? p : @"\\?\" + Path.GetFullPath(p);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] [return: MarshalAs(UnmanagedType.Bool)] static extern bool CreateHardLink(string at, string from, IntPtr none);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] static extern SafeFileHandle CreateFile(string name, uint access, uint share, IntPtr sa, uint how, uint flags, IntPtr template);
    [DllImport("kernel32", SetLastError = true)] [return: MarshalAs(UnmanagedType.Bool)] static extern bool DeviceIoControl(SafeFileHandle h, uint code, byte[] b, int n, IntPtr o, int on, out int got, IntPtr overlapped);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] static extern int GetFinalPathNameByHandle(SafeFileHandle h, [Out] char[] b, int n, uint flags);
#endif
}
