// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Text;
using System.Text.Json.Nodes;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>The player's playlists for the game's page MUSIC. He pastes a link once; of it only what kind it is and its 22 letters
/// and digits are kept, in music\lists.txt ("playlist:..", a tab, its name), and that is all the game opens in Spotify. Name and
/// picture come from Spotify's public page for links in other pages (oEmbed): no key, no account.</summary>
public static class OwnMusic
{
    public const int Most = 48;
    public sealed record Item(string Address, string Name);

    static readonly object gate = new();
    static readonly Regex web = new(@"\Ahttps://open\.spotify\.com/(?:intl-[a-zA-Z]{2}(?:-[a-zA-Z]{2})?/)?(playlist|album|artist)/([0-9A-Za-z]{22})/?(?:\?[0-9A-Za-z_.~%&=+-]{0,400})?\z", RegexOptions.CultureInvariant);
    static readonly Regex app = new(@"\Aspotify:(playlist|album|artist):([0-9A-Za-z]{22})\z", RegexOptions.CultureInvariant);
    static readonly Regex kept = new(@"\A(playlist|album|artist):[0-9A-Za-z]{22}\z", RegexOptions.CultureInvariant);
    // nothing is followed anywhere else, and Spotify learns nothing but which list it is about
    static readonly HttpClient http = new(new SocketsHttpHandler { UseCookies = false, AllowAutoRedirect = false, ConnectTimeout = TimeSpan.FromSeconds(5) }) { Timeout = TimeSpan.FromSeconds(8) };

    public static string Dir => Path.Combine(Paths.Root, "music");
    static string ListFile => Path.Combine(Dir, "lists.txt");
    static string Cover(string address) => Path.Combine(Dir, address.Replace(':', '_') + ".jpg");

    /// <summary>"playlist:&lt;22&gt;" of a pasted link, or null and why.</summary>
    public static string? Address(string text, out string why)
    {
        why = ""; var t = text.Trim(); var m = web.Match(t); if (!m.Success) m = app.Match(t);
        if (m.Success) return m.Groups[1].Value + ":" + m.Groups[2].Value;
        why = Regex.IsMatch(t, @"spotify\.link/|spotify\.app\.link/") ? "That is a short link from the phone. In Spotify on the PC: the three dots, Share, Copy link."
            : Regex.IsMatch(t, @"\A(https://open\.spotify\.com/.*|spotify:)track[/:]") ? "That is one song. Playlists, albums and artists work here."
            : "That is no link to a playlist, an album or an artist on Spotify.";
        return null;
    }

    internal static bool Kept(string address) => kept.IsMatch(address);

    static string Clean(string? name)
    {
        var b = new StringBuilder(); foreach (var c in name ?? "") { if (b.Length >= 80) break; if (char.IsControl(c) || char.GetUnicodeCategory(c) == System.Globalization.UnicodeCategory.Format) { if (b.Length > 0 && b[^1] != ' ') b.Append(' '); } else b.Append(c); }
        if (b.Length > 0 && char.IsHighSurrogate(b[^1])) b.Length--; return b.ToString().Trim();
    }
    static string Kind(string address) => address[0] == 'p' ? "Playlist" : address[1] == 'l' ? "Album" : "Artist";

    public static List<Item> List()
    {
        lock (gate)
        {
            var l = new List<Item>(); string[] lines; try { if (new FileInfo(ListFile) is not { Exists: true, Length: < 65536 }) return l; lines = File.ReadAllLines(ListFile); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return l; }
            foreach (var line in lines) { var p = line.Split('\t', 2); if (!kept.IsMatch(p[0]) || l.Any(x => x.Address == p[0]) || l.Count >= Most) continue; var n = Clean(p.Length > 1 ? p[1] : ""); l.Add(new(p[0], n.Length > 0 ? n : Kind(p[0]))); }
            return l;
        }
    }
    static void Save(List<Item> l) { Directory.CreateDirectory(Dir); SafeFile.Write(ListFile, new UTF8Encoding(false).GetBytes(string.Concat(l.Select(i => i.Address + "\t" + i.Name + "\n")))); }

