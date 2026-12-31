// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Buffers.Binary;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>
/// Paint jobs out of the Showcase on the player's own cars, and what one of his own needs to go there. A downloaded one is the small file only that other players of a match get, too (.cdz):
///   {id}.cdz                      worn like every design that was put on: a line in `designs`, a number in `chosen`. Its two pictures for the graphics card the game makes itself (tm_designs_store.cpp)
///   showcase\{design}.json .jpg   where it is from: title, creator, which one in the Showcase; its picture. {design} = the first 16 bytes of the file's SHA-256: the same paint is one design, however often it is fetched
/// There is no .calypsopaint: it cannot be opened in the Paint Shop, and ForShare refuses it. Everything that comes in here was written by a stranger.
/// </summary>
public static partial class PaintStore
{
    static string Shown => Path.Combine(Dir, "showcase");
    static string ShownFile(string design, string ext) => Path.Combine(Shown, design + ext);

    /// <param name="Item">its number in the Showcase, as the server calls it</param>
    /// <param name="Wheel">the colour of its wheels, 6 hex letters: the paint file does not hold it</param>
    public sealed record FromShow(string Item, string Creator, string Title, string Wheel = "aaaaaa");

    // ---------------- into the Showcase ----------------
    public sealed record Shared(byte[] Cdz, string Beneath, int Type, string Car, string Name);

    /// <summary>May this design go to the Showcase, for the page: "yes", "put" = never put on the car, "stale" = changed since, "show" = it is from there.</summary>
    static string MayShare(PutOn? on, bool stale, bool fromShow) => fromShow ? "show" : on == null ? "put" : stale ? "stale" : "yes";

    /// <summary>What goes to the Showcase of one of his designs: the paint as he wears it. Beneath: the factory look under it, 10 bytes as 20 hex letters: K1, skin, K2, wheels.</summary>
    public static Shared ForShare(string design)
    {
        lock (gate)
        {
            if (Origin(design) != null) throw new PaintException("This paint job is from the Showcase already. Only its creator can share it.");
            var l = Read();
            if (!Docs().TryGetValue(design, out var doc)) throw new PaintException("This design is not on this PC any more.");
            if (l.Designs.Where(d => d.Doc == design).MaxBy(d => d.Number) is not { } on || !Files(on.Id).All(File.Exists)) throw new PaintException("Put it on your car first, then share it.");
            if (doc.Time > File.GetLastWriteTimeUtc(Files(on.Id)[2])) throw new PaintException("You have changed this design since you put it on your car. Put it on once more, then share it.");
            var car = PaintFiles.Cars.FirstOrDefault(c => c.Type == on.Type) ?? throw new PaintException("This car is not in the Showcase.");
            if (new FileInfo(Files(on.Id)[2]).Length > MostCdz) throw new PaintException("This paint job is too large for the Showcase.");
            var cdz = File.ReadAllBytes(Files(on.Id)[2]);
            CheckShared(cdz, on.Type);
            if (Origin(DesignOf(cdz)) != null) throw new PaintException("This paint job is from the Showcase already. Only its creator can share it.");
            var w = on.Rest.Split(' ');      // K1 skin K2 wheel look NAME
            return new(cdz, w[0] + int.Parse(w[1], System.Globalization.CultureInfo.InvariantCulture).ToString("x2") + w[2] + w[3], on.Type, car.Name, doc.Name);
        }
    }

    // ---------------- out of the Showcase ----------------
    /// <summary>The name a paint file goes by among the players: the first 16 bytes of its SHA-256 (cdz\src\lib.rs).</summary>
    public static string DesignOf(byte[] cdz) => Convert.ToHexStringLower(SHA256.HashData(cdz).AsSpan(0, 16));

    /// <summary>Null, or why this paint job is of no use to him: before anything is fetched.</summary>
    public static string? WhyNot(int type) => PaintFiles.Cars.FirstOrDefault(c => c.Type == type) is not { } car ? "This paint job is for a car this Calypso does not know. Is there an update?"
        : PaintFiles.There(car) ? null : car.Title + " is not on this PC, so you cannot put this paint job on.";

    /// <summary>The number this paint job of the Showcase has on this PC, 0 = it was not fetched.</summary>
    public static int HasShown(string item)
    {
        lock (gate)
        {
            if (!Directory.Exists(Shown)) return 0;
            var l = Read();
            return Origins().Where(o => o.Value.Item == item).SelectMany(o => l.Designs.Where(d => d.Doc == o.Key && File.Exists(Files(d.Id)[2]))).Select(d => d.Number).DefaultIfEmpty(0).Max();
        }
    }

    /// <summary>A paint file from outside: head, planes, lengths and the heads of its pictures, as the game's reader wants them (cdz\src\lib.rs: open; jpeg.rs). Throws a sentence for the player. What passes here and is still no
    /// picture the game finds out itself: factory paint then.</summary>
    public static void CheckShared(byte[] cdz, int type)
    {
        if (Wrong(cdz, type) is not { } why) return;
        Log.Write("showcase: a paint file is refused: " + why);
        throw new PaintException("This paint job is damaged. Nothing on your car has changed.");
    }

