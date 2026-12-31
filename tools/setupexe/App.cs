// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows;
using Microsoft.Win32;

[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8", FrameworkDisplayName = ".NET Framework 4.8")]      // (sharp on every monitor, long paths: what WPF does since then; it is part of every Windows Calypso runs on)

namespace CalypsoSetup
{
    /// <summary>Calypso-Setup.exe and Uninstall.exe: one program (tools\make_setup.py builds it and hangs the package on it). A player only double-clicks. Tests (tools\test_setup.py):
    ///   --test           no desktop icon, no Start menu entry, no entry in Windows' list, no launcher at the end
    ///   --name "..."     the three entries under this name, and no launcher at the end
    ///   --quiet --to "folder" [--uninstall] [--with saves,designs,own,game]      without a window; code 0: done, 1: not
    ///   --shot "folder"  draws every page into .png files there; nothing is shown
    ///   --hidden         the real window, but beside the screen, and its red button is pressed until it closes (with --test)
    ///   --log "file"</summary>
    public static class App
    {
        public static bool Test, Named, Hidden; public static string Name = "Calypso";
        const string Key = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\", Page = "https://github.com/TheEvilMF/Calypso";

        [STAThread]
        public static int Main(string[] args)
        {
            string to = null, shot = null, with = "", from = null; bool quiet = false, remove = false;
            for (int i = 0; i < args.Length; i++)
            {
                Func<string> next = () => i + 1 < args.Length ? args[++i] : "";
                switch (args[i]) { case "--test": Test = true; break; case "--name": Name = next(); Named = true; break; case "--quiet": quiet = true; break; case "--hidden": Hidden = Test = true; break; case "--to": to = next(); break; case "--uninstall": remove = true; break;
                    case "--with": with = next(); break; case "--shot": shot = Path.GetFullPath(next()); break; case "--log": Log.File = Path.GetFullPath(next()); break; case "--from": from = next(); break; }
            }
            AppDomain.CurrentDomain.UnhandledException += (_, e) => Log.Write("unhandled: " + e.ExceptionObject);
            Package p = null; Trouble no = null; try { p = Package.Open(); remove |= p.Uninstaller; } catch (Trouble t) { no = t; }
            if (remove && no == null && from == null && shot == null) return Elsewhere(args);
            if (from != null) to = from;
            if (quiet)
            {
                try
                {
                    if (no != null) throw no; if (string.IsNullOrEmpty(to)) throw new Trouble("No folder", "--to is missing.");
                    if (remove) Uninstall.Run(Place.Clean(to), with.Split(','), (x, s) => { }); else Install.Run(p, Place.Clean(to), (x, s) => { }, CancellationToken.None);
                    if (from != null) Gone(); return 0;
                }
                catch (Trouble t) { Log.Write("TROUBLE " + t.Head + ": " + t.Message); if (from != null) Gone(); return 1; }
            }
            if (shot != null) { if (remove) Window.Pictures(p, to, shot); else Window.Pictures(p, no, to, shot); return 0; }
            bool mine; using (var one = new Mutex(true, @"Local\Calypso.Setup" + (Test ? ".Test" : ""), out mine))
            {
                if (!mine) { Win.Forward("Calypso Setup"); return 0; }
                new Application { ShutdownMode = ShutdownMode.OnMainWindowClose }.Run(new Window(p, no, remove, to));
            }
            if (from != null) Gone(); return 0;
        }

        /// <summary>Uninstall.exe cannot take its own folder away: a copy of it in Windows' folder for such things does.</summary>
        static int Elsewhere(string[] args)
        {
            var dir = Path.Combine(Path.GetTempPath(), "calypso-uninstall-" + Process.GetCurrentProcess().Id); var to = Path.Combine(dir, "Uninstall.exe");
            try
            {
                Directory.CreateDirectory(dir); File.Copy(Package.Me, to, true); var home = Path.GetDirectoryName(Package.Me); int i = Array.IndexOf(args, "--to"); if (i >= 0 && i + 1 < args.Length) home = args[i + 1];
                Process.Start(new ProcessStartInfo(to, string.Join(" ", args.Concat(new[] { "--from", Place.Clean(home) }).Select(Quote))) { UseShellExecute = false, WorkingDirectory = dir }); return 0;
            }
            catch (Exception e) { Log.Write(e.ToString()); MessageBox.Show("Windows did not let it start: " + e.Message, "Calypso", MessageBoxButton.OK, MessageBoxImage.Error); return 1; }
        }
        static string Quote(string a) { return "\"" + a.TrimEnd('\\').Replace("\"", "") + "\""; }
        /// <summary>The copy goes, too, a moment after it has ended.</summary>
        static void Gone()
        {
            var d = Path.GetDirectoryName(Package.Me); if (!Path.GetFileName(d).StartsWith("calypso-uninstall-", StringComparison.OrdinalIgnoreCase)) return;
            try { Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "cmd.exe"), "/d /c \"ping -n 3 127.0.0.1 >nul & rmdir /s /q \"" + d + "\"\"") { UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = Path.GetTempPath() }); } catch (Exception e) { Log.Write(e.Message); }
        }

        // ---------------- what Windows knows of it ----------------
        static string DesktopIcon { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), Name + ".lnk"); } }
        static string MenuIcon { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), Name + ".lnk"); } }
        /// <summary>The folder Calypso was put into the last time, as long as it is there.</summary>
        public static string Known()
        {
            if (Test) return null;
            try { using (var k = Registry.CurrentUser.OpenSubKey(Key + Name)) { var d = k == null ? null : k.GetValue("InstallLocation") as string; return !string.IsNullOrEmpty(d) && Place.Release(d) != null ? Place.Clean(d) : null; } } catch (Exception) { return null; }
        }
        public static string Usual { get { return Known() ?? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Calypso"); } }
        public static void Register(Package p, string dir)
        {
            if (Test) return; var exe = Path.Combine(dir, "Calypso.exe"); var here = false;
            try
            {
                using (var k = Registry.CurrentUser.CreateSubKey(Key + Name))
                {
                    here = k.GetValue("InstallLocation") as string == dir; var un = "\"" + Path.Combine(dir, "Uninstall.exe") + "\"" + (Named ? " --name \"" + Name + "\"" : "");
                    k.SetValue("DisplayName", Name); k.SetValue("DisplayVersion", p.Version); k.SetValue("Publisher", "Calypso"); k.SetValue("DisplayIcon", exe); k.SetValue("InstallLocation", dir); k.SetValue("InstallDate", DateTime.Now.ToString("yyyyMMdd")); k.SetValue("URLInfoAbout", Page);
                    k.SetValue("UninstallString", un); k.SetValue("QuietUninstallString", un + " --quiet"); k.SetValue("EstimatedSize", (int)(p.Bytes / 1024), RegistryValueKind.DWord); k.SetValue("NoModify", 1, RegistryValueKind.DWord); k.SetValue("NoRepair", 1, RegistryValueKind.DWord);
                }
            }
            catch (Exception e) { Log.Write("Windows' list: " + e.Message); }
            try { Win.Shortcut(MenuIcon, exe, dir); } catch (Exception e) { Log.Write("Start menu: " + e.Message); }
            try { if (!here || File.Exists(DesktopIcon)) Win.Shortcut(DesktopIcon, exe, dir); } catch (Exception e) { Log.Write("desktop: " + e.Message); }      // (renewed: an icon he has thrown away stays away)
        }
        public static void Unregister(string dir)
        {
            if (Test) return;
            foreach (var l in new[] { DesktopIcon, MenuIcon }) try { if (File.Exists(l) && string.Equals(Win.Target(l), Path.Combine(dir, "Calypso.exe"), StringComparison.OrdinalIgnoreCase)) File.Delete(l); } catch (Exception e) { Log.Write(e.Message); }
            try { bool mine; using (var k = Registry.CurrentUser.OpenSubKey(Key + Name)) mine = k != null && string.Equals(k.GetValue("InstallLocation") as string, dir, StringComparison.OrdinalIgnoreCase); if (mine) Registry.CurrentUser.DeleteSubKeyTree(Key + Name, false); } catch (Exception e) { Log.Write(e.Message); }
            if (!Named) try { Place.Delete(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Calypso", "WebView2")); Directory.Delete(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Calypso")); } catch (Exception e) { Log.Write(e.Message); }      // what the launcher's page keeps
        }
        public static bool Start(string dir)
        {
            if (Test || Named) return true;
            try { Process.Start(new ProcessStartInfo(Path.Combine(dir, "Calypso.exe")) { WorkingDirectory = dir, UseShellExecute = false }); return true; } catch (Exception e) { Log.Write("Calypso does not start: " + e.Message); return false; }
        }
        public static Stream Part(string name) { return Assembly.GetExecutingAssembly().GetManifestResourceStream(name); }
    }

    public static class Win
    {
        [DllImport("kernel32")] static extern IntPtr OpenProcess(int access, bool inherit, int pid);
        [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);
        [DllImport("kernel32", CharSet = CharSet.Unicode)] static extern bool QueryFullProcessImageName(IntPtr h, int flags, StringBuilder name, ref int n);
        [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr FindWindow(string cls, string title);
        [DllImport("user32")] static extern bool SetForegroundWindow(IntPtr h);
        [DllImport("user32")] static extern bool ShowWindow(IntPtr h, int how);
        public static string ImagePath(int pid) { var h = OpenProcess(0x1000, false, pid); if (h == IntPtr.Zero) return null; try { int n = 32000; var b = new StringBuilder(n); return QueryFullProcessImageName(h, 0, b, ref n) ? b.ToString() : null; } finally { CloseHandle(h); } }
        public static void Forward(string title) { var h = FindWindow(null, title); if (h != IntPtr.Zero) { ShowWindow(h, 9); SetForegroundWindow(h); } }

        // ---------------- .lnk files (not through Windows' script host: that one cannot write foreign letters) ----------------
        [ComImport, Guid("00021401-0000-0000-C000-000000000046")] class ShellLink { }
        [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("000214F9-0000-0000-C000-000000000046")]
        interface IShellLinkW
        {
            void GetPath([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder f, int n, IntPtr fd, int flags); void GetIDList(out IntPtr p); void SetIDList(IntPtr p);
            void GetDescription([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder s, int n); void SetDescription([MarshalAs(UnmanagedType.LPWStr)] string s);
            void GetWorkingDirectory([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder s, int n); void SetWorkingDirectory([MarshalAs(UnmanagedType.LPWStr)] string s);
            void GetArguments([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder s, int n); void SetArguments([MarshalAs(UnmanagedType.LPWStr)] string s);
            void GetHotkey(out short k); void SetHotkey(short k); void GetShowCmd(out int c); void SetShowCmd(int c);
            void GetIconLocation([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder s, int n, out int i); void SetIconLocation([MarshalAs(UnmanagedType.LPWStr)] string s, int i);
            void SetRelativePath([MarshalAs(UnmanagedType.LPWStr)] string s, int r); void Resolve(IntPtr w, int flags); void SetPath([MarshalAs(UnmanagedType.LPWStr)] string s);
        }
        public static void Shortcut(string at, string exe, string dir)
        {
            var l = (IShellLinkW)new ShellLink(); l.SetPath(exe); l.SetWorkingDirectory(dir); l.SetIconLocation(exe, 0); l.SetDescription("Twisted Metal (2012) on your PC");
            Directory.CreateDirectory(Path.GetDirectoryName(at)); ((System.Runtime.InteropServices.ComTypes.IPersistFile)l).Save(at, true); Marshal.FinalReleaseComObject(l);
        }
        public static string Target(string at) { var l = (IShellLinkW)new ShellLink(); ((System.Runtime.InteropServices.ComTypes.IPersistFile)l).Load(at, 0); var b = new StringBuilder(1024); l.GetPath(b, b.Capacity, IntPtr.Zero, 0); Marshal.FinalReleaseComObject(l); return b.ToString(); }

        // ---------------- Windows' own window for a folder ----------------
        [ComImport, Guid("DC1C5A9C-E88A-4dde-A5A1-60F82A20AEF7")] class FileOpenDialog { }
        [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE")]
        interface IShellItem { void BindToHandler(IntPtr a, ref Guid b, ref Guid c, out IntPtr d); void GetParent(out IShellItem p); void GetDisplayName(uint kind, [MarshalAs(UnmanagedType.LPWStr)] out string s); void GetAttributes(uint m, out uint a); void Compare(IShellItem i, uint h, out int o); }
        [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("42F85136-DB7E-439C-85F1-E4075D135FC8")]
        interface IFileDialog
        {
            [PreserveSig] int Show(IntPtr owner); void SetFileTypes(uint n, IntPtr t); void SetFileTypeIndex(uint i); void GetFileTypeIndex(out uint i); void Advise(IntPtr e, out uint c); void Unadvise(uint c);
            void SetOptions(uint o); void GetOptions(out uint o); void SetDefaultFolder(IShellItem i); void SetFolder(IShellItem i); void GetFolder(out IShellItem i); void GetCurrentSelection(out IShellItem i);
            void SetFileName([MarshalAs(UnmanagedType.LPWStr)] string s); void GetFileName([MarshalAs(UnmanagedType.LPWStr)] out string s); void SetTitle([MarshalAs(UnmanagedType.LPWStr)] string s); void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)] string s);
            void SetFileNameLabel([MarshalAs(UnmanagedType.LPWStr)] string s); void GetResult(out IShellItem i);
        }
        [DllImport("shell32", CharSet = CharSet.Unicode, PreserveSig = false)] static extern void SHCreateItemFromParsingName(string path, IntPtr c, ref Guid id, out IShellItem i);
        public static string Folder(IntPtr owner, string at)
        {
            var d = (IFileDialog)new FileOpenDialog(); uint o; d.GetOptions(out o); d.SetOptions(o | 0x20 /* folders */ | 0x40 /* real ones */); d.SetTitle("Where shall Calypso go?"); d.SetOkButtonLabel("Take this folder");
            while (at != null && !Directory.Exists(at)) at = Path.GetDirectoryName(at);
            try { if (at != null) { var id = typeof(IShellItem).GUID; IShellItem i; SHCreateItemFromParsingName(at, IntPtr.Zero, ref id, out i); d.SetFolder(i); } } catch (Exception) { }
            if (d.Show(owner) != 0) return null; IShellItem r; d.GetResult(out r); string s; r.GetDisplayName(0x80058000, out s); return s;
        }
    }
}