    /// <summary>A new list; what it is called, or null and why.</summary>
    public static async Task<(Item? Item, string Why)> Add(string link)
    {
        if (Address(link, out var why) is not { } a) return (null, why);
        if (List().FirstOrDefault(i => i.Address == a) is { } there) return (null, "\"" + there.Name + "\" is there already.");
        if (List().Count >= Most) return (null, "There are " + Most + " lists already. Remove one first.");
        var name = "";
        try
        {
            var page = JsonNode.Parse(await Load(new Uri("https://open.spotify.com/oembed?url=" + Uri.EscapeDataString("https://open.spotify.com/" + a.Replace(':', '/'))), 65536));
            name = Clean(page?["title"] is JsonValue v && v.TryGetValue<string>(out var s) ? s : "");
            if (page?["thumbnail_url"] is JsonValue p && p.TryGetValue<string>(out var u) && Uri.TryCreate(u, UriKind.Absolute, out var at) && Allowed(at))
            {
                var pic = await Load(at, 2 << 20);
                if (pic is [0xFF, 0xD8, 0xFF, ..] or [0x89, 0x50, 0x4E, 0x47, ..]) { Directory.CreateDirectory(Dir); SafeFile.Write(Cover(a), pic); }
            }
        }
        catch (Exception e) { Log.Write("lists: no name: " + e.Message); }      // a private list of his own (his Spotify plays it all the same), or no internet: he can name it himself
        lock (gate)
        {
            var l = List(); if (l.Any(i => i.Address == a)) return (null, "It is there already."); if (l.Count >= Most) return (null, "There are " + Most + " lists already.");
            if (name.Length == 0) { var k = Kind(a); var n = 1; while (l.Any(i => i.Name == k + " " + n)) n++; name = k + " " + n; }
            var item = new Item(a, name); l.Add(item); Save(l); return (item, "");
        }
    }
    internal static bool Allowed(Uri u) => u is { Scheme: "https", IsDefaultPort: true } && u.UserInfo.Length == 0 && (u.Host.EndsWith(".scdn.co", StringComparison.OrdinalIgnoreCase) || u.Host.EndsWith(".spotifycdn.com", StringComparison.OrdinalIgnoreCase));
    internal static async Task<byte[]> Load(Uri u, int most)
    {
        using var c = new CancellationTokenSource(TimeSpan.FromSeconds(8)); using var r = await http.GetAsync(u, HttpCompletionOption.ResponseHeadersRead, c.Token); r.EnsureSuccessStatusCode();
        using var s = await r.Content.ReadAsStreamAsync(c.Token); using var m = new MemoryStream(); var b = new byte[16384];
        for (int n; (n = await s.ReadAsync(b, c.Token)) > 0;) { m.Write(b, 0, n); if (m.Length > most) throw new InvalidDataException("too much of it"); }
        return m.ToArray();
    }

    public static void Rename(string address, string name) { lock (gate) { var l = List(); var i = l.FindIndex(x => x.Address == address); var n = Clean(name); if (i < 0 || n.Length == 0) return; l[i] = l[i] with { Name = n }; Save(l); } }
    public static void Remove(string address)
    {
        lock (gate) { var l = List(); if (l.RemoveAll(x => x.Address == address) == 0) return; Save(l); try { File.Delete(Cover(address)); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { } }
    }

    /// <summary>The folder whose songs the game plays (tm_music_folder.cpp): the chosen one, else Windows' own music folder.</summary>
    public static JsonObject Folder(string chosen) { var p = chosen.Length > 0 ? chosen : Environment.GetFolderPath(Environment.SpecialFolder.MyMusic, Environment.SpecialFolderOption.DoNotVerify); return new() { ["path"] = p, ["there"] = Os.Linux || Directory.Exists(p) }; }

    /// <summary>A list's picture for the page (https://disc.calypso/lists/playlist_&lt;22&gt;).</summary>
    public static bool TryPicture(string name, out byte[] body)
    {
        body = Array.Empty<byte>(); var a = name.Replace('_', ':'); if (!kept.IsMatch(a)) return false;
        var f = new FileInfo(Cover(a)); if (!f.Exists || f.Length > 2 << 20) return false; body = File.ReadAllBytes(f.FullName); return true;
    }

    public static JsonObject Node(Item? added = null)
    {
        var arr = new JsonArray(); foreach (var i in List()) arr.Add(new JsonObject { ["address"] = i.Address, ["kind"] = Kind(i.Address), ["name"] = i.Name, ["picture"] = File.Exists(Cover(i.Address)) });
        return new JsonObject { ["lists"] = arr, ["added"] = added?.Name, ["named"] = added == null || !Regex.IsMatch(added.Name, @"\A(Playlist|Album|Artist) \d+\z") };
    }
}