    static string? Wrong(byte[] d, int type)
    {
        if (d.Length is < 36 or > MostCdz) return "size " + d.Length;
        if (!d.AsSpan(0, 4).SequenceEqual("CDZ1"u8)) return "no CDZ1";
        int car = BinaryPrimitives.ReadUInt16LittleEndian(d.AsSpan(4)), sheets = d[6], n = d[7], film = d[17], at = 24 + 12 * n, last = 0; int seen = 0;
        if (car != type || PaintFiles.Cars.All(c => c.Type != car)) return "for car " + car + " instead of " + type;
        if (sheets is < 1 or > 2 || n is < 1 or > 8 || film > 2 || (film == 0 && d.AsSpan(17, 7).ContainsAnyExcept((byte)0)) || at > d.Length) return "its head";
        for (int i = 0; i < n; i++)
        {
            var t = d.AsSpan(24 + 12 * i, 12); int what = t[0], log = t[2]; uint size = BinaryPrimitives.ReadUInt32LittleEndian(t[4..]);
            if (what <= last || what > 8 || t[3] != 0 || BinaryPrimitives.ReadUInt32LittleEndian(t[8..]) != 0) return "plane " + i;
            last = what;
            if (size == 0) { if (log != 0 || what is 1 or > 6) return "plane " + i + " is empty"; continue; }
            if (log is < 8 or > 11 || t[1] != 0 || size > (uint)(d.Length - at) || (film == 2 && what > 1 && log > 10)) return "plane " + i + ", its size";
            seen |= 1 << what;
            if (!IsPlane(d.AsSpan(at, (int)size), 1 << log, (1 << log) * sheets, what is 1 or > 6 ? 3 : 1)) return "plane " + i + ", its picture";
            at += (int)size;
        }
        if (at != d.Length) return (d.Length - at) + " bytes too many";
        return (seen & 2) == 0 ? "no colour" : (seen & 0x180) != (film == 2 ? 0x180 : 0) ? "the colours of its pearl" : null;
    }

    /// <summary>A plain JPEG of this size from its first to its last byte, nothing beside the picture in it.</summary>
    static bool IsPlane(ReadOnlySpan<byte> j, int w, int h, int colours)
    {
        if (j.Length < 100 || j[0] != 0xFF || j[1] != 0xD8 || j[^2] != 0xFF || j[^1] != 0xD9) return false;
        bool frame = false;
        for (int p = 2; p + 4 <= j.Length;)
        {
            int m = j[p + 1], len = j[p + 2] << 8 | j[p + 3];
            if (j[p] != 0xFF || len < 2 || p + 2 + len > j.Length) return false;
            var s = j.Slice(p + 4, len - 2);
            if (m == 0xC0) { if (frame || s.Length < 6 || s[0] != 8 || (s[1] << 8 | s[2]) != h || (s[3] << 8 | s[4]) != w || !(s[5] == colours || (colours == 1 && s[5] == 3)) || s.Length != 6 + 3 * s[5]) return false; frame = true; }
            else if (m == 0xDA) return frame;
            else if (m is not (0xDB or 0xC4 or 0xDD)) return false;
            p += 2 + len;
        }
        return false;
    }

    /// <summary>Puts a paint job of the Showcase on these pads' car. Returns its number, as PutOnCar does. Fetched before: the same number again.</summary>
    /// <param name="beneath">ForShare's 20 hex letters</param>
    /// <param name="jpeg">its picture, or null</param>
    public static int Wear(string item, string creator, string title, string beneath, byte[] cdz, byte[]? jpeg, IReadOnlyList<int> pads)
    {
        int type = cdz.Length < 24 ? 0 : BinaryPrimitives.ReadUInt16LittleEndian(cdz.AsSpan(4));
        CheckShared(cdz, type);
        if (WhyNot(type) is { } why) throw new PaintException(why);
        if (beneath.Length != 20 || !beneath.All(char.IsAsciiHexDigitLower) || beneath[6] != '0' || beneath[7] > 'b' || pads.Any(p => p is < 0 or > 3) || item.Length is 0 or > 64) throw new PaintException("This paint job is damaged. Nothing on your car has changed.");
        string words = beneath[..6] + " " + N(Convert.ToInt32(beneath[6..8], 16)) + " " + beneath[8..14] + " " + beneath[14..], design = DesignOf(cdz);
        var about = new JsonObject { ["item"] = item, ["creator"] = Tidy(creator, 40), ["title"] = Tidy(title, 40), ["type"] = type };
        lock (gate)
        {
            Directory.CreateDirectory(Shown);
            var l = Read();
            if (Docs().ContainsKey(design)) throw new PaintException("This paint job is damaged. Nothing on your car has changed.");      // an id of his own designs: cannot happen by accident
            if (jpeg != null && IsJpeg(jpeg)) WriteFile(ShownFile(design, ".jpg"), jpeg);
            WriteFile(ShownFile(design, ".json"), System.Text.Encoding.UTF8.GetBytes(about.ToJsonString()));
            var on = l.Designs.Where(d => d.Doc == design && d.Type == type).MaxBy(d => d.Number);
            if (on == null || !File.Exists(Files(on.Id)[2]))
            {
                var id = NewId(); WriteFile(Files(id)[2], cdz);
                int number = l.Next++;
                on = new(number, id, design, type, words + " " + Convert.ToHexStringLower(cdz.AsSpan(8, 16)) + " " + MenuName(title, number));
                l.Designs.Add(on);
                WriteDesigns(l);
            }
            bool old = Settle(l);
            foreach (int pad in pads) l.Chosen[(pad, type)] = on.Number;
            WriteChosen(l);
            if (old) WriteDesigns(l);
            Log.Write("designs: number " + on.Number + " for car " + type + " (" + on.Id + "), from the Showcase");
            return on.Number;
        }
    }

