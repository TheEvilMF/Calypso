using System.Security.Cryptography;
using System.Text;
using System.Text.Json.Nodes;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>The signed list of a version of Calypso (tools\update_list.py writes it): first line "CALYPSO-UPDATE-1 (signature)", then JSON
/// {product, version, id, date, news:[two lines], appimage (Linux only, may be missing), packs:{name:[bytes, sha256, [sha256 of each file in it]]}, files:{path:[bytes, sha256]}}. A pack is a zip whose entries are named by their sha256. The signature (ECDSA P-256, SHA-256) covers "CALYPSO-UPDATE-1\n" and the JSON
/// as it stands. What is not signed with our key, or names a file that an update may not touch, is no list at all.</summary>
public sealed class UpdateList
{
    public const string Mark = "CALYPSO-UPDATE-1";
    /// <summary>The launcher itself. On Linux it lies in engine/, and its list says so: neither takes the other's.</summary>
    public static string Launcher => Os.Linux ? "engine/linux/calypso" : "Calypso.exe";
    static string Product => Os.Linux ? "Calypso-Linux" : "Calypso";
    public required string Version; public required string Id; public required string[] News;
    public required SortedDictionary<string, (long Bytes, string Sha)> Files;
    /// <summary>What is loaded: a zip with these files in it (each named by its checksum).</summary>
    public sealed record Pack(string Name, long Bytes, string Sha, string[] Inside);
    public required Pack[] Packs;
    /// <summary>Linux: the oldest AppImage that is still good. Wine and the window's engine lie in it, and only a new AppImage brings newer ones. null: nothing is said about it.</summary>
    public string? AppImage;

    /// <summary>1.2.0 as something to compare; null: no version. (What we test with is called 1.2.0-test: the same place in the row.)</summary>
    public static (int, int, int)? Number(string? v)
    {
        var m = Regex.Match(v ?? "", @"^(\d{1,4})\.(\d{1,4})\.(\d{1,4})(-test)?\z", RegexOptions.CultureInvariant);
        return m.Success ? (int.Parse(m.Groups[1].Value), int.Parse(m.Groups[2].Value), int.Parse(m.Groups[3].Value)) : null;
    }
    public static bool Newer(string a, string? than) => Number(a) is { } x && Number(than) is { } y && x.CompareTo(y) > 0;

    /// <summary>May an update put this file there or take it away? Only what comes with Calypso: engine\, ui\, licenses\, balance\, the program and the texts beside it. Never the
    /// player's own (saves, designs, mods, game, settings), never a way out of the folder.</summary>
    public static bool Ours(string p)
    {
        if (p.Length is 0 or > 200 || !Regex.IsMatch(p, @"\A[A-Za-z0-9_+@()~,=. \-]+(/[A-Za-z0-9_+@()~,=. \-]+)*\z")) return false;
        var parts = p.Split('/');
        foreach (var n in parts)
            if (n.EndsWith('.') || n.EndsWith(' ') || n.StartsWith(' ') || Regex.IsMatch(n, @"\A(con|prn|aux|nul|com\d|lpt\d|conin\$|conout\$)(\.|\z)", RegexOptions.IgnoreCase)) return false;
        if (parts.Length > 1) return parts[0] is "engine" or "ui" or "licenses" or "balance" || p == "mods/README.txt";
        return p == "Calypso.exe" || p.EndsWith(".txt", StringComparison.Ordinal) || p.EndsWith(".example", StringComparison.Ordinal);
    }

    /// <summary>The list in these bytes, or an exception that says what is wrong with it (for the log).</summary>
    public static UpdateList Read(byte[] bytes, string key)
    {
        int nl = Array.IndexOf(bytes, (byte)'\n');
        if (nl is < 20 or > 400) throw new InvalidDataException("no list");
        var head = Encoding.ASCII.GetString(bytes, 0, nl).TrimEnd('\r').Split(' ');
        if (head.Length != 2 || head[0] != Mark) throw new InvalidDataException("no list of this kind");
        byte[] sig, pub;
        try { sig = Convert.FromBase64String(head[1]); pub = Convert.FromBase64String(key); } catch (FormatException) { throw new InvalidDataException("the signature cannot be read"); }
        var json = bytes[(nl + 1)..];
        using (var ec = ECDsa.Create())
        {
            ec.ImportSubjectPublicKeyInfo(pub, out _);
            if (ec.KeySize != 256 || !ec.VerifyData(Encoding.ASCII.GetBytes(Mark + "\n").Concat(json).ToArray(), sig, HashAlgorithmName.SHA256)) throw new InvalidDataException("not signed by us");
        }
        var o = JsonNode.Parse(json)!.AsObject(); var version = o["version"]!.GetValue<string>();
        if (o["product"]?.GetValue<string>() != Product || Number(version) == null) throw new InvalidDataException("not a version of Calypso");
        var files = new SortedDictionary<string, (long, string)>(StringComparer.OrdinalIgnoreCase); long all = 0;
        foreach (var (p, what) in o["files"]!.AsObject())
        {
            long n = what![0]!.GetValue<long>(); var sha = what[1]!.GetValue<string>(); all += n;
            if (!Ours(p) || n < 0 || !Regex.IsMatch(sha, @"\A[0-9a-f]{64}\z") || !files.TryAdd(p, (n, sha))) throw new InvalidDataException("a file that may not be in it: " + p);
        }
        if (files.Count > 30000 || all > 8L << 30) throw new InvalidDataException("too much of it");
        var packs = new List<Pack>(); var inside = new HashSet<string>();
        foreach (var (p, what) in o["packs"]!.AsObject())
        {
            var k = new Pack(p, what![0]!.GetValue<long>(), what[1]!.GetValue<string>(), what[2]!.AsArray().Select(x => x!.GetValue<string>()).ToArray());
            if (!Regex.IsMatch(p, @"\Aupdate-[A-Za-z0-9.\-]{1,100}\.zip\z") || k.Bytes is < 0 or > 2L << 30 || !Regex.IsMatch(k.Sha, @"\A[0-9a-f]{64}\z")) throw new InvalidDataException("a pack that may not be in it: " + p);
            packs.Add(k); inside.UnionWith(k.Inside);
        }
        if (files.FirstOrDefault(f => !inside.Contains(f.Value.Item2)) is { Key: not null } lost) throw new InvalidDataException("in no pack: " + lost.Key);
        foreach (var must in new[] { Launcher, "engine/release.json", "ui/index.html" }) if (!files.ContainsKey(must)) throw new InvalidDataException(must + " is not in it");
        return new UpdateList { Version = version, Id = o["id"]?.GetValue<string>() ?? "", News = (o["news"] as JsonArray ?? new()).Select(n => n!.GetValue<string>()).Take(2).ToArray(), Files = files, Packs = packs.ToArray(), AppImage = o["appimage"] is JsonValue a && a.TryGetValue<string>(out var good) && Number(good) != null ? good : null };
    }
}
