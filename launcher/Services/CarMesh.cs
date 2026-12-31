// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Buffers.Binary;
using System.Globalization;
using System.IO.Compression;
using System.Text;

namespace Calypso;

// The cars for the 3D view of the Paint Shop, made from the player's own files at the moment they are asked for.
// Twin of export_cvm.py + ngpmesh.py (our notes): same bytes for all 20 cars. The file formats are described in view3d.md beside them.

/// <summary>Reader for the game's .psarc archives (cars\*.psarc ...): a table of contents, then zlib blocks of 64 KB.</summary>
public sealed class Psarc
{
    readonly byte[] file, toc;
    readonly int blockSize, entrySize, count, sizeBytes;
    readonly string[] names;

    public Psarc(string path)
    {
        file = File.ReadAllBytes(path);
        if (file.Length < 32 || BinaryPrimitives.ReadUInt32BigEndian(file) != 0x50534152) throw new InvalidDataException(Path.GetFileName(path) + " is not a PSARC archive");
        int tocLength = Int(12);
        entrySize = Int(16); count = Int(20); blockSize = Int(24);
        if (tocLength < 32 || tocLength > file.Length || entrySize < 30 || count < 1 || (long)count * entrySize > tocLength - 32 || blockSize < 1024) throw new InvalidDataException("bad PSARC header");
        toc = file.AsSpan(32, tocLength - 32).ToArray();
        sizeBytes = blockSize <= 65536 ? 2 : 3;
        names = Encoding.UTF8.GetString(Read(0)).Split('\n');       // file 0 = the list of names
    }

    int Int(int at) => (int)BinaryPrimitives.ReadUInt32BigEndian(file.AsSpan(at));
    static long Big(ReadOnlySpan<byte> s) { long v = 0; foreach (byte b in s) v = v << 8 | b; return v; }

    /// <summary>The first file whose name ends with this (".ngp"), or null.</summary>
    public byte[]? ReadByEnding(string ending)
    {
        for (int i = 1; i < count && i <= names.Length; i++)
            if (names[i - 1].EndsWith(ending, StringComparison.OrdinalIgnoreCase)) return Read(i);
        return null;
    }

    byte[] Read(int index)
    {
        var e = toc.AsSpan(index * entrySize, entrySize);
        int block = (int)Big(e.Slice(16, 4));
        long size = Big(e.Slice(20, 5)), at = Big(e.Slice(25, 5));
        if (size > 1 << 28) throw new InvalidDataException("PSARC entry too large");
        var result = new byte[size];
        var parts = new List<(int From, int Length, int To)>();
        for (long done = 0; done < size; done += blockSize, block++)
        {
            int z = (int)Big(toc.AsSpan(count * entrySize + block * sizeBytes, sizeBytes)), n = z == 0 ? (int)Math.Min(blockSize, file.Length - at) : z;
            parts.Add(((int)at, n, (int)done));
            at += n;
        }
        Parallel.ForEach(parts, p =>
        {
            var room = result.AsSpan(p.To, (int)Math.Min(blockSize, size - p.To));
            if (file[p.From] != 0x78 || p.Length == blockSize) { file.AsSpan(p.From, Math.Min(p.Length, room.Length)).CopyTo(room); return; }      // stored as it is
            using var z = new ZLibStream(new MemoryStream(file, p.From, p.Length), CompressionMode.Decompress);
            z.ReadExactly(room);
        });
        return result;
    }
}

/// <summary>
/// One car of the disc as one file for the web page ("CVM1", little-endian): everything the page needs to draw it, place pictures on it and mix its paint.
///   'CVM1'  u32 length of the JSON  u32 length of the binary part  u32 0   JSON (padded with spaces to 16)   binary (every array starts on 16)
/// The car stands on its wheels, complete, without its hidden damage pieces. Unit = foot, x right, y forward, z up. Textures stay DXT as on the disc.
/// </summary>
public static class CarMesh
{
    /// <summary>Cars that can be painted: name, class number (900 + place in the game's tables), folder of its paint files under cars\.</summary>
    public static readonly IReadOnlyDictionary<string, (int Class, string Folder)> Cars = new Dictionary<string, (int, string)>
    {
        ["darkside"] = (900, "cab"), ["crimson"] = (901, "crimson"), ["bullet"] = (902, "grim"), ["tankcar"] = (904, "tankcar"), ["sweet"] = (905, "sweet"), ["towtruck"] = (908, "towtruck"), ["semi"] = (909, "semi"),
        ["muscle"] = (910, "muscle"), ["suv"] = (912, "suv"), ["roadboat"] = (913, "teranova"), ["classic"] = (914, "classic"), ["esport"] = (915, "esport"), ["ambu"] = (917, "ambu"), ["commvan"] = (918, "commvan"),
        ["hearse"] = (919, "hearse"), ["axel"] = (921, "axel"), ["heli"] = (924, "helia"),
    };

    /// <summary>The new cars of this port, each in a folder of its own under newcars\ that is laid out like USRDIR: name on the page, class number in its file (the disc's car it is built on), name of its folder and files.</summary>
    public static readonly IReadOnlyDictionary<string, (int Class, string File)> NewCars = new Dictionary<string, (int, string)>
    {
        ["crazy8"] = (914, "crazy8"), ["yellowjacket"] = (910, "yjacket"), ["twister"] = (901, "twister"), ["dragula"] = (910, "dragula"), ["mrslam"] = (910, "mrslam"), ["minion"] = (910, "minion"),
        ["dtooth"] = (910, "dtooth"), ["pizzaboy"] = (910, "pizzaboy"), ["spectre"] = (910, "spectre"), ["thumper"] = (910, "thumper"), ["wwidow"] = (910, "wwidow"),
    };

    const string SkinLetters = "abcduigh";
    const int Turret = 1521;                                        // the turret on the roof of Darkside and Juggernaut is a body of its own in the same place
    // How a car stands: the default pose of the file + these movements of the game (number, phase): springs a quarter pushed in, front wheels straight
    static readonly (int, double)[] Stand = { (4, .25), (5, .25), (6, .25), (7, .25), (41, .25), (42, .25), (43, .25), (44, .25), (8, .5), (10, .5) };
    static readonly (int, double)[] TruckNotRobot = { (300, 0) };   // Sweet Tooth's default pose is the robot; the first picture of movement 300 is the ice cream truck
    static readonly (int, double)[] TurretAhead = { (20, .5), (19, .25) };
    // Vermin's rocket with the rat on it is his special weapon: it lies in globals\globals.psarc (the second list of its root, node 4160) and the game puts it on the mount on the roof.
    // Where: read off his menu car in ui\ui.psarc, which stands in the same place as cars\commvan
    const int Rocket = 4160;
    static readonly Affine RocketPlace = new(new[] { 1, 0, 0, 0, 0.993960976600647, 0.10973431169986725, 0, -0.10973431169986725, 0.993960976600647, 0.07599999755620956, -3.382999897003174, 4.729000091552734 });

    sealed class Part { public int Mesh, Mat, First, Count, Joint, Wheel = -1, SwitchNo = -1, SwitchAt; public string Kind = ""; public double[] Lo = null!, Hi = null!; public bool Gun; }
    sealed record Picture(string Format, int W, int H, int Mips, bool Srgb, byte[] Data, int Offset);