    /// <summary>One that is on this PC already, on the car again. Returns its number.</summary>
    public static int WearAgain(string design, IReadOnlyList<int> pads)
    {
        lock (gate)
        {
            var l = Read();
            if (Origin(design) == null || l.Designs.Where(d => d.Doc == design).MaxBy(d => d.Number) is not { } on || !File.Exists(Files(on.Id)[2])) throw new PaintException("This paint job is not on this PC any more. Get it from the Showcase again.");
            if (WhyNot(on.Type) is { } why) throw new PaintException(why);
            foreach (int pad in pads) l.Chosen[(pad, on.Type)] = on.Number;
            WriteChosen(l);
            return on.Number;
        }
    }

    /// <summary>The paint file of a downloaded one, for the page that shows it on the car.</summary>
    static byte[]? ShownPaint(string design)
    {
        lock (gate) return Origin(design) != null && Read().Designs.Where(d => d.Doc == design).MaxBy(d => d.Number) is { } on && new FileInfo(Files(on.Id)[2]) is { Exists: true, Length: <= MostCdz } f ? File.ReadAllBytes(f.FullName) : null;
    }

    static string Tidy(string s, int most) { s = string.Concat(s.Where(c => !char.IsControl(c) && !char.IsSurrogate(c) && char.GetUnicodeCategory(c) is not (System.Globalization.UnicodeCategory.Format or System.Globalization.UnicodeCategory.LineSeparator or System.Globalization.UnicodeCategory.ParagraphSeparator))).Trim(); return s.Length > most ? s[..most] : s; }

    // ---------------- those that are here ----------------
    static readonly Dictionary<string, (DateTime Time, FromShow? From)> origins = new();

    /// <summary>Is this design from the Showcase? With the gate.</summary>
    static FromShow? Origin(string design) => IsId(design) && Directory.Exists(Shown) && Origins().TryGetValue(design, out var f) ? f : null;

    static Dictionary<string, FromShow> Origins()
    {
        var found = new Dictionary<string, FromShow>();
        if (!Directory.Exists(Shown)) return found;
        foreach (var f in new DirectoryInfo(Shown).GetFiles("*.json"))
        {
            var id = Path.GetFileNameWithoutExtension(f.Name);
            if (!IsId(id)) continue;
            if (!origins.TryGetValue(id, out var known) || known.Time != f.LastWriteTimeUtc)
            {
                FromShow? from = null;
                try
                {
                    if (f.Length <= 4096 && JsonNode.Parse(File.ReadAllBytes(f.FullName)) is JsonObject o)
                        from = new(o["item"]?.GetValue<string>() ?? "", Tidy(o["creator"]?.GetValue<string>() ?? "", 40), Tidy(o["title"]?.GetValue<string>() ?? "", 40));
                }
                catch (Exception e) when (e is IOException or UnauthorizedAccessException) { continue; }
                catch (Exception e) when (e is JsonException or InvalidOperationException or FormatException) { }
                if (from == null) Log.Write("showcase: " + f.Name + " is damaged");
                origins[id] = known = (f.LastWriteTimeUtc, from ?? new("", "", ""));      // still none of his own
            }
            found[id] = known.From!;
        }
        return found;
    }

    /// <summary>The downloaded ones for List. With the gate.</summary>
    static IEnumerable<Design> ShownDesigns(Lists l)
    {
        foreach (var (design, from) in Origins())
        {
            if (l.Designs.Where(d => d.Doc == design).MaxBy(d => d.Number) is not { } on || !File.Exists(Files(on.Id)[2])) continue;
            yield return new Design(design, from.Title.Length > 0 ? from.Title : on.Rest.Split(' ', 6)[^1], PaintFiles.Cars.FirstOrDefault(c => c.Type == on.Type)?.Name ?? "", on.Type, File.GetLastWriteTimeUtc(Files(on.Id)[2]), on.Number,
                Wearing(l, on).Select(w => w.Pad).Order().ToArray(), false, "show", @from with { Wheel = on.Rest.Split(' ', 6)[3] });
        }
    }

    static byte[]? ShownPicture(string design) { lock (gate) { var f = ShownFile(design, ".jpg"); return File.Exists(f) ? File.ReadAllBytes(f) : null; } }

    /// <summary>Its description and its picture go with it.</summary>
    static void RemoveShown(string design) { if (Directory.Exists(Shown)) { Gone(ShownFile(design, ".json")); Gone(ShownFile(design, ".jpg")); } }
}
