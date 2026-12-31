// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Buffers.Binary;
using System.Globalization;
using System.IO.Compression;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>A sentence for the player: why something of the Paint Shop did not work.</summary>
public sealed class PaintException(string message) : Exception(message);

/// <summary>
/// The player's paint jobs on this PC (Paths.DesignsDir). Nothing of it is in the game's save, and an update leaves the folder alone.
///   mine\{design}.calypsopaint .jpg .undo          what he works on: the design (a zip: design.json, preview.jpg, img\), its picture, its steps
///   {id}_colour.dds, {id}_finish.dds, {id}.cdz     a design that was put on: two pictures for the game, one small file for the other players of a match
///   designs                                        the designs that were put on; only the launcher writes it:   "calypso designs 1", "next {n}", then
///                                                  {number} {id} {design} {car} {K1} {skin} {K2} {wheel} {look} {NAME}      (K1, skin, K2, wheel: the factory look beneath it; look: bytes 8 to 23 of the .cdz)
///   chosen                                         who wears what:   "calypso chosen 1", then {pad 0-3} {car} {number}      (0 or no line = factory paint; a guest of the split screen without a line drives in the first player's); the game writes it, too: read again before each change
///   showcase\{design}.json .jpg                    a design out of the Showcase: whose it is (PaintShow.cs); of its three files only the .cdz comes, the game makes the two pictures
///   last                                           the car of the last match; the game writes it
///   pictures\{car}.jpg                             small pictures of the cars, made by the page
/// Every file is written beside its place and then takes it in one step, the three files of a design before the list that names them: stopped at any moment, the lists name only whole files. Any thread.
/// </summary>
public static partial class PaintStore
{
    const int ColourSize = 44_739_444, FinishSize = 11_185_012, Head = 148;      // BC7, two sides, all sizes: 4096 and 2048
    const int Coats = 990_000_000;      // numbers in `chosen` from here on: the ready coats of the game's own paint shop (tm_designs_store.cpp), no designs of the player's
    const int MostCdz = 1 << 20, MostFile = 64 << 20, MostJson = 16 << 20;      // the page's own limits (engine\doc.js, netexport.js)

    static readonly object gate = new();
    static string Dir => Paths.DesignsDir;
    static string Mine => Path.Combine(Dir, "mine");

    public static bool IsId(string? s) => s != null && s.Length == 32 && s.All(char.IsAsciiHexDigitLower);
    public static string NewId() => Convert.ToHexStringLower(RandomNumberGenerator.GetBytes(16));
    /// <summary>The page makes a small picture once and it stays. Vermin's has a new name since his rocket is on the roof: so it is made once more where there is one without.</summary>
    public static string PictureOf(string car) => Path.Combine(Dir, "pictures", (car == "commvan" ? "commvan_rocket" : car) + ".jpg");

    // ---------------- the two lists ----------------
    /// <param name="Rest">what stands behind the car in the line, as it is</param>
    sealed record PutOn(int Number, string Id, string Doc, int Type, string Rest);

    sealed class Lists
    {
        public bool Known;                                      // there is a list
        public int Next = 1;
        public readonly List<PutOn> Designs = new();
        public readonly Dictionary<(int Pad, int Type), int> Chosen = new();
        public readonly List<string> More = new(), MoreChosen = new();      // lines of a later version stay
    }

    // the name last: longer than MenuName writes it, so that a line of a version with longer names is still one we understand
    [GeneratedRegex(@"^(\d{1,9}) ([0-9a-f]{32}) ([0-9a-f]{32}) (9[0-3]\d) ([0-9a-f]{6} (?:\d|1[01]) [0-9a-f]{6} [0-9a-f]{6} [0-9a-f]{32} [ -~]{1,64})$", RegexOptions.CultureInvariant)]
    private static partial Regex DesignLine();
    [GeneratedRegex(@"^([0-3]) (9[0-3]\d) (\d{1,9})$", RegexOptions.CultureInvariant)]
    private static partial Regex ChosenLine();
    [GeneratedRegex(@"^([0-9a-f]{32})(?:_colour\.dds|_finish\.dds|\.cdz)$", RegexOptions.CultureInvariant)]
    private static partial Regex DesignFile();

