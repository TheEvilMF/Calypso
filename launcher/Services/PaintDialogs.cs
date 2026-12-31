// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Runtime.InteropServices;
using System.Text;

namespace Calypso;

/// <summary>The Paint Shop and Windows: "save as", a picture that is picked and watched from then on (the flat sheet in Photoshop, GIMP or Krita), and the clipboard.</summary>
public static class PaintDialogs
{
    /// <summary>--shot runs: no window of Windows opens and the clipboard stays as it is. This file is "chosen" (CALYPSO_SHOT_FILE); without it the player has closed the window.</summary>
    public static bool Silent { get; set; }
    public static string? SilentFile => Environment.GetEnvironmentVariable("CALYPSO_SHOT_FILE") is { Length: > 0 } f ? f : null;

    static int open;

    /// <summary>Asks where to, then writes. Null: closed without a choice. The calling thread (STA) waits.</summary>
    /// <param name="name">what the page proposes: "Killer Clown.png"</param>
    public static string? SaveAs(IntPtr window, string name, byte[] data)
    {
        name = FileName(name);
        var ext = Path.GetExtension(name);
        var kind = ext switch { ".calypsopaint" => "Paint job", ".png" or ".jpg" => "Picture", _ => throw new PaintException("Calypso does not save this kind of file.") };
        if (Ask(window, true, "Save " + (kind == "Picture" ? "the picture" : "the paint job"), kind + " (*" + ext + ")\0*" + ext + "\0", ext[1..], name) is not { } path) return null;
        try { PaintStore.WriteFile(path, data); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("save as " + path + ": " + e.Message); throw new PaintException(PaintStore.Why(e, path)); }
        return path;
    }

    /// <summary>One file that is there already (PlayerSetup.cs).</summary>
    public static string? OpenFile(IntPtr window, string title, string filter) => Ask(window, false, title, filter, "", "");

    static string? Ask(IntPtr window, bool save, string title, string filter, string ext, string name)
    {
        if (Silent) return SilentFile;
        if (Interlocked.Exchange(ref open, 1) != 0) throw new PaintException("The other window is still open.");
#if LINUX
        try { return Desk.Ask(save, title, filter, name); } finally { Volatile.Write(ref open, 0); }
#else
        const int Room = 32768;
        var file = Marshal.AllocHGlobal(Room * 2);
        try
        {
            Marshal.Copy((name + "\0").ToCharArray(), 0, file, name.Length + 1);
            var o = new OPENFILENAME
            {
                lStructSize = Marshal.SizeOf<OPENFILENAME>(), hwndOwner = window, lpstrFilter = filter + "\0", nFilterIndex = 1, lpstrFile = file, nMaxFile = Room, lpstrTitle = title, lpstrDefExt = ext,
                // explorer's look, no change of the folder the program stands in, no "read only" box; save: ask before writing over a file; open: only what is there
                Flags = 0x80000 | 0x8 | 0x4 | 0x800 | (save ? 0x2 : 0x1000),
            };
            if (save ? GetSaveFileName(ref o) : GetOpenFileName(ref o)) return Marshal.PtrToStringUni(file);
            int why = CommDlgExtendedError();
            if (why != 0) { Log.Write("file window: error 0x" + why.ToString("x")); throw new PaintException("Windows could not open its file window."); }
            return null;
        }
        finally { Marshal.FreeHGlobal(file); Volatile.Write(ref open, 0); }
#endif
    }

    /// <summary>A name the page proposes, without anything that leads into another folder or that Windows does not take.</summary>
    public static string FileName(string name)
    {
        var ext = Path.GetExtension(name).ToLowerInvariant();
        var bad = Path.GetInvalidFileNameChars();
        var stem = new string(name[..^ext.Length].Select(c => bad.Contains(c) ? ' ' : c).ToArray()).Trim(' ', '.');
        if (stem.Length > 80) stem = stem[..80].Trim();
        return (stem.Length == 0 ? "Paint job" : stem) + new string(ext.Where(c => !bad.Contains(c)).ToArray());
    }

    // ---------------- a picture that is watched ----------------
    sealed record Sheet(string Token, string Path, FileWatch Watch);
    static readonly List<Sheet> sheets = new();
    const long MostSheet = 128 << 20;

