// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Web.Script.Serialization;

namespace CalypsoSetup
{
    /// <summary>What went wrong, in words for the player. Nothing was changed then, or everything was put back.</summary>
    public sealed class Trouble : Exception { public readonly string Head; public Trouble(string head, string text) : base(text) { Head = head; } }

    public static class Log
    {
        public static string File;
        public static void Write(string s) { if (File != null) try { System.IO.File.AppendAllText(File, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n", new UTF8Encoding(false)); } catch (Exception) { } }
    }

    /// <summary>This exe: the program, then the package (a zip with the folder Calypso, or nothing for Uninstall.exe), then 64 bytes: "CALYPSO-SETUP-1\n", the length of the
    /// program, the length of the zip, the SHA-256 of everything before (tools\make_setup.py writes them).</summary>
    public sealed class Package
    {
        public const string Mark = "CALYPSO-SETUP-1\n"; public const int Foot = 64;
        public static readonly string Me = Process.GetCurrentProcess().MainModule.FileName;
        public long Program, Zip; byte[] sum;
        public string Version, Id; public Dictionary<string, KeyValuePair<long, string>> Files; public long Bytes;
        public bool Uninstaller { get { return Zip == 0; } }
        static Trouble Damaged() { return new Trouble("This file is damaged", "Calypso-Setup.exe did not arrive whole. Delete it and download it once more. Nothing on this PC was changed."); }

        public static Package Open()
        {
            var p = new Package();
            using (var f = Read())
            {
                var b = new byte[Foot]; if (f.Length < Foot) throw Damaged(); f.Position = f.Length - Foot; Fill(f, b);
                if (Encoding.ASCII.GetString(b, 0, 16) != Mark) throw Damaged();
                p.Program = BitConverter.ToInt64(b, 16); p.Zip = BitConverter.ToInt64(b, 24); p.sum = b.Skip(32).ToArray();
                if (p.Program <= 0 || p.Zip < 0 || p.Program + p.Zip + Foot != f.Length) throw Damaged();
            }
            if (p.Uninstaller) return p;
            try
            {
                using (var z = p.Unzip()) using (var s = z.GetEntry("Calypso/engine/release.json").Open()) using (var t = new MemoryStream())
                {
                    s.CopyTo(t); var all = t.ToArray(); var o = Json(Encoding.UTF8.GetString(all)); p.Version = (string)o["version"]; p.Id = (string)o["id"]; p.Files = List(o);
                    string sha; using (var h = SHA256.Create()) sha = Hex(h.ComputeHash(all)); p.Files["engine/release.json"] = new KeyValuePair<long, string>(all.Length, sha);
                }
                foreach (var n in p.Files.Keys) if (!Place.Ours(n)) throw new InvalidDataException(n);
                p.Bytes = p.Files.Values.Sum(x => x.Key);
            }
            catch (Exception e) { Log.Write("package: " + e); throw Damaged(); }
            return p;
        }
        static FileStream Read() { return new FileStream(Me, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete, 1 << 20); }
        public static void Fill(Stream s, byte[] b) { for (int at = 0, n; at < b.Length; at += n) if ((n = s.Read(b, at, b.Length - at)) == 0) throw new EndOfStreamException(); }
        public ZipArchive Unzip() { return new ZipArchive(new Part(Read(), Program, Zip), ZipArchiveMode.Read); }
        public static string Hex(byte[] b) { return string.Concat(b.Select(x => x.ToString("x2"))); }
        public static Dictionary<string, object> Json(string s) { return (Dictionary<string, object>)new JavaScriptSerializer { MaxJsonLength = 64 << 20 }.DeserializeObject(s); }
        public static Dictionary<string, KeyValuePair<long, string>> List(Dictionary<string, object> release)
        {
            var r = new Dictionary<string, KeyValuePair<long, string>>(StringComparer.OrdinalIgnoreCase);
            foreach (var f in (Dictionary<string, object>)release["files"]) { var x = (object[])f.Value; r[f.Key] = new KeyValuePair<long, string>(Convert.ToInt64(x[0]), (string)x[1]); }
            return r;
        }

        /// <summary>The file's own checksum.</summary>
        public void Check(Action<double> at, CancellationToken stop)
        {
            using (var f = Read()) using (var h = SHA256.Create())
            {
                var b = new byte[1 << 20]; long left = Program + Zip, all = left;
                while (left > 0) { stop.ThrowIfCancellationRequested(); int n = f.Read(b, 0, (int)Math.Min(b.Length, left)); if (n == 0) throw Damaged(); h.TransformBlock(b, 0, n, null, 0); left -= n; at(1 - (double)left / all); }
                h.TransformFinalBlock(b, 0, 0); if (!h.Hash.SequenceEqual(sum)) { Log.Write("package: the checksum is not right"); throw Damaged(); }
            }
        }
        /// <summary>The program without the package: Uninstall.exe.</summary>
        public void WriteUninstaller(string to)
        {
            using (var f = Read()) using (var h = SHA256.Create())
            {
                var b = new byte[Program]; Fill(f, b);
                using (var o = new FileStream(to + ".new", FileMode.Create)) { o.Write(b, 0, b.Length); var e = Encoding.ASCII.GetBytes(Mark).Concat(BitConverter.GetBytes(Program)).Concat(BitConverter.GetBytes(0L)).Concat(h.ComputeHash(b)).ToArray(); o.Write(e, 0, e.Length); o.Flush(true); }
            }
            Place.Again(() => { File.Delete(to); File.Move(to + ".new", to); });
        }

        sealed class Part : Stream      // the zip inside this file
        {
            readonly Stream s; readonly long from, len; long at;
            public Part(Stream s, long from, long len) { this.s = s; this.from = from; this.len = len; }
            public override int Read(byte[] b, int o, int n) { n = (int)Math.Min(n, len - at); if (n <= 0) return 0; if (s.Position != from + at) s.Position = from + at; n = s.Read(b, o, n); at += n; return n; }
            public override long Seek(long n, SeekOrigin w) { return at = w == SeekOrigin.Begin ? n : w == SeekOrigin.Current ? at + n : len + n; }
            public override long Position { get { return at; } set { at = value; } }
            public override long Length { get { return len; } }
            public override bool CanRead { get { return true; } } public override bool CanSeek { get { return true; } } public override bool CanWrite { get { return false; } }
            public override void Flush() { } public override void SetLength(long n) { throw new NotSupportedException(); } public override void Write(byte[] b, int o, int n) { throw new NotSupportedException(); }
            protected override void Dispose(bool d) { if (d) s.Dispose(); base.Dispose(d); }
        }
    }

    /// <summary>The folder Calypso lies in: what is there, and may it be used?</summary>
    public static class Place
    {
        public const string Tmp = "calypso-setup.tmp"; public const long Spare = 100000000;
        /// <summary>What lies in a player's Calypso beside the program (launcher\Services\Paths.cs, tools\player\setup_player.py). His own: never touched here, and by the uninstaller only when he ticks it.</summary>
        public static readonly string[] Saves = { "saves" }, Designs = { "designs" },
            Own = { "Calypso.json", "input.cfg", "mods", "last_match", "music", "wrapper" },
            Game = { "game", "setup", "setup.json", "newcars", "othercars", "updates", "cache", "evilhd" };
        /// <summary>His own settings with the copies the launcher keeps of them (Calypso.json.good, input.cfg.bak ...).</summary>
        public static IEnumerable<string> OwnIn(string dir) { return Own.Concat(!Directory.Exists(dir) ? new string[0] : Directory.GetFiles(dir).Select(Path.GetFileName).Where(n => n.StartsWith("Calypso.json.", StringComparison.OrdinalIgnoreCase) || n.StartsWith("input.cfg.", StringComparison.OrdinalIgnoreCase) && !n.Equals("input.cfg.example", StringComparison.OrdinalIgnoreCase))); }
        static readonly string[] Rest = { "engine", "ui", "licenses", "balance", "logs", "calypso-update", Tmp, "Calypso.exe", "Uninstall.exe", "HOW TO START.txt", "input.cfg.example" };

        /// <summary>The same rule as UpdateList.Ours: what the program may put there or take away.</summary>
        public static bool Ours(string p)
        {
            if (p.Length == 0 || p.Length > 200 || !Regex.IsMatch(p, @"\A[A-Za-z0-9_+@()~,=. \-]+(/[A-Za-z0-9_+@()~,=. \-]+)*\z")) return false;
            var parts = p.Split('/');
            foreach (var n in parts) if (n.EndsWith(".") || n.EndsWith(" ") || n.StartsWith(" ") || Regex.IsMatch(n, @"\A(con|prn|aux|nul|com\d|lpt\d|conin\$|conout\$)(\.|\z)", RegexOptions.IgnoreCase)) return false;
            if (parts.Length > 1) return new[] { "engine", "ui", "licenses", "balance" }.Contains(parts[0]) || p == "mods/README.txt";
            return p == "Calypso.exe" || p.EndsWith(".txt", StringComparison.Ordinal) || p.EndsWith(".example", StringComparison.Ordinal);
        }
        public static string At(string dir, string p) { return Path.Combine(dir, p.Replace('/', '\\')); }
        public static bool Link(string p) { try { return (File.GetAttributes(p) & FileAttributes.ReparsePoint) != 0; } catch (Exception) { return false; } }
        /// <summary>engine\release.json of a Calypso in this folder; null: none, or not to be read.</summary>
        public static Dictionary<string, object> Release(string dir) { try { return Package.Json(File.ReadAllText(Path.Combine(dir, "engine", "release.json"))); } catch (Exception) { return null; } }
        public static string Text(string file, string name) { try { return Package.Json(File.ReadAllText(file))[name] as string; } catch (Exception) { return null; } }
        public static string Have(string dir) { var r = Release(dir); object v; return r != null && r.TryGetValue("version", out v) ? v as string : null; }
        static Version Number(string v) { var m = Regex.Match(v ?? "", @"^(\d{1,4}\.\d{1,4}\.\d{1,4})"); return m.Success ? new Version(m.Groups[1].Value) : null; }
        public static bool Newer(string a, string than) { var x = Number(a); var y = Number(than); return x != null && y != null && x > y; }

        /// <summary>What he chose in Windows' window: a folder of its own is made in it, unless it is one already.</summary>
        public static string Chosen(string d)
        {
            d = Path.GetFullPath(d); if (Release(d) != null || File.Exists(Path.Combine(d, "Uninstall.exe"))) return Clean(d);
            return Clean(d).EndsWith("\\Calypso", StringComparison.OrdinalIgnoreCase) ? Clean(d) : Path.Combine(d, "Calypso");
        }
        public static string Clean(string d) { d = Path.GetFullPath(d); return d.Length > 3 ? d.TrimEnd('\\') : d; }
        static bool Under(string d, string top) { return !string.IsNullOrEmpty(top) && (d + "\\").StartsWith(Clean(top) + "\\", StringComparison.OrdinalIgnoreCase); }
        public static string Size(long n) { return n >= 1000000000 ? (n / 1e9).ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) + " GB" : Math.Max(1, (n + 999999) / 1000000) + " MB"; }
        public static long Free(string dir) { long n; return App.Test && long.TryParse(Environment.GetEnvironmentVariable("CALYPSO_SETUP_FREE"), out n) ? n : new DriveInfo(Path.GetPathRoot(dir)).AvailableFreeSpace; }
        /// <summary>How much more lies on the drive while the new files are beside the old ones.</summary>
        public static long Needs(Package p, string dir)
        {
            Dictionary<string, KeyValuePair<long, string>> was = null; var r = Release(dir); try { if (r != null) was = Package.List(r); } catch (Exception) { }
            return p.Files.Where(f => { KeyValuePair<long, string> x; return was == null || !was.TryGetValue(f.Key, out x) || x.Value != f.Value.Value || !File.Exists(At(dir, f.Key)); }).Sum(f => f.Value.Key);
        }

        /// <summary>May Calypso be put here? Changes nothing. Throws Trouble.</summary>
        public static void Look(Package p, string dir)
        {
            const string head = "Not into this folder"; var names = "Choose another one, for example C:\\Games.";
            if (dir.StartsWith("\\\\")) throw new Trouble(head, "It lies on another computer. Calypso needs a folder on this one.");
            DriveInfo drive; try { drive = new DriveInfo(Path.GetPathRoot(dir)); if (!drive.IsReady) throw new IOException(); } catch (Exception) { throw new Trouble(head, "The drive " + Path.GetPathRoot(dir) + " is not there. " + names); }
            if (dir.Length > 140) throw new Trouble(head, "Its name is too long, with all the folders above it. " + names);
            if (dir.Length <= 3) throw new Trouble(head, "Calypso needs a folder of its own, not a whole drive.");
            if (Under(dir, Path.GetTempPath()) && !App.Test) throw new Trouble(head, "Windows clears this folder away by itself. " + names);
            if (Under(dir, Environment.GetFolderPath(Environment.SpecialFolder.Windows))) throw new Trouble(head, "It belongs to Windows. " + names);
            for (var d = dir; d != null; d = Path.GetDirectoryName(d)) if (File.Exists(d)) throw new Trouble(head, "\u201c" + d + "\u201d is a file. " + names);
            if (File.Exists(Path.Combine(dir, "play.bat"))) throw new Trouble(head, "It holds the workshop Calypso is built in. " + names);
            if (Directory.Exists(dir))
            {
                string[] there; try { there = Directory.GetFileSystemEntries(dir); } catch (UnauthorizedAccessException) { throw NoWrite(dir); }
                if (Release(dir) == null && !new[] { "saves", "designs", "setup.json", "Calypso.json" }.Any(n => File.Exists(Path.Combine(dir, n)) || Directory.Exists(Path.Combine(dir, n))))      // (what the uninstaller has left is a place for Calypso again)
                {
                    var known = new HashSet<string>(Saves.Concat(Designs).Concat(OwnIn(dir)).Concat(Game).Concat(Rest), StringComparer.OrdinalIgnoreCase);
                    var other = there.Select(Path.GetFileName).FirstOrDefault(n => !known.Contains(n) && !n.Equals("desktop.ini", StringComparison.OrdinalIgnoreCase));
                    if (other != null) throw new Trouble(head, "It holds other things, \u201c" + other + "\u201d for example. Calypso needs a folder of its own.");
                }
                foreach (var n in new[] { "engine", "ui", "licenses", "balance", "mods", Tmp, "calypso-update" }) if (Link(Path.Combine(dir, n))) throw new Trouble(head, "Its folder \u201c" + n + "\u201d is a link to another place. Calypso can only renew a folder of its own.");
                var have = Have(dir); if (Newer(have, p.Version)) throw new Trouble("A newer Calypso is here", "This folder holds Calypso " + have + ". This setup brings only " + p.Version + ". Download the newest Calypso-Setup.exe.");
                Closed(dir);
            }
            long need = Needs(p, dir) + Spare, free = Free(dir);
            if (free < need) throw new Trouble("There is not enough room", "Calypso needs " + Size(need) + " here. The drive " + Path.GetPathRoot(dir) + " has " + Size(free) + " free. Make room, or choose a folder on another drive.");
        }
        public static Trouble NoWrite(string dir) { return new Trouble("Windows does not let Calypso write here", "The folder \u201c" + dir + "\u201d is closed to it. Choose another one, for example C:\\Games. If it is your own folder, a virus scanner may be in the way."); }

        /// <summary>Nobody uses Calypso in this folder. Throws Trouble with what does.</summary>
        public static void Closed(string dir)
        {
            var p = Users(dir); if (p == null) return;
            Log.Write("in use: " + p); const string head = "Calypso is open";
            if (p.Equals("Calypso.exe", StringComparison.OrdinalIgnoreCase)) throw new Trouble(head, "Close Calypso, then try again.");
            if (p.Equals("TwistedMetal.exe", StringComparison.OrdinalIgnoreCase)) throw new Trouble("Twisted Metal is running", "Close the game and Calypso, then try again.");
            throw new Trouble(head, "Calypso is still at work in this folder (" + p + "). Close Calypso, wait a moment, then try again.");
        }
        static string Users(string dir)
        {
            foreach (var p in Process.GetProcesses()) using (p) { if (p.Id == Process.GetCurrentProcess().Id) continue; var f = Win.ImagePath(p.Id); if (f != null && Under(f, dir)) return Path.GetFileName(f); }
            return null;
        }
        /// <summary>A scanner or the indexer holds a new file for a moment.</summary>
        public static void Again(Action a) { for (int i = 0; ; i++) try { a(); return; } catch (Exception e) when (i < 50 && (e is IOException && !Full(e) && !(e is FileNotFoundException) && !(e is DirectoryNotFoundException) || e is UnauthorizedAccessException)) { Thread.Sleep(100); } }
        public static bool Full(Exception e) { return e is IOException && ((e.HResult & 0xFFFF) == 0x70 || (e.HResult & 0xFFFF) == 0x27); }
        /// <summary>A file, or a folder with all in it. A link is taken away, what it leads to is not.</summary>
        public static void Delete(string p)
        {
            if (Directory.Exists(p))
            {
                if (!Link(p)) foreach (var e in Directory.GetFileSystemEntries(p)) Delete(e);
                Again(() => { File.SetAttributes(p, FileAttributes.Directory); if (Directory.Exists(p)) Directory.Delete(p); });
            }
            else if (File.Exists(p) || Link(p)) Again(() => { try { File.SetAttributes(p, FileAttributes.Normal); } catch (FileNotFoundException) { return; } File.Delete(p); });
        }
        public static void DeleteEmpty(string d, string top) { for (; d != null && d.Length > top.Length && Directory.Exists(d) && !Directory.EnumerateFileSystemEntries(d).Any(); d = Path.GetDirectoryName(d)) { var x = d; Again(() => Directory.Delete(x)); } }
        public static long Weight(string p)
        {
            try { if (File.Exists(p)) return new FileInfo(p).Length; if (!Directory.Exists(p) || Link(p)) return 0; return Directory.GetFileSystemEntries(p).Sum(e => Weight(e)); } catch (Exception) { return 0; }
        }
    }

    public static class Install
    {
        /// <summary>Everything is unpacked and looked at beside the old files first; only then are they changed, each in one go, and all put back when one cannot be. say: 0..1 and what it does.</summary>
        public static void Run(Package p, string dir, Action<double, string> say, CancellationToken stop)
        {
            Place.Look(p, dir); say(0, "Looking through this file"); p.Check(x => say(.08 * x, null), stop);
            var made = new List<string>(); for (var d = dir; d != null && !Directory.Exists(d); d = Path.GetDirectoryName(d)) made.Add(d);
            var tmp = Path.Combine(dir, Place.Tmp); var undo = new Stack<Action>(); bool placed = false;
            try
            {
                try { Directory.CreateDirectory(dir); Place.Delete(tmp); Directory.CreateDirectory(tmp); File.WriteAllText(Path.Combine(tmp, "try"), "x"); File.Delete(Path.Combine(tmp, "try")); }
                catch (Exception e) when (e is UnauthorizedAccessException || e is IOException && !Place.Full(e)) { Log.Write("cannot write: " + e.Message); throw Place.NoWrite(dir); }
                Log.Write("into " + dir + ", here: " + (Place.Have(dir) ?? "nothing") + ", brings " + p.Version);
                // ---- unpack what is different
                var put = new List<string>(); long done = 0, all = Math.Max(1, p.Bytes);
                using (var z = p.Unzip())
                {
                    var b = new byte[1 << 18]; int k = 0;
                    foreach (var f in p.Files)
                    {
                        stop.ThrowIfCancellationRequested(); var at = Place.At(dir, f.Key); var i = new FileInfo(at);
                        if (i.Exists && i.Length == f.Value.Key && Sha(at) == f.Value.Value) { done += f.Value.Key; say(.08 + .86 * done / all, null); continue; }
                        if (Directory.Exists(at)) throw new Trouble("Something is in the way", "\u201c" + at + "\u201d is a folder where a file of Calypso belongs. Take it away, then try again.");
                        say(.08 + .86 * done / all, "Unpacking"); var e = z.GetEntry("Calypso/" + f.Key); if (e == null) throw new InvalidDataException("not in it: " + f.Key);
                        var to = Path.Combine(tmp, (k++).ToString()); long n = 0;
                        using (var s = e.Open()) using (var h = SHA256.Create()) using (var o = new FileStream(to, FileMode.CreateNew))
                        {
                            for (int m; (m = s.Read(b, 0, b.Length)) > 0;) { stop.ThrowIfCancellationRequested(); if ((n += m) > f.Value.Key) break; o.Write(b, 0, m); h.TransformBlock(b, 0, m, null, 0); done += m; say(.08 + .86 * done / all, null); }
                            h.TransformFinalBlock(b, 0, 0); o.Flush(true); if (n != f.Value.Key || Package.Hex(h.Hash) != f.Value.Value) throw new InvalidDataException("not as it was packed: " + f.Key);
                        }
                        put.Add(f.Key + "|" + to);
                    }
                }
                // ---- put it in place
                say(.94, "Putting it in place"); stop.ThrowIfCancellationRequested(); Place.Closed(dir);
                var old = Path.Combine(tmp, "old"); Directory.CreateDirectory(old); int c = 0; var gone = new List<string>(); var was = Place.Release(dir);
                // an update of the launcher that waits, or an old version it could go back to, does not belong to these files (UpdateStep.cs); list.txt stays: it knows the newest version seen here
                foreach (var n in new[] { "journal.json", "files", "step", "old", "title.txt", "bad.txt" }) gone.Add("calypso-update\\" + n);
                if (was != null) try { gone.AddRange(Package.List(was).Keys.Where(n => !p.Files.ContainsKey(n) && Place.Ours(n)).Select(n => n.Replace('/', '\\'))); } catch (Exception e) { Log.Write("release.json: " + e.Message); }
                foreach (var x in put) Free(Place.At(dir, x.Split('|')[0]));
                foreach (var n in gone)
                {
                    var at = Path.Combine(dir, n); var o = Path.Combine(old, (c++).ToString());
                    if (File.Exists(at)) { Place.Again(() => File.Move(at, o)); undo.Push(() => File.Move(o, at)); } else if (Directory.Exists(at)) { Place.Again(() => Directory.Move(at, o)); undo.Push(() => Directory.Move(o, at)); }
                }
                Func<string, int> last = x => x.StartsWith("Calypso.exe|") ? 2 : x.StartsWith("engine/release.json|") ? 1 : 0; int d1 = 0;
                foreach (var x in put.OrderBy(last))
                {
                    var name = x.Split('|')[0]; var from = x.Split('|')[1]; var at = Place.At(dir, name); var o = Path.Combine(old, (c++).ToString()); Directory.CreateDirectory(Path.GetDirectoryName(at));
                    if (File.Exists(at)) { Place.Again(() => { File.SetAttributes(at, FileAttributes.Normal); File.Move(at, o); }); undo.Push(() => File.Move(o, at)); }
                    if (App.Test && Environment.GetEnvironmentVariable("CALYPSO_SETUP_BREAK") == name) throw new IOException("test: it breaks at " + name);
                    Place.Again(() => File.Move(from, at)); undo.Push(() => File.Move(at, from)); say(.94 + .05 * ++d1 / put.Count, null);
                }
                p.WriteUninstaller(Path.Combine(dir, "Uninstall.exe")); placed = true;
                foreach (var n in gone) Place.DeleteEmpty(Path.GetDirectoryName(Path.Combine(dir, n)), dir);
                Log.Write("in place: " + put.Count + " files, " + (p.Files.Count - put.Count) + " were right already");
            }
            catch (Exception e)
            {
                Log.Write("not done: " + e); bool whole = true;
                while (undo.Count > 0) { var u = undo.Pop(); try { Place.Again(u); } catch (Exception x) { whole = false; Log.Write("the way back: " + x.Message); } }
                if (!placed && whole) { try { Place.Delete(tmp); } catch (Exception x) { Log.Write(x.Message); } foreach (var d in made) try { Sweep(d); } catch (Exception x) { Log.Write(x.Message); } }
                const string stays = " Nothing here was changed."; if (e is Trouble || e is OperationCanceledException) throw;
                if (!whole) throw new Trouble("Calypso is not whole now", "Something held on to its files. Restart the PC, then start this setup again: it puts everything right. Your game and your saves are safe.");
                if (Place.Full(e)) throw new Trouble("The drive is full", "Make room, or choose a folder on another drive." + stays);
                if (e is InvalidDataException) throw new Trouble("This file is damaged", "Calypso-Setup.exe did not arrive whole. Delete it and download it once more." + stays);
                throw new Trouble("It did not work", "Windows says: " + e.Message + stays + " A virus scanner may be in the way. Try again.");
            }
            try { Place.Delete(tmp); } catch (Exception e) { Log.Write(e.Message); }       // (the next setup clears it away)
            say(.99, "Desktop icon and Start menu"); App.Register(p, dir); say(1, null); Log.Write("done");
        }
        static string Sha(string f) { using (var s = File.OpenRead(f)) using (var h = SHA256.Create()) return Package.Hex(h.ComputeHash(s)); }
        /// <summary>A folder this setup has made, with nothing but empty folders in it.</summary>
        static void Sweep(string d) { if (!Directory.Exists(d)) return; foreach (var x in Directory.GetDirectories(d)) if (!Place.Link(x)) Sweep(x); if (!Directory.EnumerateFileSystemEntries(d).Any()) Directory.Delete(d); }
        /// <summary>Nobody holds this file. Looked at for all of them before the first one moves.</summary>
        static void Free(string f)
        {
            if (!File.Exists(f)) return;
            for (int i = 0; ; i++) try { if ((File.GetAttributes(f) & FileAttributes.ReadOnly) != 0) File.SetAttributes(f, FileAttributes.Normal); using (new FileStream(f, FileMode.Open, FileAccess.ReadWrite, FileShare.None)) return; }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { if (i < 30) { Thread.Sleep(100); continue; } throw new Trouble("A file of Calypso is in use", "Something holds \u201c" + Path.GetFileName(f) + "\u201d. Close everything that uses Calypso\u2019s folder, or restart the PC, then try again. Nothing here was changed."); }
        }
    }

    public static class Uninstall
    {
        /// <summary>The program goes; of the player's own things only what is named in with ("saves", "designs", "own", "game").</summary>
        public static void Run(string dir, ICollection<string> with, Action<double, string> say)
        {
            Look(dir); var r = Place.Release(dir); Log.Write("away from " + dir + ", with: " + string.Join(", ", with));
            var go = new List<string>(); try { if (r != null) go.AddRange(Package.List(r).Keys.Where(Place.Ours).Select(n => n.Replace('/', '\\'))); } catch (Exception e) { Log.Write(e.Message); }
            go.RemoveAll(n => n.Equals("Calypso.exe", StringComparison.OrdinalIgnoreCase)); go.Insert(0, "Calypso.exe");                                          // the program first: half away, it must not start any more
            go.AddRange(new[] { "engine", "calypso-update", Place.Tmp, "logs", "wrapper\\ReShade64.dll", "wrapper\\renodx-dlss5.addon64", "wrapper\\calypso.txt", "wrapper\\ReShade.log" });      // (of DLSS 5 what the launcher has put there; his own file and settings go with "own")
            if (with.Contains("saves")) go.AddRange(Place.Saves); if (with.Contains("designs")) go.AddRange(Place.Designs); if (with.Contains("own")) go.AddRange(Place.OwnIn(dir).ToList()); if (with.Contains("game")) go.AddRange(Place.Game);
            go.Add("Uninstall.exe"); int k = 0; var left = new List<string>();
            foreach (var n in go)
            {
                say((double)k++ / go.Count, "Taking Calypso away"); var at = Path.Combine(dir, n);
                try { Place.Delete(at); Place.DeleteEmpty(Path.GetDirectoryName(at), dir); } catch (Exception e) { Log.Write("stays: " + at + ": " + e.Message); left.Add(n); }
            }
            App.Unregister(dir);
            try { if (Directory.Exists(dir) && !Place.Link(dir) && !Directory.EnumerateFileSystemEntries(dir).Any()) Place.Again(() => Directory.Delete(dir)); } catch (Exception e) { Log.Write(e.Message); }
            say(1, null); Log.Write("done");
            if (left.Count > 0) throw new Trouble("Not all of it is gone", "Something holds \u201c" + left[0] + "\u201d" + (left.Count > 1 ? " and " + (left.Count - 1) + " more" : "") + ". Restart the PC, then delete the folder \u201c" + dir + "\u201d yourself" + (Directory.Exists(Path.Combine(dir, "saves")) ? ". Your saves are in it, in \u201csaves\u201d." : "."));
        }
        public static void Look(string dir)
        {
            if (File.Exists(Path.Combine(dir, "play.bat")) || Place.Release(dir) == null && !File.Exists(Path.Combine(dir, "Calypso.exe"))) throw new Trouble("There is no Calypso here", "The folder \u201c" + dir + "\u201d holds none. Nothing was changed.");
            Place.Closed(dir);
        }
    }
}