    [GeneratedRegex(@"[0-9a-f]{32}", RegexOptions.CultureInvariant)]
    private static partial Regex AnyId();

    static int Num(string s) => int.Parse(s, NumberStyles.None, CultureInfo.InvariantCulture);

    static Lists Read()
    {
        var l = new Lists();
        if (Lines("designs", "calypso designs ") is { } designs)
        {
            l.Known = true;
            foreach (var s in designs)
                if (DesignLine().Match(s) is { Success: true } m) l.Designs.Add(new(Num(m.Groups[1].Value), m.Groups[2].Value, m.Groups[3].Value, Num(m.Groups[4].Value), m.Groups[5].Value));
                else if (s.StartsWith("next ", StringComparison.Ordinal) && int.TryParse(s.AsSpan(5), NumberStyles.None, CultureInfo.InvariantCulture, out int n)) l.Next = Math.Max(l.Next, n);
                else l.More.Add(s);
        }
        foreach (var s in Lines("chosen", "calypso chosen ") ?? new())
            if (ChosenLine().Match(s) is { Success: true } m) l.Chosen[(Num(m.Groups[1].Value), Num(m.Groups[2].Value))] = Num(m.Groups[3].Value);
            else l.MoreChosen.Add(s);
        // a number stands for one finished picture for ever, also should the list be lost
        l.Next = Math.Max(l.Next, 1 + l.Designs.Select(d => d.Number).Concat(l.Chosen.Values.Where(n => n < Coats)).DefaultIfEmpty(0).Max());
        return l;
    }

    /// <summary>The lines of a list without its first; null: there is none. One that is not ours any more (damaged) is put aside, not written over.</summary>
    static List<string>? Lines(string name, string head)
    {
        var path = Path.Combine(Dir, name); var text = Text(path);
        if (text == null) return null;
        var lines = text.Split('\n').Select(s => s.TrimEnd('\r')).ToList();
        if (!lines[0].StartsWith(head, StringComparison.Ordinal))
        {
            Log.Write("designs: '" + name + "' is damaged, kept as " + name + ".bad");
            Replace(path, path + ".bad");
            return null;
        }
        return lines.Skip(1).Where(s => s.Length > 0).ToList();
    }