    /// <summary>A picked picture was saved again (its token). Background thread.</summary>
    public static event Action<string>? SheetChanged;

    /// <summary>Asks for a picture and watches it from now on. Null: closed without a choice. The calling thread (STA) waits.</summary>
    public static (string Token, string Name)? Pick(IntPtr window)
    {
        if (Ask(window, false, "Open a picture", "Pictures (PNG, JPG, WebP)\0*.png;*.jpg;*.jpeg;*.webp\0", "png", "") is not { } path) return null;
        path = Path.GetFullPath(path);
        if (!File.Exists(path)) throw new PaintException("This picture is not there any more.");
        if (Path.GetExtension(path).ToLowerInvariant() is not (".png" or ".jpg" or ".jpeg" or ".webp")) throw new PaintException("Calypso takes PNG, JPG and WebP pictures.");
        if (new FileInfo(path).Length > MostSheet) throw new PaintException("This picture is too large (128 MB at most).");
        var token = PaintStore.NewId();
        lock (sheets)
        {
            sheets.Add(new(token, path, new FileWatch(path, () => SheetChanged?.Invoke(token))));
            if (sheets.Count > 8) { sheets[0].Watch.Dispose(); sheets.RemoveAt(0); }
        }
        return (token, Path.GetFileName(path));
    }

