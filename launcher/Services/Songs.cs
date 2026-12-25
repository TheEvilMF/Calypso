using System.Globalization;
using System.Text;
using System.Text.Json;

namespace Calypso;

/// <summary>
/// One song of the game's music folder. Index = position in <see cref="Songs.List"/> (stable for a given disc);
/// File = full path of the .xvag on the player's disc; Title/Artist for display ("Title - Artist").
/// </summary>
public sealed record SongInfo(int Index, string File, string Title, string Artist)
{
    /// <summary>True for the game's own score / menu music (tmx_*, shell), false for the licensed songs.</summary>
    public bool Score { get; init; }
    /// <summary>Length in seconds from the XVAG header (0 if it could not be read).</summary>
    public double Seconds { get; init; }
    /// <summary>Where the launcher's page can play it (served by <see cref="AssetServer"/>).</summary>
    public string Url => AssetServer.MusicUrl(Index);
}

/// <summary>
/// The music on the player's disc: $discRoot\USRDIR\audio\streams\music\*.xvag. Each song is there twice, _mc2 (stereo,
/// one MP3 stream) and _mc4 (4 channels = two interleaved stereo layers); only the _mc2 files are listed (TM 2012: 31 =
/// 14 licensed songs + the menu theme "shell" + 16 tmx_* score tracks, see the table). Titles/artists come from a table
/// keyed by the file stem; files not in it get a title cleaned up from the file name.
/// </summary>
public static class Songs
{
    public const string ScoreArtist = "Twisted Metal Score";
    public const string FallbackArtist = "Twisted Metal Soundtrack";

    /// <summary>Stem (file name without "_mc2.xvag") -> title, artist, score. List order = playlist order (licensed first).</summary>
    static readonly (string Stem, string Title, string Artist, bool Score)[] Table =
    {
        ("white_zombie_more_human",      "More Human than Human",        "White Zombie",       false),
        ("rob_zombie_dragula",           "Dragula",                      "Rob Zombie",         false),
        ("sepultura_mask",               "Mask",                         "Sepultura",          false),
        ("judas_priest_riding_on_wind",  "Riding on the Wind",           "Judas Priest",       false),
        ("nwa_straight_outta_compton",   "Straight Outta Compton",       "N.W.A",              false),
        ("iggy_pop_cold_metal",          "Cold Metal",                   "Iggy Pop",           false),
        ("sammy_hagar_heavy_metal",      "Heavy Metal",                  "Sammy Hagar",        false),
        ("sammy_hagar_cant_drive_55",    "I Can't Drive 55",             "Sammy Hagar",        false),
        ("av_sevenfold_natural_killer",  "Natural Born Killer",          "Avenged Sevenfold",  false),
        ("airbourne_raise_the_flag",     "Raise the Flag",               "Airbourne",          false),
        ("wolfmother_california_queen",  "California Queen",             "Wolfmother",         false),
        ("wolfgang_gartner_frenetica",   "Frenetica",                    "Wolfgang Gartner",   false),
        ("gface_killah_champ",           "The Champ",                    "Ghostface Killah",   false),
        ("john_spencer_dont_smile",      "Don't Smile",                  "Jon Spencer",        false),
        ("shell",                        "Main Menu Theme",              ScoreArtist,          true),
        ("tmx_get_twisted_vox",          "Get Twisted",                  ScoreArtist,          true),
        ("tmx_get_twisted_inst",         "Get Twisted (Instrumental)",   ScoreArtist,          true),
        ("tmx_gents_start_weapons",      "Gentlemen, Start Your Weapons", ScoreArtist,         true),
        ("tmx_ready_set_destroy",        "Ready, Set, Destroy",          ScoreArtist,          true),
        ("tmx_race_to_destruction",      "Race to Destruction",          ScoreArtist,          true),
        ("tmx_hell_on_wheels",           "Hell on Wheels",               ScoreArtist,          true),
        ("tmx_motorpsycho",              "Motorpsycho",                  ScoreArtist,          true),
        ("tmx_carmageddon",              "Carmageddon",                  ScoreArtist,          true),
        ("tmx_bruise_control",           "Bruise Control",               ScoreArtist,          true),
        ("tmx_roadkill",                 "Roadkill",                     ScoreArtist,          true),
        ("tmx_shoot_to_kill",            "Shoot to Kill",                ScoreArtist,          true),
        ("tmx_shotgunner",               "Shotgunner",                   ScoreArtist,          true),
        ("tmx_deathwish",                "Deathwish",                    ScoreArtist,          true),
        ("tmx_object_identified",        "Object Identified",            ScoreArtist,          true),
        ("tmx_waiting_2_die",            "Waiting 2 Die",                ScoreArtist,          true),
        ("tmx_boom",                     "Boom",                         ScoreArtist,          true),
    };

    /// <summary>The music folder under a disc root (PS3_GAME folder), whether it exists or not.</summary>
    public static string MusicDir(string discRoot) => Os.Find(Path.Combine(discRoot, "USRDIR", "audio", "streams", "music"));