    static string? Text(string path)
    {
        for (int i = 0; ; i++)
            try
            {
                using var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                using var r = new StreamReader(f, Encoding.UTF8);
                return r.ReadToEnd();
            }
            catch (Exception e) when (e is FileNotFoundException or DirectoryNotFoundException) { return null; }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException && i < 20) { Thread.Sleep(100); }      // the game puts a new one there at this moment
    }

    static void WriteDesigns(Lists l) =>
        Write("designs", "calypso designs 1\nnext " + N(l.Next) + "\n" + string.Concat(l.Designs.Select(d => N(d.Number) + " " + d.Id + " " + d.Doc + " " + N(d.Type) + " " + d.Rest + "\n").Concat(l.More.Select(s => s + "\n"))));

    static void WriteChosen(Lists l)
    {
        var text = "calypso chosen 1\n" + string.Concat(l.Chosen.Select(c => N(c.Key.Pad) + " " + N(c.Key.Type) + " " + N(c.Value) + "\n").Concat(l.MoreChosen.Select(s => s + "\n")));
        chosenKnown = text;      // our own change is no news for the page
        Write("chosen", text);
    }

    static string N(int n) => n.ToString(CultureInfo.InvariantCulture);
    static void Write(string name, string text) => WriteFile(Path.Combine(Dir, name), Encoding.UTF8.GetBytes(text));

    /// <summary>A design has one line, its newest: who wore an older one wears that. True: something has changed.</summary>
    static bool Settle(Lists l)
    {
        var old = l.Designs.Where(d => l.Designs.Any(n => n.Doc == d.Doc && n.Number > d.Number)).ToList();
        foreach (var o in old)
        {
            var now = l.Designs.Where(d => d.Doc == o.Doc).MaxBy(d => d.Number)!;
            foreach (var who in Wearing(l, o)) if (now.Type == o.Type) l.Chosen[who] = now.Number; else Factory(l, who);
            l.Designs.Remove(o);
        }
        return old.Count > 0;
    }

    /// <summary>Back to the factory paint; a guest has decided so, too, and keeps a line. True: something has changed.</summary>
    static bool Factory(Lists l, (int Pad, int Type) who)
    {
        if (who.Pad == 0) return l.Chosen.Remove(who);
        if (l.Chosen.TryGetValue(who, out int n) && n == 0) return false;
        l.Chosen[who] = 0;
        return true;
    }

    static List<(int Pad, int Type)> Wearing(Lists l, PutOn d) => l.Chosen.Where(c => c.Value == d.Number && c.Key.Type == d.Type).Select(c => c.Key).ToList();

    // ---------------- the player's designs ----------------
    public sealed record Design(string Id, string Name, string Car, int Type, DateTime Changed, int Number, int[] Pads, bool Stale, string Share = "put", FromShow? From = null);

    sealed record Doc(string File, string Id, string Name, string Car, DateTime Changed, DateTime Time);
    static readonly Dictionary<string, (DateTime Time, long Length, Doc? Doc)> docs = new(StringComparer.OrdinalIgnoreCase);

    /// <summary>All designs, the newest first.</summary>
    public static List<Design> List()
    {
        lock (gate)
        {
            Watch();
            var l = Read();
            return Docs().Values.Select(d =>
            {
                var on = l.Designs.Where(p => p.Doc == d.Id).MaxBy(p => p.Number);
                if (on != null && !Files(on.Id).All(File.Exists)) on = null;      // the game shows the factory paint then
                bool stale = on != null && d.Time > File.GetLastWriteTimeUtc(Files(on.Id)[2]);
                return new Design(d.Id, d.Name, d.Car, PaintFiles.Named(d.Car)?.Type ?? 0, d.Changed, on?.Number ?? 0,
                    on == null ? Array.Empty<int>() : Wearing(l, on).Select(w => w.Pad).Order().ToArray(), stale, MayShare(on, stale, false));
            }).Concat(ShownDesigns(l)).OrderByDescending(d => d.Changed).ToList();
        }
    }

    /// <summary>The car of the last match, 0 = none yet.</summary>
    public static int LastCar() => int.TryParse(Text(Path.Combine(Dir, "last"))?.Trim(), NumberStyles.None, CultureInfo.InvariantCulture, out int n) && PaintFiles.Cars.Any(c => c.Type == n) ? n : 0;

    /// <summary>What lies in mine\, also a file somebody copied there by hand under any name.</summary>
    static Dictionary<string, Doc> Docs()
    {
        var found = new Dictionary<string, Doc>();
        var files = Directory.Exists(Mine) ? new DirectoryInfo(Mine).GetFiles("*.calypsopaint") : Array.Empty<FileInfo>();
        foreach (var f in files)
        {
            if (!docs.TryGetValue(f.FullName, out var known) || known.Time != f.LastWriteTimeUtc || known.Length != f.Length)
            {
                Doc? d = null;
                try { using var s = new FileStream(f.FullName, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete); d = ReadDoc(s, f.FullName, f.LastWriteTimeUtc); }
                catch (Exception e) when (e is IOException and not EndOfStreamException or UnauthorizedAccessException) { Log.Write("designs: " + f.Name + ": " + e.Message); continue; }      // somebody still writes it: next time
                catch (Exception e) { Log.Write("designs: " + f.Name + " is left out, no paint job or damaged: " + e.Message); }
                docs[f.FullName] = known = (f.LastWriteTimeUtc, f.Length, d);
            }
            if (known.Doc is not { } doc) continue;
            // twice the same design: the file with its name, else the newer one
            if (!found.TryGetValue(doc.Id, out var other) || doc.File.Equals(FileOf(doc.Id, ".calypsopaint"), StringComparison.OrdinalIgnoreCase) || (doc.Time > other.Time && !other.File.Equals(FileOf(doc.Id, ".calypsopaint"), StringComparison.OrdinalIgnoreCase))) found[doc.Id] = doc;
        }
        foreach (var gone in docs.Keys.Except(files.Select(f => f.FullName), StringComparer.OrdinalIgnoreCase).ToList()) docs.Remove(gone);
        return found;
    }

    static string FileOf(string design, string ext) => Path.Combine(Mine, design + ext);
    static string[] Files(string id) => new[] { "_colour.dds", "_finish.dds", ".cdz" }.Select(e => Path.Combine(Dir, id + e)).ToArray();

    /// <summary>What the list needs to know of a .calypsopaint. Throws when it is none.</summary>
    static Doc ReadDoc(Stream s, string file, DateTime time)
    {
        using var zip = new ZipArchive(s, ZipArchiveMode.Read);
        var e = zip.GetEntry("design.json") ?? throw new InvalidDataException("no design.json");
        using var json = JsonDocument.Parse(Unpacked(e, MostJson));
        var r = json.RootElement;
        string Str(string key) => r.TryGetProperty(key, out var v) && v.ValueKind == JsonValueKind.String ? v.GetString()! : "";
        if (r.ValueKind != JsonValueKind.Object || Str("calypso") != "paint" || !IsId(Str("id"))) throw new InvalidDataException("not a design");
        var name = Str("name").Trim();
        return new Doc(file, Str("id"), name.Length == 0 ? "Untitled" : name.Length > 40 ? name[..40] : name, Str("car"),
            DateTime.TryParse(Str("changed"), CultureInfo.InvariantCulture, DateTimeStyles.AdjustToUniversal | DateTimeStyles.AssumeUniversal, out var t) ? t : time, time);
    }

    static byte[] Unpacked(ZipArchiveEntry e, int most)
    {
        if (e.Length > most) throw new InvalidDataException(e.Name + " is too large");
        var b = new byte[e.Length];
        using var s = e.Open();
        s.ReadExactly(b);
        return b;
    }

    /// <summary>A file of a design for the page: ".calypsopaint", ".jpg" or ".undo"; of one out of the Showcase ".jpg" or ".cdz".</summary>
    public static bool TryRead(string id, string ext, out byte[] body)
    {
        body = Array.Empty<byte>();
        if (!IsId(id)) return false;
        Doc? doc;
        if ((ext == ".jpg" ? ShownPicture(id) : ext == ".cdz" ? ShownPaint(id) : null) is { } shown) { body = shown; return true; }
        if (ext == ".cdz") return false;
        lock (gate) if (!Docs().TryGetValue(id, out doc)) return false;
        if (ext == ".calypsopaint") { body = File.ReadAllBytes(doc.File); return true; }
        // picture and steps are saved together with the design, with the same time. Another time: somebody has put another state of the design there by hand
        var beside = FileOf(id, ext);
        if (File.Exists(beside) && Math.Abs((File.GetLastWriteTimeUtc(beside) - doc.Time).TotalSeconds) <= 2) { body = File.ReadAllBytes(beside); return true; }
        if (ext != ".jpg") return false;
        using var zip = ZipFile.OpenRead(doc.File);
        if (zip.GetEntry("preview.jpg") is not { } e) return false;
        body = Unpacked(e, 4 << 20);
        return true;
    }

    /// <summary>Keeps a design. undo: its steps, or null.</summary>
    public static void Save(string id, byte[] file, byte[]? undo, byte[] preview)
    {
        if (file.Length > MostFile) throw new PaintException("This design has grown too large (64 MB at most). Take out a picture or two, then save again.");
        Doc doc;
        try { doc = ReadDoc(new MemoryStream(file), "", default); }
        catch (Exception e) { Log.Write("save " + id + ": " + e.Message); throw new PaintException("This design could not be saved: what the Paint Shop handed over is damaged."); }
        if (doc.Id != id || PaintFiles.Named(doc.Car) == null || !IsJpeg(preview)) throw new PaintException("This design could not be saved: what the Paint Shop handed over does not fit together.");
        lock (gate)
        {
            Directory.CreateDirectory(Mine);
            var time = DateTime.UtcNow; var ready = new List<(string Temp, string Path)>();
            // all of it is on the disk before the first file takes its place
            foreach (var (ext, data) in new[] { (".undo", undo), (".jpg", preview), (".calypsopaint", file) })
                if (data != null) ready.Add((WriteBeside(FileOf(id, ext), data, time), FileOf(id, ext)));
            if (undo == null) Gone(FileOf(id, ".undo"));
            foreach (var (temp, path) in ready) Replace(temp, path);
        }
    }

    /// <summary>The small picture of a car.</summary>
    public static void KeepPicture(string car, byte[] jpeg)
    {
        if (!IsJpeg(jpeg)) throw new PaintException("This is no picture of a car.");
        lock (gate) { Directory.CreateDirectory(Path.GetDirectoryName(PictureOf(car))!); WriteFile(PictureOf(car), jpeg); }
    }

    static bool IsJpeg(byte[] b) => b.Length is > 100 and <= 4 << 20 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF;

    // ---------------- onto the car ----------------
    /// <summary>"Put it on my car": three files, then the list of the designs, then who wears it. Returns the new number (each one stands for one finished picture; the game and the other players go by that).</summary>
    /// <param name="words">"{K1} {skin} {K2} {wheel}": the factory look beneath it</param>
    /// <param name="pads">who wears it from now on, besides those who wore the design already</param>
    public static int PutOnCar(string design, string name, int type, string words, IReadOnlyList<int> pads, byte[] colour, byte[] finish, byte[] cdz)
    {
        // several mixtures of pearl and colour shift in one design: their second and third colour lie behind the finish, two sides each (engine\film.js; byte 17 of the .cdz says so)
        if (cdz.Length is < 24 or > MostCdz || !IsSheets(colour, ColourSize, 4096, 2) || !IsSheets(finish, FinishSize, 2048, cdz[17] == 2 ? 6 : 2) || !cdz.AsSpan(0, 4).SequenceEqual("CDZ1"u8) || BinaryPrimitives.ReadUInt16LittleEndian(cdz.AsSpan(4)) != type)
            throw new PaintException("The finished paint is not what the game expects. Nothing on your car has changed.");
        lock (gate)
        {
            Directory.CreateDirectory(Dir);
            var l = Read();
            var id = NewId(); var files = Files(id);
            WriteFile(files[0], colour); WriteFile(files[1], finish); WriteFile(files[2], cdz);
            int number = l.Next++;
            l.Designs.Add(new(number, id, design, type, words + " " + Convert.ToHexStringLower(cdz.AsSpan(8, 16)) + " " + MenuName(name, number)));
            WriteDesigns(l);
            bool old = Settle(l);
            foreach (int pad in pads) l.Chosen[(pad, type)] = number;
            WriteChosen(l);
            if (old) WriteDesigns(l);      // the older line only goes when nobody wears it any more; its files at the next start (CleanUp)
            Log.Write("designs: number " + number + " for car " + type + " (" + id + ")");
            return number;
        }
    }

    static bool IsSheets(byte[] d, int size, int side, int count)
    {
        if (d.Length != Head + (long)(size - Head) / 2 * count) return false;      // size: of a file with two sheets
        uint At(int i) => BinaryPrimitives.ReadUInt32LittleEndian(d.AsSpan(i));
        return At(0) == 0x20534444 /* DDS */ && At(12) == side && At(16) == side && At(84) == 0x30315844 /* DX10 */ && At(128) is 98 or 99 /* BC7 */ && At(140) == count;
    }

    /// <summary>These pads wear the car's factory paint.</summary>
    public static void TakeOff(int type, IReadOnlyList<int> pads)
    {
        lock (gate)
        {
            var l = Read();
            if (pads.Count(p => Factory(l, (p, type))) > 0) WriteChosen(l);
        }
    }

    /// <summary>The design goes: first nobody wears it, then it is in no list, then its files.</summary>
    public static void Remove(string design, bool playing)
    {
        lock (gate)
        {
            var l = Read();
            var on = l.Designs.Where(d => d.Doc == design).ToList();
            var worn = on.SelectMany(d => Wearing(l, d)).ToList();
            foreach (var who in worn) Factory(l, who);
            if (worn.Count > 0) WriteChosen(l);
            if (l.Designs.RemoveAll(on.Contains) > 0) WriteDesigns(l);
            Docs();
            foreach (var f in docs.Where(d => d.Value.Doc?.Id == design).Select(d => d.Key).ToList()) Gone(f);
            if (Directory.Exists(Mine)) { Gone(FileOf(design, ".jpg")); Gone(FileOf(design, ".undo")); }
            RemoveShown(design);
            if (!playing) foreach (var f in on.SelectMany(d => Files(d.Id))) Delete(f);      // else at a later start
        }
    }

    /// <summary>At the start of the launcher: files that no list names go, older paints of a design that was put on again and what a stopped Calypso left. Not while a game runs (it may load them again), and not
    /// what was written a moment ago: another Calypso may be about to name it. A line we do not understand names its files, too.</summary>
    public static void CleanUp(bool playing)
    {
        if (playing || !Directory.Exists(Dir)) return;
        lock (gate)
        {
            var l = Read();
            if (Settle(l)) { WriteChosen(l); WriteDesigns(l); }      // stopped between the two lists
            var shown = l.Designs.Select(d => d.Doc).ToHashSet();
            var named = l.Designs.Select(d => d.Id).Concat(l.More.SelectMany(s => AnyId().Matches(s).Select(m => m.Value))).ToHashSet(); var before = DateTime.UtcNow.AddMinutes(-10);
            foreach (var d in new[] { Dir, Mine, Path.Combine(Dir, "pictures"), Shown }.Where(Directory.Exists))
                foreach (var f in new DirectoryInfo(d).GetFiles())
                    if (f.LastWriteTimeUtc < before && (f.Extension == ".new" || (d == Dir && l.Known && DesignFile().Match(f.Name) is { Success: true } m && !named.Contains(m.Groups[1].Value)) || (d == Shown && l.Known && !shown.Contains(Path.GetFileNameWithoutExtension(f.Name))))) Delete(f.FullName);
        }
    }

    static void Gone(string f) { File.Delete(f); ModProgram.Wrote(f); }
    static void Delete(string f) { try { Gone(f); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("designs: " + e.Message); } }

    /// <summary>The name as the game's menus write it: capital letters without their accents, at most 24 (as many as the paint shop lets him type), never empty.</summary>
    public static string MenuName(string name, int number)
    {
        var apart = new char[2048]; if (Os.Linux) name = Os.Plain(name); int n = name.Length == 0 || Os.Linux ? 0 : NormalizeString(6 /* a letter and its accent are two */, name, Math.Min(name.Length, 100), apart, apart.Length);
        var s = new StringBuilder();
        foreach (char c in n > 0 ? new string(apart, 0, n) : name)
            s.Append(c switch
            {
                'ß' => "SS", 'Æ' or 'æ' => "AE", 'Œ' or 'œ' => "OE", 'Ø' or 'ø' => "O", 'Đ' or 'đ' or 'Ð' or 'ð' => "D", 'Ł' or 'ł' => "L", 'Þ' or 'þ' => "TH", 'ı' => "I", '‘' or '’' => "'", '–' or '—' or '_' => "-",
                _ => char.IsAsciiLetterOrDigit(c) || " -'!.,?()#+/:".Contains(c) ? char.ToUpperInvariant(c).ToString() : "",
            });
        var r = string.Join(' ', s.ToString().Split(' ', StringSplitOptions.RemoveEmptyEntries));
        if (r.Length > 24) r = r[..24].TrimEnd();
        return r.Length > 0 ? r : "DESIGN " + N(number);
    }

    // (string.Normalize does nothing in a program without the tables of the languages: InvariantGlobalization)
    [DllImport("kernel32", CharSet = CharSet.Unicode)] static extern int NormalizeString(int form, string s, int length, [Out] char[] to, int size);

    // ---------------- what the game changes ----------------
    static FileWatch? watch;
    static string? chosenKnown;

    /// <summary>The game (or another program) has changed who wears what. Background thread.</summary>
    public static event Action? ChosenChanged;

    static void Watch()
    {
        if (watch != null) return;
        Directory.CreateDirectory(Dir);
        var path = Path.Combine(Dir, "chosen");
        chosenKnown = Text(path);
        watch = new FileWatch(path, () =>
        {
            lock (gate) { var now = Text(path); if (now == chosenKnown) return; chosenKnown = now; }
            ChosenChanged?.Invoke();
        });
    }

    public static void Stop() { lock (gate) { watch?.Dispose(); watch = null; } }

    // ---------------- files ----------------
    /// <summary>In one step: a full drive or the end of the program leaves the old file as it was.</summary>
    internal static void WriteFile(string path, byte[] data) => Replace(WriteBeside(path, data, DateTime.UtcNow), path);

    static string WriteBeside(string path, byte[] data, DateTime time)
    {
        var temp = path + ".new";
        try
        {
            using (var f = new FileStream(temp, FileMode.Create, FileAccess.Write, FileShare.None, 0)) { f.Write(data); f.Flush(true); }
            File.SetLastWriteTimeUtc(temp, time);
            return temp;
        }
        catch { Delete(temp); throw; }
    }

    static void Replace(string from, string to)
    {
        for (int i = 0; ; i++)
            try { File.Move(from, to, true); ModProgram.Wrote(to); return; }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException)
            {
                if (i == 20) { Delete(from); throw; }
                Thread.Sleep(100);      // the game or a virus scanner reads the old one at this moment
            }
    }

    /// <summary>Why a file could not be written, for the player.</summary>
    public static string Why(Exception e, string path) => (e.HResult & 0xFFFF) switch
    {
        112 or 39 => Os.DriveName(path) + " is full. Make some room, then try again.",
        28 or 122 when Os.Linux => "Your drive is full. Make some room, then try again.",
        5 or 13 or 19 => Os.Name + " does not let Calypso write into " + Path.GetDirectoryName(path) + ".",
        32 or 33 => "Another program holds a file in " + Path.GetDirectoryName(path) + ". Try again in a moment.",
        _ => e.Message,
    };
}