    /// <summary>The picture as it is now (https://disc.calypso/designs/sheet/{token}).</summary>
    public static bool TryReadSheet(string token, out byte[] body)
    {
        body = Array.Empty<byte>();
        Sheet? s; lock (sheets) s = sheets.Find(x => x.Token == token);
        if (s == null || !File.Exists(s.Path)) return false;
        using var f = new FileStream(s.Path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
        if (f.Length > MostSheet) return false;
        body = new byte[f.Length]; f.ReadExactly(body);
        return true;
    }

    public static void Stop() { lock (sheets) { foreach (var s in sheets) s.Watch.Dispose(); sheets.Clear(); } }

    // ---------------- the clipboard ----------------
    /// <summary>Copies a picture in three forms: as a file (Discord and Explorer take that one, so a paint card keeps the design it carries), as PNG, and as a plain picture for everything else.
    /// The file lies in designs\clip until the next one is copied.</summary>
    public static void Copy(string name, byte[] png)
    {
        name = FileName(name);
        if (!name.EndsWith(".png", StringComparison.Ordinal)) throw new PaintException("Only a picture can be copied.");
        (int w, int h, byte[] rgba) = Decoded(png);
        var dir = Path.Combine(Paths.DesignsDir, "clip"); var path = Path.Combine(dir, name);
        try
        {
            Directory.CreateDirectory(dir);
            foreach (var old in Directory.GetFiles(dir)) File.Delete(old);
            File.WriteAllBytes(path, png);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { throw new PaintException(PaintStore.Why(e, path)); }
        if (Silent) return;
#if LINUX
        Desk.Copy(path, png);
#else

        var files = new byte[20 + (path.Length + 2) * 2];      // DROPFILES: where the names begin, "wide letters", then the names, each with a 0, and one more 0
        files[0] = 20; files[16] = 1; Encoding.Unicode.GetBytes(path).CopyTo(files, 20);
        var dib = new byte[40 + w * h * 4];                      // BITMAPINFOHEADER, then the lines from the bottom up as B G R A
        BitConverter.TryWriteBytes(dib.AsSpan(0), 40); BitConverter.TryWriteBytes(dib.AsSpan(4), w); BitConverter.TryWriteBytes(dib.AsSpan(8), h); dib[12] = 1; dib[14] = 32; BitConverter.TryWriteBytes(dib.AsSpan(20), w * h * 4);
        for (int y = 0; y < h; y++)
            for (int x = 0, from = y * w * 4, to = 40 + (h - 1 - y) * w * 4; x < w; x++, from += 4, to += 4) { dib[to] = rgba[from + 2]; dib[to + 1] = rgba[from + 1]; dib[to + 2] = rgba[from]; dib[to + 3] = rgba[from + 3]; }

        Exception? error = null;
        var t = new Thread(() => { try { Put((15 /* CF_HDROP */, files), (RegisterClipboardFormat("PNG"), png), (8 /* CF_DIB */, dib)); } catch (Exception e) { error = e; } });
        if (!Os.Linux) t.SetApartmentState(ApartmentState.STA); t.Start(); t.Join();
        if (error != null) { Log.Write("clipboard: " + error.Message); throw new PaintException("Another program holds the clipboard. Try again in a moment."); }
#endif
    }

    static (int, int, byte[]) Decoded(byte[] png)
    {
        try { return Png.Decode(png); }
        catch (Exception e) { Log.Write("clipboard: " + e.Message); throw new PaintException("This picture could not be copied: it is damaged."); }
    }

    static void Put(params (uint Format, byte[] Data)[] forms)
    {
        // the clipboard belongs to a window: one nobody sees, for this moment
        var owner = CreateWindowEx(0, "STATIC", null, 0, 0, 0, 0, 0, new IntPtr(-3) /* HWND_MESSAGE */, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
        try
        {
            for (int i = 0; !OpenClipboard(owner); i++) { if (i == 20) throw new InvalidOperationException("in use, error " + Marshal.GetLastWin32Error()); Thread.Sleep(50); }
            try
            {
                if (!EmptyClipboard()) throw new InvalidOperationException("not emptied, error " + Marshal.GetLastWin32Error());
                foreach (var (format, data) in forms)
                {
                    var m = GlobalAlloc(0x2 /* movable */, (nuint)data.Length); var p = GlobalLock(m);
                    if (p == IntPtr.Zero) throw new OutOfMemoryException();
                    Marshal.Copy(data, 0, p, data.Length); GlobalUnlock(m);
                    if (SetClipboardData(format, m) == IntPtr.Zero) { GlobalFree(m); throw new InvalidOperationException("form " + format + " not taken, error " + Marshal.GetLastWin32Error()); }
                }
            }
            finally { CloseClipboard(); }
        }
        finally { DestroyWindow(owner); }
    }

    // ---------------- Win32 ----------------
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct OPENFILENAME
    {
        public int lStructSize; public IntPtr hwndOwner, hInstance; public string? lpstrFilter; public IntPtr lpstrCustomFilter; public int nMaxCustFilter, nFilterIndex; public IntPtr lpstrFile; public int nMaxFile;
        public IntPtr lpstrFileTitle; public int nMaxFileTitle; public string? lpstrInitialDir, lpstrTitle; public int Flags; public short nFileOffset, nFileExtension; public string? lpstrDefExt;
        public IntPtr lCustData, lpfnHook; public string? lpTemplateName; public IntPtr pvReserved; public int dwReserved, FlagsEx;
    }
    [DllImport("comdlg32", CharSet = CharSet.Unicode)] static extern bool GetSaveFileName(ref OPENFILENAME o);
    [DllImport("comdlg32", CharSet = CharSet.Unicode)] static extern bool GetOpenFileName(ref OPENFILENAME o);
    [DllImport("comdlg32")] static extern int CommDlgExtendedError();
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr CreateWindowEx(uint ex, string cls, string? name, uint style, int x, int y, int w, int h, IntPtr parent, IntPtr menu, IntPtr inst, IntPtr p);
    [DllImport("user32")] static extern bool DestroyWindow(IntPtr h);
    [DllImport("user32", SetLastError = true)] static extern bool OpenClipboard(IntPtr h);
    [DllImport("user32", SetLastError = true)] static extern bool EmptyClipboard();
    [DllImport("user32")] static extern bool CloseClipboard();
    [DllImport("user32", SetLastError = true)] static extern IntPtr SetClipboardData(uint format, IntPtr m);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern uint RegisterClipboardFormat(string name);
    [DllImport("kernel32")] static extern IntPtr GlobalAlloc(uint flags, nuint size);
    [DllImport("kernel32")] static extern IntPtr GlobalLock(IntPtr m);
    [DllImport("kernel32")] static extern bool GlobalUnlock(IntPtr m);
    [DllImport("kernel32")] static extern IntPtr GlobalFree(IntPtr m);
}