    /// <summary>
    /// The playable songs on the disc, in playlist order (table order, then unknown files by name). Empty when the disc
    /// root or the music folder is missing. Reads only directory entries and the first bytes of each file.
    /// </summary>
    public static IReadOnlyList<SongInfo> List(string discRoot)
    {
        if (string.IsNullOrWhiteSpace(discRoot)) return Array.Empty<SongInfo>();
        string dir = MusicDir(discRoot);
        if (!Directory.Exists(dir)) return Array.Empty<SongInfo>();

        // stem (lower case, without "_mc2") -> full path; stereo _mc2 files, or files with no _mcN suffix at all
        var byStem = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        string[] files;
        try { files = Directory.GetFiles(dir, "*.xvag", new EnumerationOptions { MatchCasing = MatchCasing.CaseInsensitive, AttributesToSkip = 0, IgnoreInaccessible = false }); }
        catch (Exception) { return Array.Empty<SongInfo>(); }
        foreach (var f in files)
        {
            string name = Path.GetFileNameWithoutExtension(f);
            string stem;
            if (name.EndsWith("_mc2", StringComparison.OrdinalIgnoreCase)) stem = name[..^4];
            else if (HasMcSuffix(name)) continue;           // _mc4 etc.: interleaved layers, not a plain MP3
            else stem = name;
            if (stem.Length == 0) continue;
            // prefer the _mc2 file if a bare one with the same stem also exists
            if (!byStem.ContainsKey(stem) || name.EndsWith("_mc2", StringComparison.OrdinalIgnoreCase)) byStem[stem] = f;
        }

        var list = new List<SongInfo>(byStem.Count);
        foreach (var t in Table)
        {
            if (!byStem.Remove(t.Stem, out var path)) continue;
            list.Add(Make(list.Count, path, t.Title, t.Artist, t.Score));
        }
        foreach (var kv in byStem.OrderBy(k => k.Key, StringComparer.OrdinalIgnoreCase))
        {
            bool score = kv.Key.StartsWith("tmx_", StringComparison.OrdinalIgnoreCase);
            list.Add(Make(list.Count, kv.Value, CleanTitle(kv.Key), score ? ScoreArtist : FallbackArtist, score));
        }
        return list;
    }

    /// <summary>
    /// The list as JSON for the page: [{"index":0,"title":"...","artist":"...","url":"https://disc.calypso/music/0.mp3",
    /// "file":"white_zombie_more_human_mc2.xvag","score":false,"seconds":266.5}, ...] (file = name only, no path).
    /// Written with Utf8JsonWriter (no reflection, safe under trimming).
    /// </summary>
    public static string ToJson(IReadOnlyList<SongInfo> songs)
    {
        ArgumentNullException.ThrowIfNull(songs);
        using var ms = new MemoryStream();
        using (var w = new Utf8JsonWriter(ms))
        {
            w.WriteStartArray();
            foreach (var s in songs)
            {
                w.WriteStartObject();
                w.WriteNumber("index", s.Index);
                w.WriteString("title", s.Title);
                w.WriteString("artist", s.Artist);
                w.WriteString("url", s.Url);
                w.WriteString("file", Path.GetFileName(s.File));
                w.WriteBoolean("score", s.Score);
                w.WriteNumber("seconds", s.Seconds);
                w.WriteEndObject();
            }
            w.WriteEndArray();
        }
        return Encoding.UTF8.GetString(ms.GetBuffer(), 0, (int)ms.Length);
    }

    static SongInfo Make(int index, string path, string title, string artist, bool score)
    {
        double seconds = 0;
        try
        {
            var info = Xvag.ReadInfo(path);
            if (!info.IsMpeg || !info.IsSingleStream) return new SongInfo(index, path, title, artist) { Score = score, Seconds = 0 };
            seconds = Math.Round(info.Seconds, 1);
        }
        catch (Exception) { /* unreadable header: still listed; serving it will fail with a 404 */ }
        return new SongInfo(index, path, title, artist) { Score = score, Seconds = seconds };
    }

    static bool HasMcSuffix(string name)
    {
        int i = name.LastIndexOf("_mc", StringComparison.OrdinalIgnoreCase);
        if (i < 0 || i + 3 >= name.Length) return false;
        for (int k = i + 3; k < name.Length; k++) if (!char.IsAsciiDigit(name[k])) return false;
        return true;
    }

    /// <summary>"tmx_waiting_2_die" -> "Waiting 2 Die"; known short prefixes (tmx_) dropped.</summary>
    static string CleanTitle(string stem)
    {
        string s = stem;
        if (s.StartsWith("tmx_", StringComparison.OrdinalIgnoreCase)) s = s[4..];
        var words = s.Split(new[] { '_', '-', ' ' }, StringSplitOptions.RemoveEmptyEntries);
        var sb = new StringBuilder();
        foreach (var w in words)
        {
            if (sb.Length > 0) sb.Append(' ');
            sb.Append(char.ToUpper(w[0], CultureInfo.InvariantCulture));
            if (w.Length > 1) sb.Append(w, 1, w.Length - 1);
        }
        return sb.Length > 0 ? sb.ToString() : stem;
    }
}