    /// <summary>Makes the file for one car. usrDir = PS3_GAME\USRDIR of the player's disc, update = the same folder of the official updates (its files win), or null; newCars = the folder of <see cref="NewCars"/>, or null.</summary>
    /// <exception cref="KeyNotFoundException">no such car</exception>
    /// <exception cref="InvalidDataException">the file is not what it should be</exception>
    public static byte[] Export(string usrDir, string? update, string? newCars, string car)
    {
        bool ours = NewCars.TryGetValue(car, out var own);
        var (type, folder) = ours ? (own.Class, car) : Cars[car];
        string Disc(string rel) { rel = Os.Native(rel); var p = update == null ? null : Os.Find(Path.Combine(update, rel)); return p != null && (File.Exists(p) || Directory.Exists(p)) ? p : Os.Find(Path.Combine(usrDir, rel)); }
        string archive = ours ? Path.Combine(newCars ?? throw new FileNotFoundException("no newcars folder"), own.File, "cars", own.File + ".psarc")
                              : Disc(@"cars\" + (car == "semi" ? "cab" : car) + ".psarc");      // Juggernaut lies in cab.psarc; semi.psarc is an older copy of Darkside
        var c = new CarFile(new Psarc(archive), Disc(@"globals\texshare.stt"));
        var entries = c.Entries();
        int top = entries.FirstOrDefault(a => c.U16(a + 4) == type, entries[0]), gun = entries.FirstOrDefault(a => c.U16(a + 4) == Turret, -1);

        // everything that is drawn in the picture while the car is whole
        var todo = new List<(CarFile From, CarFile.Item Item, CarFile.MeshHead Head, int Extra)>();      // Extra: what is no part of the car's own body, 100 = the turret, 200 = the rocket
        void Take(CarFile c, int entry, (int, double)[] moves, int extra)
        {
            foreach (var it in c.Scene(entry, false, moves))
            {
                if ((it.Mask & 1) == 0) continue;                   // a stand-in for the shadow maps
                var h = c.Mesh(it.Mesh);
                if (h.Material >= 0 && h.IndexCount >= 3) todo.Add((c, extra == 200 ? it with { Matrix = it.Matrix.Then(RocketPlace) } : it, h, extra));
            }
        }
        Take(c, top, car == "sweet" ? TruckNotRobot.Concat(Stand).ToArray() : Stand, 0);
        if (gun >= 0) Take(c, gun, TurretAhead, 100);
        if (car == "commvan") { var all = new CarFile(new Psarc(Disc(@"globals\globals.psarc")), Disc(@"globals\texshare.stt"), true); Take(all, all.Thing(Rocket), Array.Empty<(int, double)>(), 200); }

        // the paint sheet = first texture of the mesh whose node has the number 78: that is how the game itself finds the place for its mixture
        var sheet = c.Scene(top, true, Array.Empty<(int, double)>()).Where(it => c.U16(it.Node + 4) == 78).Select(it => c.Mat(c.Mesh(it.Mesh).Material).Pass.Textures.First().Value.Tex.Key).First();
        // the game turns wheel k with movement k (0..3) and pushes it with 4 + k; the helicopter has no movement 4: its 0 and 2 are the rotors
        int skeleton = c.FirstSkeleton(top);
        var spin = new HashSet<int>[4];
        for (int k = 0; k < 4; k++) spin[k] = skeleton >= 0 && c.Moved(skeleton, 4).Count > 0 ? c.Moved(skeleton, k) : new HashSet<int>();

        var pos = new List<float>(); var uv = new List<float>(); var uv1 = new List<float>(); var idx = new List<uint>();
        var nrm = new List<sbyte>(); var tan = new List<sbyte>(); var col = new List<byte>();
        var parts = new List<Part>(); var mats = new List<CarFile.Look>(); var pictures = new List<Picture>();
        var matNo = new Dictionary<(CarFile, int), int>(); var texNo = new Dictionary<(char, uint), int>(); var switches = new Dictionary<int, int>();

        int TextureNo(CarFile c, CarFile.Tex t, bool srgb)
        {
            if (texNo.TryGetValue(t.Key, out int n)) return n;
            pictures.Add(new Picture(t.Format, t.W, t.H, t.Mips, srgb, c.Data(t), (int)t.Offset));
            return texNo[t.Key] = pictures.Count - 1;
        }
        int MaterialNo(CarFile c, int at)
        {
            if (matNo.TryGetValue((c, at), out int n)) return n;
            var look = c.LookOf(at, sheet);
            foreach (var role in CarFile.Look.Roles)
                if (look.Tex.TryGetValue(role, out var t) && t.Format is "DXT1" or "DXT5") look.TexNo[role] = TextureNo(c, t!, role is "color" or "scratch");
            look.Sheet = look.Tex.TryGetValue("color", out var k) && k.Key == sheet;
            mats.Add(look);
            return matNo[(c, at)] = mats.Count - 1;
        }

        var keys = new Dictionary<VertexKey, uint>(); var place = new Dictionary<int, uint>(); var mine = new List<uint>();
        bool Glassy((CarFile From, CarFile.Item, CarFile.MeshHead Head, int) t) => t.From.LookOf(t.Head.Material, sheet).Kind is "glass" or "effect";
        foreach (var (from, it, h, extra) in todo.Where(t => !Glassy(t)).Concat(todo.Where(Glassy)))      // see-through things last
        {
            int mi = MaterialNo(from, h.Material), first = idx.Count, start = pos.Count / 3;
            bool skin = h.Flags == 2;
            var m = skin ? Affine.One : it.Matrix;
            var bones = skin ? from.Skin(h, it.Matrices) : null;
            CarFile.Attr? A(int slot) => h.Attrs.TryGetValue(slot, out var a) ? a : null;
            var aPos = A(0); var aNrm = skin ? null : A(2); var aCol = A(3);
            var aTan = skin ? null : h.Attrs.Where(a => a.Key > 8 && a.Value is { Type: 4, Count: 4 }).Select(a => a.Value).FirstOrDefault();      // the slot after the last UV set
            bool hasTan = skin ? bones!.HasTangents : aTan != null;
            var uvs = h.Attrs.Where(a => a.Value.Type == 3).Select(a => a.Key).ToList();      // Attrs is sorted by slot
            var aUv = uvs.Count > 0 ? A(uvs[0]) : null; var aUv1 = uvs.Count > 1 ? A(uvs[1]) : null;
            if (uvs.Count > 2 && from.Mat(h.Material).Pass.Program is 0x3F0D or 0x1F0D or 0x0F0D && uvs.Contains(10)) aUv1 = A(10);      // the UV set of the dirt picture of these programs
            bool mirrored = m.Determinant <= 0;

            void Direction(List<sbyte> to, double x, double y, double z, bool turned)
            {
                if (!turned) (x, y, z) = m.Turn(x, y, z);
                double l = Math.Sqrt(x * x + y * y + z * z); l = l > 1e-6 ? 127 / l : 0;
                to.Add((sbyte)Math.Floor(x * l + .5)); to.Add((sbyte)Math.Floor(y * l + .5)); to.Add((sbyte)Math.Floor(z * l + .5));
            }
            void Bytes(List<sbyte> to, ReadOnlySpan<byte> b) => Direction(to, b[0] / 127.5 - 1, b[1] / 127.5 - 1, b[2] / 127.5 - 1, false);
            void Half2(List<float> to, CarFile.Attr? a, int v)
            {
                if (a == null) { to.Add(0); to.Add(0); return; }
                var b = a.At(v); to.Add(HalfFloat(b)); to.Add(HalfFloat(b[2..]));
            }

            keys.Clear(); place.Clear(); mine.Clear();
            for (int i = 0; i < h.IndexCount; i++)
            {
                int v = h.Index(i);
                if (!place.TryGetValue(v, out uint j))
                {
                    var key = skin ? new VertexKey(v) : new VertexKey(aPos!.At(v), aNrm, aTan, aUv, aUv1, aCol, v);
                    if (!keys.TryGetValue(key, out j))
                    {
                        keys[key] = j = (uint)(start + keys.Count);
                        double x, y, z;
                        if (skin) (x, y, z) = bones!.Places[v];
                        else { var b = aPos!.At(v); x = S16(b) * h.Scale + h.X; y = S16(b[2..]) * h.Scale + h.Y; z = S16(b[4..]) * h.Scale + h.Z; }
                        (x, y, z) = m.Apply(x, y, z);
                        pos.Add((float)x); pos.Add((float)y); pos.Add((float)z);
                        if (skin) { var n = bones!.Normals[v]; Direction(nrm, n.X, n.Y, n.Z, true); } else if (aNrm != null) Bytes(nrm, aNrm.At(v)); else { nrm.Add(0); nrm.Add(0); nrm.Add(127); }
                        nrm.Add(0);
                        int hand = 1;
                        if (!hasTan) { tan.Add(0); tan.Add(0); tan.Add(0); }
                        else if (skin) { var t = bones!.Tangents[v]; Direction(tan, t.X, t.Y, t.Z, true); hand = t.Sign; }
                        else { var b = aTan!.At(v); Bytes(tan, b); hand = b[3] >= 128 ? 1 : -1; }
                        tan.Add((sbyte)(mirrored ? -127 * hand : 127 * hand));
                        Half2(uv, aUv, v); Half2(uv1, aUv1, v);
                        if (aCol != null) { var b = aCol.At(v); for (int k = 0; k < 4; k++) col.Add(b[k]); } else { col.Add(255); col.Add(0); col.Add(255); col.Add(255); }
                    }
                    place[v] = j;
                }
                mine.Add(j);
            }
            mine.RemoveRange(mine.Count / 3 * 3, mine.Count % 3);
            if (!CounterClockwise(mine, pos, nrm)) for (int k = 0; k < mine.Count; k += 3) (mine[k + 1], mine[k + 2]) = (mine[k + 2], mine[k + 1]);
            idx.AddRange(mine);

            var p = new Part { Mesh = it.Mesh, Mat = mi, Kind = mats[mi].Kind, First = first, Count = mine.Count, Joint = it.Joint + extra, Gun = extra == 100, Lo = new[] { 1e30, 1e30, 1e30 }, Hi = new[] { -1e30, -1e30, -1e30 } };
            for (int k = start * 3; k < pos.Count; k++) { p.Lo[k % 3] = Math.Min(p.Lo[k % 3], pos[k]); p.Hi[k % 3] = Math.Max(p.Hi[k % 3], pos[k]); }
            for (int j = extra > 0 ? 0 : it.Joint; j > 0 && p.Wheel < 0; j = it.Parents[j - 1]) p.Wheel = Array.FindIndex(spin, s => s.Contains(j));
            if (it.SwitchNode >= 0) { if (!switches.TryGetValue(it.SwitchNode, out p.SwitchNo)) switches[it.SwitchNode] = p.SwitchNo = switches.Count; p.SwitchAt = it.SwitchChild; }
            parts.Add(p);
        }

        // tyres: at a joint that carries a rim, the plain parts that reach the outer edge; without a rim, those with the game's shared tyre picture
        double Size(Part p) => Math.Max(p.Hi[1] - p.Lo[1], p.Hi[2] - p.Lo[2]);
        int tread = texNo.TryGetValue(('s', 0x31A880), out int tn) ? tn : -1;
        foreach (var p in parts.Where(p => p.Kind == "metal"))
        {
            var mates = parts.Where(q => q.Joint == p.Joint && q.Joint > 0).ToList();
            if (mats[p.Mat].TexNo.GetValueOrDefault("color", -2) == tread || mates.Any(q => q.Kind == "rim") && Size(p) > .97 * mates.Max(Size)) p.Kind = "tyre";
        }
        var shown = parts.Where(p => p.Kind != "effect" && p.SwitchAt == 0).ToList();
        double[] lo = Enumerable.Range(0, 3).Select(k => shown.Min(p => p.Lo[k])).ToArray(), hi = Enumerable.Range(0, 3).Select(k => shown.Max(p => p.Hi[k])).ToArray();

        // paint files: the car in white and the protection picture
        var dir = ours ? Path.Combine(newCars!, own.File, "cars", own.File) : Disc(@"cars\" + folder);
        var files = Directory.Exists(dir) ? Directory.GetFiles(dir).Select(f => Path.GetFileName(f)!).Order(StringComparer.Ordinal).ToList() : new List<string>();
        string prefix = files.FirstOrDefault(f => f.EndsWith("_colr.rtt", StringComparison.Ordinal))?[..^9] ?? "";
        int Own(string role)
        {
            if (!files.Contains(prefix + "_" + role + ".rtt")) return -1;
            var b = File.ReadAllBytes(Path.Combine(dir, prefix + "_" + role + ".rtt"));
            pictures.Add(new Picture("DXT5", BinaryPrimitives.ReadUInt16BigEndian(b.AsSpan(8)), BinaryPrimitives.ReadUInt16BigEndian(b.AsSpan(10)), b[14], true, b, 128));
            return pictures.Count - 1;
        }
        int white = Own("colr"), protect = Own("prot");
        var skins = SkinLetters.Where(s => files.Contains($"{prefix}_{s}_sk.rtt"));

        // ---- write it down
        var bin = new MemoryStream(1 << 24);
        int Put(ReadOnlySpan<byte> b) { while (bin.Length % 16 != 0) bin.WriteByte(0); int at = (int)bin.Length; bin.Write(b); return at; }
        static ReadOnlySpan<byte> Raw<T>(List<T> l) where T : unmanaged => System.Runtime.InteropServices.MemoryMarshal.AsBytes(System.Runtime.InteropServices.CollectionsMarshal.AsSpan(l));
        var j2 = new Json();
        j2.Open('{').Key("car").Text(car).Key("type").Int(type).Key("vertices").Int(pos.Count / 3).Key("indices").Int(idx.Count).Key("lo").Numbers(lo).Key("hi").Numbers(hi).Key("arrays").Open('{');
        void Array_(string name, int at, string t, int n) => j2.Key(name).Open('{').Key("at").Int(at).Key("type").Text(t).Key("n").Int(n).Close('}');
        Array_("pos", Put(Raw(pos)), "f32", 3); Array_("nrm", Put(Raw(nrm)), "s8", 4); Array_("tan", Put(Raw(tan)), "s8", 4); Array_("uv", Put(Raw(uv)), "f32", 2); Array_("uv1", Put(Raw(uv1)), "f32", 2); Array_("col", Put(Raw(col)), "u8", 4); Array_("index", Put(Raw(idx)), "u32", 1);
        j2.Close('}').Key("sheet").Int(texNo[sheet]).Key("base").Int(white).Key("protect").Int(protect).Key("folder").Text(folder).Key("prefix").Text(prefix).Key("skins").Open('[');
        foreach (char s in skins) j2.Text(s.ToString());
        j2.Close(']').Key("switches").Int(switches.Count).Key("mats").Open('[');
        foreach (var q in mats) q.Write(j2);
        j2.Close(']').Key("tex").Open('[');
        foreach (var t in pictures)
        {
            int size = DxtSize(t.W, t.H, t.Mips, t.Format == "DXT5");
            j2.Open('{').Key("fmt").Text(t.Format).Key("w").Int(t.W).Key("h").Int(t.H).Key("mips").Int(t.Mips).Key("srgb").Bool(t.Srgb).Key("at").Int(Put(t.Data.AsSpan(t.Offset, size))).Key("size").Int(size).Close('}');
        }
        j2.Close(']').Key("parts").Open('[');
        foreach (var p in parts)
        {
            j2.Open('{').Key("mesh").Int(p.Mesh).Key("mat").Int(p.Mat).Key("kind").Text(p.Kind).Key("first").Int(p.First).Key("count").Int(p.Count).Key("lo").Numbers(p.Lo).Key("hi").Numbers(p.Hi).Key("joint").Int(p.Joint);
            if (p.Wheel >= 0) j2.Key("wheel").Int(p.Wheel);
            if (p.SwitchNo >= 0) j2.Key("switch").Open('[').Int(p.SwitchNo).Int(p.SwitchAt).Close(']');
            if (p.Gun) j2.Key("gun").Bool(true);
            j2.Close('}');
        }
        var json = Encoding.UTF8.GetBytes(j2.Close(']').Close('}').ToString());
        Put(default);
        int jsonLength = (json.Length + 15) / 16 * 16, binLength = (int)bin.Length;
        var result = new byte[16 + jsonLength + binLength];
        "CVM1"u8.CopyTo(result);
        BinaryPrimitives.WriteInt32LittleEndian(result.AsSpan(4), jsonLength); BinaryPrimitives.WriteInt32LittleEndian(result.AsSpan(8), binLength);
        json.CopyTo(result, 16); result.AsSpan(16 + json.Length, jsonLength - json.Length).Fill((byte)' ');
        bin.GetBuffer().AsSpan(0, binLength).CopyTo(result.AsSpan(16 + jsonLength));
        return result;
    }

    /// <summary>Do the triangles of a part run counter-clockwise seen from outside (= from where the normals point)? The files have both; decided by the majority.</summary>
    static bool CounterClockwise(List<uint> t, List<float> pos, List<sbyte> nrm)
    {
        int votes = 0;
        for (int k = 0; k < t.Count; k += 3)
        {
            int a = (int)t[k], b = (int)t[k + 1], c = (int)t[k + 2];
            double P(int v, int i) => pos[v * 3 + i];
            double ax = P(b, 0) - P(a, 0), ay = P(b, 1) - P(a, 1), az = P(b, 2) - P(a, 2), bx = P(c, 0) - P(a, 0), by = P(c, 1) - P(a, 1), bz = P(c, 2) - P(a, 2);
            double N(int i) => nrm[a * 4 + i] + nrm[b * 4 + i] + nrm[c * 4 + i];
            votes += (ay * bz - az * by) * N(0) + (az * bx - ax * bz) * N(1) + (ax * by - ay * bx) * N(2) > 0 ? 1 : -1;
        }
        return votes >= 0;
    }

    static int DxtSize(int w, int h, int mips, bool five)
    {
        int n = 0;
        for (int i = 0; i < mips; i++) n += Math.Max(1, (Math.Max(1, w >> i) + 3) / 4) * Math.Max(1, (Math.Max(1, h >> i) + 3) / 4) * (five ? 16 : 8);
        return n;
    }

    static short S16(ReadOnlySpan<byte> b) => BinaryPrimitives.ReadInt16BigEndian(b);
    static float HalfFloat(ReadOnlySpan<byte> b) { var h = BinaryPrimitives.ReadHalfBigEndian(b); return Half.IsFinite(h) ? (float)h : float.IsNegative((float)h) ? -0f : 0f; }

    /// <summary>All numbers of a vertex as they are in the file: equal vertices are written once.</summary>
    readonly struct VertexKey : IEquatable<VertexKey>
    {
        readonly ulong a, b, c, d, e;
        public VertexKey(int v) { a = (ulong)v; b = c = d = e = 0; }
        public VertexKey(ReadOnlySpan<byte> pos, CarFile.Attr? nrm, CarFile.Attr? tan, CarFile.Attr? uv, CarFile.Attr? uv1, CarFile.Attr? col, int v)
        {
            Span<byte> s = stackalloc byte[40]; s.Clear(); int n = 0;
            void Add(Span<byte> to, ReadOnlySpan<byte> x) { x.CopyTo(to[n..]); n += x.Length; }
            Add(s, pos); if (nrm != null) Add(s, nrm.At(v)); if (tan != null) Add(s, tan.At(v)); if (uv != null) Add(s, uv.At(v)); if (uv1 != null) Add(s, uv1.At(v)); if (col != null) Add(s, col.At(v));
            var u = System.Runtime.InteropServices.MemoryMarshal.Cast<byte, ulong>(s); a = u[0]; b = u[1]; c = u[2]; d = u[3]; e = u[4];
        }
        public bool Equals(VertexKey o) => a == o.a && b == o.b && c == o.c && d == o.d && e == o.e;
        public override bool Equals(object? o) => o is VertexKey k && Equals(k);
        public override int GetHashCode() => HashCode.Combine(a, b, c, d, e);
    }

    /// <summary>Writes JSON with numbers of at most five decimals (never an exponent), so that the file is the same everywhere.</summary>
    internal sealed class Json
    {
        readonly StringBuilder s = new(1 << 16);
        bool comma;
        Json Next(string x) { if (comma) s.Append(','); s.Append(x); comma = true; return this; }
        public Json Open(char c) { if (comma) s.Append(','); s.Append(c); comma = false; return this; }
        public Json Close(char c) { s.Append(c); comma = true; return this; }
        public Json Key(string k) { if (comma) s.Append(','); s.Append('"').Append(k).Append("\":"); comma = false; return this; }
        public Json Text(string x) => Next("\"" + x + "\"");
        public Json Int(long x) => Next(x.ToString(CultureInfo.InvariantCulture));
        public Json Bool(bool x) => Next(x ? "true" : "false");
        public Json Number(double v)
        {
            long a = (long)Math.Floor(Math.Abs(v) * 100000 + .5);
            if (a == 0) return Next("0");
            string x = (a / 100000).ToString(CultureInfo.InvariantCulture);
            if (a % 100000 != 0) x += ("." + (a % 100000).ToString("00000", CultureInfo.InvariantCulture)).TrimEnd('0');
            return Next(v < 0 ? "-" + x : x);
        }
        public Json Numbers(IEnumerable<double> l) { Open('['); foreach (double v in l) Number(v); return Close(']'); }
        public override string ToString() => s.ToString();
    }
}

/// <summary>Turning, size and place as the game keeps them: rows = where x, y and z go, then the place (row vectors, "first a, then b" = a.Then(b)).</summary>
readonly struct Affine
{
    readonly double[] m;
    public Affine(double[] twelve) { m = twelve; }
    public static readonly Affine One = new(new double[] { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 });
    public static Affine Move(double x, double y, double z) => new(new double[] { 1, 0, 0, 0, 1, 0, 0, 0, 1, x, y, z });
    public double this[int i] => m[i];
    public double Determinant => m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
    public (double, double, double) Turn(double x, double y, double z) => (x * m[0] + y * m[3] + z * m[6], x * m[1] + y * m[4] + z * m[7], x * m[2] + y * m[5] + z * m[8]);
    public (double, double, double) Apply(double x, double y, double z) => (x * m[0] + y * m[3] + z * m[6] + m[9], x * m[1] + y * m[4] + z * m[7] + m[10], x * m[2] + y * m[5] + z * m[8] + m[11]);
    public Affine Then(Affine b)
    {
        var r = new double[12];
        for (int i = 0; i < 4; i++)
        {
            double x = m[3 * i], y = m[3 * i + 1], z = m[3 * i + 2]; int w = i == 3 ? 1 : 0;
            for (int k = 0; k < 3; k++) r[3 * i + k] = x * b.m[k] + y * b.m[3 + k] + z * b.m[6 + k] + w * b.m[9 + k];
        }
        return new Affine(r);
    }
    /// <summary>Size about the origin, then a move.</summary>
    public Affine Sized(double size, double x, double y, double z) { var r = m.Select(v => v * size).ToArray(); r[9] += x; r[10] += y; r[11] += z; return new Affine(r); }
    /// <summary>The angles of the game: X, then Y, then Z - or Z, X, Y.</summary>
    public static Affine Angles(double x, double y, double z, bool xyz)
    {
        double cx = Math.Cos(x), sx = Math.Sin(x), cy = Math.Cos(y), sy = Math.Sin(y), cz = Math.Cos(z), sz = Math.Sin(z);
        Affine X = new(new[] { 1, 0, 0, 0, cx, sx, 0, -sx, cx, 0, 0, 0 }), Y = new(new[] { cy, 0, -sy, 0, 1, 0, sy, 0, cy, 0, 0, 0 }), Z = new(new[] { cz, sz, 0, -sz, cz, 0, 0, 0, 1, 0, 0, 0 });
        return xyz ? X.Then(Y).Then(Z) : Z.Then(X).Then(Y);
    }
}

/// <summary>The game's car file: name.ngp (nodes, materials, a part of the vertices) + name.vram (vertices, textures) + name.ptr (which addresses point where) + the textures all cars share. Big-endian; pointers are relative to themselves.</summary>
sealed class CarFile
{
    readonly byte[] d, vram, share;
    readonly Dictionary<uint, char> where = new();                  // address of a pointer -> what it points into: n = .ngp, v = .vram, s = shared; N, V = the same of globals.psarc, so that its textures do not get mixed up with the car's
    readonly int root;
    readonly Dictionary<int, Material> materials = new();
    readonly Dictionary<int, Look> looks = new();

    /// <param name="globals">the models all matches share, globals\globals.psarc: built like a car</param>
    public CarFile(Psarc archive, string sharePath, bool globals = false)
    {
        byte[] Need(string ending) => archive.ReadByEnding(ending) ?? throw new InvalidDataException("no " + ending + " in the archive");
        d = Need(".ngp"); vram = Need(".vram"); share = File.ReadAllBytes(sharePath);
        var p = Need(".ptr"); uint W(int i) => BinaryPrimitives.ReadUInt32BigEndian(p.AsSpan(4 * i));
        int at = 6;
        foreach (var (n, who) in new[] { (5, '4'), (4, globals ? 'N' : 'n'), (3, globals ? 'V' : 'v'), (2, '1'), (1, 's') })
            for (uint i = 0, count = W(n); i < count; i++) where[W(at++)] = who;
        root = Rel(0x14);
    }

    public uint U32(int a) => BinaryPrimitives.ReadUInt32BigEndian(d.AsSpan(a));
    public int S32(int a) => BinaryPrimitives.ReadInt32BigEndian(d.AsSpan(a));
    public int U16(int a) => BinaryPrimitives.ReadUInt16BigEndian(d.AsSpan(a));
    double F(int a) => BinaryPrimitives.ReadSingleBigEndian(d.AsSpan(a));
    double[] F(int a, int n) { var r = new double[n]; for (int i = 0; i < n; i++) r[i] = F(a + 4 * i); return r; }
    int Rel(int a) => a + S32(a);
    /// <summary>4x4 -> the 12 numbers used here.</summary>
    Affine Matrix(int a) { var m = F(a, 16); return new Affine(new[] { m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10], m[12], m[13], m[14] }); }

    public List<int> Entries() => d[root] == 9 ? Enumerable.Range(0, d[root + 1]).Select(i => Rel(root + 8 + 4 * i)).ToList() : new List<int> { root };

    /// <summary>The model with this number (a node of type 4) in one of the lists of the root.</summary>
    public int Thing(int number)
    {
        foreach (int list in Entries().Where(a => d[a] == 9))
            for (int i = 0; i < d[list + 1]; i++) { int a = Rel(list + 8 + 4 * i); if (d[a] == 4 && U16(a + 4) == number) return a; }
        throw new InvalidDataException("no model " + number);
    }

    // ---------------------------------------------------------------- textures and materials
    public sealed record Tex(string Format, int W, int H, int Mips, bool Cube, char Where, uint Offset) { public (char, uint) Key => (Where, Offset); }
    public byte[] Data(Tex t) => t.Where switch { 'n' or 'N' => d, 'v' or 'V' => vram, 's' => share, _ => throw new InvalidDataException("texture without a place") };

    public sealed class Pass { public int Program, Shader; public readonly SortedDictionary<int, (Tex Tex, uint Sampler)> Textures = new(); public readonly SortedDictionary<int, double[]> Numbers = new(); }
    public sealed class Material { public int Id; public Pass Pass = null!; }

    Tex Texture(int a)
    {
        string f = d[a] switch { 0x86 or 0xA6 => "DXT1", 0x87 => "DXT3", 0x88 or 0xA8 => "DXT5", _ => "?" };
        return new Tex(f, U16(a + 8), U16(a + 10), d[a + 1], d[a + 3] != 0, where.GetValueOrDefault((uint)a + 20, '-'), U32(a + 20));
    }

    /// <summary>A material: its number and its main pass (the first one there is) with textures and numbers by parameter number.</summary>
    public Material Mat(int a)
    {
        if (materials.TryGetValue(a, out var m)) return m;
        int slot = Enumerable.Range(0, 7).First(i => U32(a + 4 + 4 * i) != 0), p = Rel(a + 4 + 4 * slot), size = U16(p + 12), data = U16(p + 14), n = (data - 16) / 8;
        var q = new Pass { Shader = Rel(p), Program = U16(p + 8) };
        for (int k = 0; k < n; k++)
        {
            int e = p + 16 + 8 * k, id = U16(e), off = U16(e + 4), at = p + data + off;
            if ((U16(e + 2) & 0x100) == 0)
            {
                uint v = U32(at);
                if (v != 0 && Rel(at) >= 0 && Rel(at) < d.Length - 24) q.Textures[id] = (Texture(Rel(at)), U32(at + 8)); else if (v != 0) q.Numbers[id] = F(at, 1);
                continue;
            }
            int end = size - data;
            for (int i = 0; i < n; i++) { int o = U16(p + 16 + 8 * i + 4); if (o > off && o < end) end = o; }
            q.Numbers[id] = F(at, Math.Clamp((end - off) / 4, 1, 4));
        }
        return materials[a] = new Material { Id = U16(a), Pass = q };
    }

    /// <summary>What a material is (kind) and what its textures are for, read from the lists of its main pass (view3d.md 2).</summary>
    public sealed class Look
    {
        public static readonly string[] Roles = { "color", "normal", "scratch", "mask", "cut" };
        public string Kind = "metal"; public int Id, Wear, Shade; public double[] Spec = new double[5]; public bool Cube, Sheet; public double? Alpha, Power; public double[]? Glow, Tint, Tint2;
        public readonly Dictionary<string, Tex> Tex = new(); public readonly Dictionary<string, int> TexNo = new();
        internal void Write(CarMesh.Json j)
        {
            j.Open('{').Key("kind").Text(Kind).Key("id").Int(Id).Key("spec").Numbers(Spec).Key("cube").Bool(Cube).Key("matt").Bool(!Cube).Key("wear").Int(Wear).Key("shade").Int(Shade);
            if (Alpha is double a) j.Key("alpha").Number(a);
            if (Glow != null) j.Key("glow").Numbers(Glow);
            if (Tint != null) j.Key("tint").Numbers(Tint);
            if (Power is double w) j.Key("power").Number(w);
            if (Tint2 != null) j.Key("tint2").Numbers(Tint2);
            foreach (var r in Roles) if (TexNo.TryGetValue(r, out int n)) j.Key(r).Int(n);
            j.Key("sheet").Bool(Sheet).Close('}');
        }
    }

    static double Fine(double v) => double.IsFinite(v) && Math.Abs(v) < 1e5 && (v == 0 || Math.Abs(v) > 1e-5) ? v : 0;

    public Look LookOf(int at, (char, uint) sheet)
    {
        if (looks.TryGetValue(at, out var e)) return e;
        var m = Mat(at); var p = m.Pass; int id = m.Id, prog = p.Program; e = new Look { Id = id }; var r = e.Tex;
        var all = p.Textures.Values.Where(t => t.Tex.Where != '-').ToList();
        bool cube = e.Cube = all.Any(t => t.Tex.Cube), see = (id & 0x10) != 0;      // see = drawn see-through
        var flat = all.Where(t => !t.Tex.Cube).Select(t => (t.Tex, Srgb: t.Sampler >> 16 == 0x01C4)).ToList();      // sampler word 01C4.... = sRGB = a colour
        var srgb = flat.Where(t => t.Srgb).Select(t => t.Tex).ToList(); var lin = flat.Where(t => !t.Srgb).Select(t => t.Tex).ToList(); bool first = flat.Count > 0 && flat[0].Srgb, anySrgb = srgb.Count > 0;
        Tex Pull(List<Tex> l, int i) { var t = l[i]; l.RemoveAt(i); return t; }
        if (srgb.Count == 0 && lin.Count > 0) r["color"] = Pull(lin, 0); else if (srgb.Count > 0) r["color"] = Pull(srgb, first ? 0 : srgb.Count - 1);
        if (srgb.Count > 0) r["scratch"] = srgb[0];
        if (r.ContainsKey("color") && anySrgb)
        {
            int k = id == 51 ? -1 : lin.FindIndex(t => t.Format == "DXT1" && t.W >= 64); if (k >= 0) r["cut"] = Pull(lin, k);
            k = prog is 0x010D or 0x030D or 0x0309 or 0x150D ? -1 : lin.FindIndex(t => t.Format == "DXT5"); if (k >= 0) r["normal"] = Pull(lin, k);      // these programs have no tangents, so no normal map
        }
        if (lin.Count > 0) r["mask"] = lin[^1];

        var nums = p.Numbers.Where(x => x.Key < 900).Select(x => x.Value).ToList(); var three = nums.Where(v => v.Length >= 3).ToList(); var S = nums.Select(v => Fine(v[0])).ToList(); double At(int k) => k < S.Count ? S[k] : 0; int n = all.Count;
        bool lamp = id == 11 && prog == 0x170D, bar = id == 51 && prog == 0x070D, body = r.ContainsKey("color") && first && r.ContainsKey("normal") && r.ContainsKey("scratch");
        if (id is 1 or 49) e.Kind = "effect";                       // flares of lamps; the net of the shield round the whole car
        else if (see && cube) e.Kind = "glass";
        else if (see && !(r.ContainsKey("cut") && prog == 0x130D || prog == 0x070D && r.TryGetValue("normal", out var nm) && nm.W > 64)) e.Kind = "effect";      // what stays: chain link in the rear window, blades of the rotor
        else if (lamp) e.Kind = "light";
        else if (TakesWheelColour(p.Shader)) e.Kind = "rim";
        else if (prog == 0x170D) e.Kind = "chrome";
        else e.Kind = r.TryGetValue("color", out var c) && c.Key == sheet ? "paint" : "metal";

        bool pane = id == 51 && prog == 0x150D, two = r.ContainsKey("scratch") && n == 4 && prog is 0x170D or 0x070D; int z = prog == 0x150D && n == 4 || n == 6 ? 1 : 0;
        // the numbers of the material, read out of the programs: exponent, strength of the highlight, reflection, and then
        e.Spec = body ? new[] { At(0), At(1), At(2), At(3), At(4) }          // power of the edge, how much of the reflection is missing straight on
            : two ? new[] { At(0), At(1), At(2), At(3), 0 }                  // chrome, rims: how much of the picture itself is seen
            : lamp ? new[] { At(0), At(1), At(4), At(3), At(5) }             // share of the lens in the picture, depth of the bulb behind the lens
            : pane ? new[] { At(z), At(z + 1), At(z + 3), At(z + 2), 0 }     // thickness
            : bar ? new[] { At(0), At(1), At(3), -1, 0 }                     // -1 = the thickness is vertex A
            : new[] { At(z), At(z + 1), cube ? At(z + 2) : 0, 0, 0 };
        bool dull = prog is 0x3F0D or 0x030D or 0x0F0D && id != 1;
        e.Wear = body ? 1 : two ? 2 : dull && r.ContainsKey("mask") ? 3 : 0;      // 1 scratches that cover the colour, 2 colour * min(1, G + scratch), 3 colour * min(1, R + mask)
        e.Shade = body || two && prog == 0x170D ? 3 : two ? 2 : dull || prog == 0x010D && !cube ? 1 : 0;      // vertex channel that darkens the colour: 1 G, 2 B, 3 B with the damage
        if (see && prog == 0x010D && n == 3) e.Alpha = .5;          // Outlaw's windows
        double[] Colour(double[] v) => v.Take(3).Select(Fine).ToArray();
        if (lamp && three.Count > 1) { e.Glow = Colour(three[0]); e.Tint = Colour(three[1]); e.Power = At(2); if (three.Count > 2) e.Tint2 = Colour(three[2]); }      // power 0: the game sets it while it runs (lights that blink)
        else if (bar && three.Count > 0) { e.Glow = Colour(three[0]); double top = e.Glow.Max(); e.Tint = top > 0 ? e.Glow.Select(x => x / top).ToArray() : new double[] { 1, 1, 1 }; }
        else if (!body && (id != 51 || pane) && three.Count > 0 && e.Kind != "rim") e.Tint = Colour(three[0]);
        return looks[at] = e;
    }

    /// <summary>Has the program a parameter the game fills with the wheel colour (meaning 26 hex)?</summary>
    bool TakesWheelColour(int program)
    {
        int t = program + U16(program + 14);
        for (int i = 0; i < d[program] + d[program + 1]; i++) if (d[t + 8 * i + 6] == 0x26) return true;
        return false;
    }

    // ---------------------------------------------------------------- skeletons
    /// <summary>Movement number -> its address. A number that is there twice: the first one.</summary>
    Dictionary<int, int> Clips(int h)
    {
        var r = new Dictionary<int, int>();
        for (int i = 0; i < U16(h); i++) if (U32(h + 0x24 + 4 * i) != 0) { int a = Rel(h + 0x24 + 4 * i); r.TryAdd(U16(a), a); }
        return r;
    }

    /// <summary>The numbers of a pose: per joint f32 x, y, z, size; other channels (visible or not); per joint s16 turns. The default pose with movements put on it one after the other.</summary>
    byte[] Posed(int h, (int Clip, double Phase)[] moves)
    {
        var w = d.AsSpan(Rel(h + 16), U16(h + 2)).ToArray(); var clips = Clips(h);
        foreach (var (clip, phase) in moves)
        {
            if (!clips.TryGetValue(clip, out int p)) continue;
            int frames = U16(p + 2), step = U16(p + 6), list = Rel(p + 0x14), still = Rel(p + 0x18), moving = Rel(p + 0x1C), n0 = U16(list), n1 = U16(list + 2), n2 = U16(list + 4), n3 = U16(list + 6), to = list + 8;
            double t = phase * (frames - 1); int k = Math.Min((int)t, Math.Max(0, frames - 2)); t -= k; int a = moving + step * k, b = frames > 1 ? a + step : a;
            for (int j = 0; j < n0; j++, to += 2) d.AsSpan(still + 4 * j, 4).CopyTo(w.AsSpan(U16(to)));
            for (int j = 0; j < n1; j++, to += 2) d.AsSpan(still + 4 * n0 + 2 * j, 2).CopyTo(w.AsSpan(U16(to)));
            for (int j = 0; j < n2; j++, to += 2) { double x = F(a + 4 * j), y = F(b + 4 * j); BinaryPrimitives.WriteSingleBigEndian(w.AsSpan(U16(to)), (float)(x + (y - x) * t)); }
            for (int j = 0; j < n3; j++, to += 2) { short x = (short)U16(a + 4 * n2 + 2 * j), y = (short)U16(b + 4 * n2 + 2 * j); short v = unchecked((short)(y - x)); BinaryPrimitives.WriteInt16BigEndian(w.AsSpan(U16(to)), unchecked((short)(int)Math.Floor(x + v * t + .5))); }
        }
        return w;
    }

    /// <summary>Joints (from 1) that a movement moves or turns.</summary>
    public HashSet<int> Moved(int h, int clip)
    {
        var r = new HashSet<int>();
        if (!Clips(h).TryGetValue(clip, out int p)) return r;
        int joints = U16(h + 10) / 0x80, turns = 4 * U16(Rel(h + 24) + 2), list = Rel(p + 0x14), n = U16(list) + U16(list + 2) + U16(list + 4) + U16(list + 6);
        for (int i = 0; i < n; i++) { int o = U16(list + 8 + 2 * i); if (o < 16 * joints) r.Add(o / 16 + 1); else if (o >= turns) r.Add((o - turns) / 6 + 1); }
        return r;
    }

    sealed class Pose { public Affine[] Slots = Array.Empty<Affine>(); public double[] Visible = Array.Empty<double>(); public int[] Parents = Array.Empty<int>(), Joints = Array.Empty<int>(); }

    /// <summary>Matrix of a joint = bind^-1 * turn * place * size + move, then its parent's.</summary>
    Pose Rest(int template, int instance, (int, double)[] moves)
    {
        int h = Rel(template + instance - 0x20 + 12), nj = U16(h + 10) / 0x80, bind = Rel(h + 20), tree = Rel(h + 24), slots = Rel(h + 28), nm = U16(slots), nv = U16(slots + 2), turns = 4 * U16(tree + 2);
        var p = Posed(h, moves); double Fp(int a) => BinaryPrimitives.ReadSingleBigEndian(p.AsSpan(a)); double Angle(int a) => BinaryPrimitives.ReadInt16BigEndian(p.AsSpan(a)) * Math.PI / 32768;
        var w = new Affine[nj + 1]; w[0] = Affine.One; var r = new Pose { Parents = new int[nj], Slots = new Affine[nm], Joints = new int[nm], Visible = new double[nv] };
        for (int i = 0; i < nj; i++)
        {
            bool xyz = i >= 64 || (U16(tree + 4 + 2 * (i >> 4)) >> (i & 15) & 1) != 0; int q = turns + 6 * i;
            var m = Matrix(bind + 16 + 0x80 * i).Then(Affine.Angles(Angle(q), Angle(q + 2), Angle(q + 4), xyz)).Then(Matrix(bind + 16 + 0x80 * i + 0x40));
            r.Parents[i] = U16(tree + 12 + 2 * i); w[i + 1] = m.Sized(Fp(16 * i + 12), Fp(16 * i), Fp(16 * i + 4), Fp(16 * i + 8)).Then(w[r.Parents[i]]);
        }
        for (int k = 0; k < nm; k++) { r.Joints[k] = U16(slots + 4 + 2 * k); r.Slots[k] = w[r.Joints[k]]; }
        for (int k = 0; k < nv; k++) r.Visible[k] = Fp(U16(slots + 4 + 2 * nm + 2 * k));
        return r;
    }

    public int FirstSkeleton(int entry)
    {
        if (U32(entry + 0x2C) == 0 || U32(entry + 0x28) == 0) return -1;
        int list = Rel(entry + 0x28); return U16(list) == 0 ? -1 : Rel(Rel(entry + 0x2C) + (int)U32(list + 8) + 12);
    }

    // ---------------------------------------------------------------- the tree of nodes
    /// <summary>One mesh of the car as it stands. Mask: passes that draw it (1 picture, 2 shadow maps). Joint from 1, 0 = none.</summary>
    public sealed record Item(int Mesh, int Node, Affine Matrix, int Joint, int[] Parents, Affine[] Matrices, int Mask, int SwitchNode, int SwitchChild);
    readonly record struct State(bool Shown, int Mask, int Joint, int SwitchNode, int SwitchChild);

    /// <summary>Everything an entry shows, in its default pose with movements put on it. all = also the hidden pieces (damage, folded weapons, the other shape of a car that changes).</summary>
    public List<Item> Scene(int entry, bool all, (int, double)[] moves)
    {
        var list = new List<Item>(); int template = U32(entry + 0x2C) != 0 ? Rel(entry + 0x2C) : 0; var none = new Pose(); int depth = 0;
        void Kids(int at, int n, Affine m, State st, Pose pose, int delta) { for (int i = 0; i < n; i++) if (U32(at + 4 * i) != 0) Go(Rel(at + 4 * i), m, st, pose, delta); }
        void Go(int a, Affine m, State st, Pose pose, int delta)
        {
            if (++depth > 200) throw new InvalidDataException("node tree too deep");
            int n = d[a + 1];
            switch (d[a])
            {
                case 0x06: if (st.Shown || all) list.Add(new Item(Rel(a + 8), a, m, st.Joint, pose.Parents, pose.Slots, st.Mask, st.SwitchNode, st.SwitchChild)); break;
                case 0x09: Kids(a + 8, n, m, st, pose, delta); break;
                case 0x07: Kids(a + 8, 1, m, st with { Mask = st.Mask & U16(a + 12) }, pose, delta); break;
                case 0x04: case 0x10: Kids(a + 12, 1, m, st, pose, delta); break;
                case 0x1C: Kids(a + 12, n, m, st, pose, delta); break;      // a wheel: stand-in for the shadow, rim, tyre
                case 0x0A: Kids(a + 8, 1, m, st, pose, delta); break;
                case 0x01: if (n > 0) Kids(Rel(a + 0x18) + 12, 1, m, st, pose, delta); break;      // levels of detail: the nearest one
                case 0x02: { var f = F(a + 8, 3); Kids(a + 24, n, Affine.Move(f[0], f[1], f[2]).Then(m), st, pose, delta); break; }
                case 0x0E: Kids(a + 0x38, n, new Affine(F(a + 8, 12)).Then(m), st, pose, delta); break;
                case 0x11: { var f = F(a + 8, 8); Kids(a + 0x28, n, new Affine(new[] { f[0], 0, 0, 0, f[1], 0, 0, 0, f[2], f[4] - f[4] * f[0], f[5] - f[5] * f[1], f[6] - f[6] * f[2] }).Then(m), st, pose, delta); break; }      // size about a point
                case 0x03: Kids(a + 0x10, n, m, st, Rest(template, U16(a + 8) + delta, moves), delta); break;
                case 0x05:
                {
                    int mo = U16(a + 8), vo = U16(a + 10);
                    if (mo != 0xFFFF) { st = st with { Joint = pose.Joints[mo / 0x40] }; m = pose.Slots[mo / 0x40]; }
                    if (vo != 0xFFFF && pose.Visible[(vo - 0x40 * pose.Slots.Length) / 4] == 0) st = st with { Shown = false };
                    Kids(a + 0x10, n, m, st, pose, delta); break;
                }
                case 0x0B: for (int i = 0; i < n; i++) Kids(a + 12 + 4 * i, 1, m, st with { SwitchNode = a, SwitchChild = i }, pose, delta); break;      // the game turns it: lamps, glass
                case 0x0D: for (int i = 0; i < n; i++) Kids(a + 16 + 4 * i, 1, m, st with { Shown = st.Shown && i == 0 }, pose, delta); break;      // a thing that breaks, child 0 = whole
                case 0x0F: Kids(a + 12, n, m, st, pose, delta + S32(a + 8)); break;      // a branch used again with its own instance data
            }
            depth--;
        }
        Go(entry, Affine.One, new State(true, 255, 0, -1, 0), none, 0);
        return list;
    }

    // ---------------------------------------------------------------- meshes
    public sealed class Attr
    {
        public int Type, Stride, Count, Size, Offset; public byte[] Data = null!;
        public ReadOnlySpan<byte> At(int v) => Data.AsSpan(Offset + v * Stride, Size);
    }
    public sealed class MeshHead
    {
        public int At, Flags, Material = -1, IndexCount, VertexCount, IndexOffset; public double X, Y, Z, Scale; public byte[] IndexData = null!; public readonly SortedDictionary<int, Attr> Attrs = new();
        public int Index(int i) => BinaryPrimitives.ReadUInt16BigEndian(IndexData.AsSpan(IndexOffset + 2 * i));
    }

    public MeshHead Mesh(int a)
    {
        bool older = U32(a) is 1 or 7;                               // flags, material, origin, scale instead of origin, scale, flags, material
        int o = older ? a + 8 : a, f = older ? a : a + 16, km = f + 4; var h = new MeshHead { At = a, X = F(o), Y = F(o + 4), Z = F(o + 8), Scale = F(o + 12), Flags = (int)U32(f), Material = U32(km) != 0 ? Rel(km) : -1 };
        int c = h.Flags == 2 ? a + 64 : a + 32;                      // skinned: the head of the vertex data sits 0x20 further on
        h.IndexCount = (int)U32(c); h.VertexCount = (int)U32(c + 4); h.IndexData = d[c + 11] != 0 ? d : vram; h.IndexOffset = (int)U32(c + 12);
        for (int p = c + 16; d[p + 5] != 0 && where.ContainsKey((uint)p + 8); p += 12)
        {
            int type = U16(p + 2), n = d[p + 5];
            h.Attrs[U16(p)] = new Attr { Type = type, Stride = d[p + 4], Count = n, Size = n * (type is 3 or 5 ? 2 : 1), Data = d[p + 6] != 0 ? d : vram, Offset = (int)U32(p + 8) };
        }
        return h;
    }

    public sealed class Skinned { public (double X, double Y, double Z)[] Places = null!, Normals = null!; public (double X, double Y, double Z, int Sign)[] Tangents = null!; public bool HasTangents; }

    /// <summary>A mesh that hangs on several joints, in the pose given by the matrices of its skeleton.</summary>
    public Skinned Skin(MeshHead h, Affine[] slots)
    {
        int a = h.At, nb = U16(a + 0x30), n = U16(a + 0x32), stride = d[a + 0x34] == 3 ? 20 : 16, inverse = Rel(a + 0x1C), w = Rel(a + 0x20), p = Rel(a + 0x24);
        var bones = Enumerable.Range(0, nb).Select(k => Matrix(inverse + 0x40 * k).Then(slots[k])).ToArray();
        var r = new Skinned { Places = new (double, double, double)[n], Normals = new (double, double, double)[n], Tangents = new (double, double, double, int)[n], HasTangents = stride == 20 };
        for (int i = 0; i < n; i++, p += stride)
        {
            int k = d[w]; var m = new double[12]; double sum = 0, rest = 0;
            for (int j = 0; j < k - 1; j++) sum += d[w + 1 + j] / 255.0;
            rest = 1 - sum;                                          // the last weight is what is missing to 1
            for (int j = 0; j < k; j++) { double q = j < k - 1 ? d[w + 1 + j] / 255.0 : rest; var b = bones[d[w + k + j]]; for (int e = 0; e < 12; e++) m[e] += b[e] * q; }
            w += 2 * k; var x = new Affine(m);
            r.Places[i] = x.Apply(F(p), F(p + 4), F(p + 8));
            (double, double, double) Vec(int o) => x.Turn(d[o] / 127.5 - 1, d[o + 1] / 127.5 - 1, d[o + 2] / 127.5 - 1);
            r.Normals[i] = Vec(p + 12);
            if (stride == 20) { var (tx, ty, tz) = Vec(p + 16); r.Tangents[i] = (tx, ty, tz, d[p + 19] >= 128 ? 1 : -1); }
        }
        return r;
    }
}