/// <summary>Tells when a file has become another one, once it can be opened and has rested for 300 ms (programs write in several steps). Windows reports changes in its folder; every 3 s its time is looked at, too.</summary>
public sealed class FileWatch : IDisposable
{
    const int Rest = 300, Slow = 3000;
    readonly object gate = new();
    readonly string path;
    readonly Action changed;
    readonly FileSystemWatcher watcher;
    readonly Timer timer;
    (DateTime Time, long Length) told, seen;
    bool over;

    public FileWatch(string path, Action changed)
    {
        this.path = path; this.changed = changed; told = seen = Now();
        timer = new Timer(_ => Look(), null, Slow, Timeout.Infinite);
        watcher = new FileSystemWatcher(Path.GetDirectoryName(path)!, Path.GetFileName(path)) { NotifyFilter = NotifyFilters.LastWrite | NotifyFilters.FileName | NotifyFilters.Size };
        watcher.Changed += (_, _) => Soon(); watcher.Created += (_, _) => Soon(); watcher.Renamed += (_, _) => Soon();
        try { watcher.EnableRaisingEvents = true; }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or System.ComponentModel.Win32Exception) { Log.Write("watching " + path + ": " + e.Message); }      // (some network drives tell nothing: the time is looked at)
    }

    (DateTime, long) Now() { var f = new FileInfo(path); return f.Exists ? (f.LastWriteTimeUtc, f.Length) : (default, -1); }

    void Soon() { lock (gate) if (!over) timer.Change(Rest, Timeout.Infinite); }

    void Look()
    {
        bool tell = false;
        lock (gate)
        {
            if (over) return;
            var now = Now(); int next = Slow;
            if (now != told && now.Item2 >= 0)
            {
                if (now == seen && CanOpen()) { told = now; tell = true; } else { seen = now; next = Rest; }
            }
            timer.Change(next, Timeout.Infinite);
        }
        if (tell) changed();
    }

    bool CanOpen()
    {
        try { using var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete); return true; }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return false; }
    }

    public void Dispose() { watcher.Dispose(); lock (gate) { over = true; timer.Dispose(); } }
}
