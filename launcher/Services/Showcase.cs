// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Globalization;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>The Showcase, the players' paint jobs on the server: this side of it. One connection (ShowLine.cs) for as long as the page is up; it is opened when something is asked, a minute after the page was left it is
/// closed, and when nobody is there it is tried again quietly. Pictures lie in cache\showcase\{server}\ ({id}.jpg, {id}_small.jpg: they never change), at most 200 MB, the oldest go; lists are remembered for some seconds.
/// Everything here waits for the network: only on threads where nothing else waits (ShowMessages.cs). What it throws for the player is a PaintException with a whole sentence.</summary>
public static class Showcase
{
    public const int MostTitle = 24, MostText = 200, MostPicture = 307_200, MostSmall = 61_440, MostCdz = 1 << 20;
    const int Part = 24, Notes = 30; const long MostCache = 200L << 20;
    static readonly int[] again = { 15, 30, 60, 120 };

    public static event Action? Changed;                                        // the state
    public static event Action<string, string?, int>? Busy;                     // what, id, percent

    static readonly object gate = new(), connecting = new();
    static ShowLine? line; static bool shown; static string open = "asking"; static string? note; static int tries; static long failed = long.MinValue / 2;
    static string? name; static bool write; static int have, most = 30, today = 10; static bool hasBeen; static long since;
    static readonly Timer retry = new(_ => Try()), leave = new(_ => { lock (gate) if (shown) return; Drop(); });
    static Func<(string Server, string Name)> ask = () => ("", "");
    static bool onlyHere;

    /// <param name="who">the server's address as Calypso.json has it, and the name of the settings</param>
    /// <param name="onlyHere">a run for pictures or tests (--shot): no server but one of this PC's own is asked</param>
    public static void Use(Func<(string Server, string Name)> who, bool onlyHere) { ask = who; Showcase.onlyHere = onlyHere; }

    // ---------------- where, and as whom ----------------
    /// <summary>As the game reads it (np_vlan_start): host[:port], the port behind the last colon.</summary>
    internal static (string Host, int Port) Where(string server)
    {
        int c = server.LastIndexOf(':'), port = 36100; if (c < 0) return (server, port);
        if (int.TryParse(server.AsSpan(c + 1), NumberStyles.None, CultureInfo.InvariantCulture, out int p) && p is > 0 and < 65536) port = p;
        return (server[..c], port);
    }
    static string Server { get { var s = ask().Server; return s.Length > 0 ? s : Paths.OnlineServer; } }
    static bool Here(string host) => host.StartsWith("127.", StringComparison.Ordinal);
    static bool Fits(string n) => n.Length is >= 3 and <= 16 && char.IsAsciiLetter(n[0]) && n.All(c => char.IsAsciiLetterOrDigit(c) || c is '-' or '_');

    // ---------------- the state ----------------
    public static JsonObject State()
    {
        lock (gate) return new JsonObject
        {
            ["open"] = open, ["name"] = name, ["write"] = write && open == "open", ["why"] = open == "open" && !write ? NoName : null, ["note"] = open == "closed" ? note : null, ["have"] = have, ["most"] = most, ["today"] = today,
            ["limits"] = new JsonObject { ["title"] = MostTitle, ["comment"] = MostText, ["jpeg"] = MostPicture, ["small"] = MostSmall, ["cdz"] = MostCdz },
        };
    }
    const string Shut = "The Showcase is closed right now. Come back a little later!", NoName = "You need a name first. Start the game and open ONLINE: that is where you pick it. Then come back here.";

    /// <summary>The page is up. Never waits. Somebody without a name may have picked one since (in the game): the server is asked anew.</summary>
    public static JsonObject Open()
    {
        ShowLine? old = null; lock (gate) if (line is { Alive: true } && !write && Environment.TickCount64 - since > 5000) { old = line; line = null; } old?.Dispose();
        ThreadPool.GetMinThreads(out int w, out int io); if (w < 48) ThreadPool.SetMinThreads(48, io);      // its pictures wait on the pool's threads: nobody else is to wait for them
        bool go; lock (gate) { shown = true; leave.Change(Timeout.Infinite, Timeout.Infinite); go = line is not { Alive: true }; if (go && !hasBeen) open = "asking"; }
        if (go) OwnThread(() => { try { Line(anew: true); } catch (Exception e) when (e is PaintException) { } });
        return State();
    }
    /// <summary>A game has ended: he may have a name now.</summary>
    public static void Played() { lock (gate) if (!shown || write) return; Open(); }
    public static void Leave() { lock (gate) { shown = false; retry.Change(Timeout.Infinite, Timeout.Infinite); leave.Change(60_000, Timeout.Infinite); } }
    public static void Stop() { Leave(); Drop(); Forget(); }
    static void Drop() { ShowLine? l; lock (gate) { l = line; line = null; } l?.Dispose(); }
    static void Try() { lock (gate) if (!shown || line is { Alive: true }) return; OwnThread(() => { try { Line(anew: true); } catch (PaintException) { } }); }
    static void OwnThread(Action a) => new Thread(() => { try { a(); } catch (Exception e) { Log.Write("showcase: " + e); } }) { IsBackground = true, Name = "Calypso Showcase" }.Start();

    /// <summary>The connection, a new one when there is none. anew: also when it has just failed.</summary>
    static ShowLine Line(bool anew = false)
    {
        lock (connecting)
        {
            lock (gate)
            {
                if (line is { Alive: true } l) return l;
                if (!anew && open == "closed" && Environment.TickCount64 - failed < 5000) throw new PaintException(note ?? Shut);
            }
            try
            {
                var (host, port) = Where(Server); var called = ask().Name;
                if (host.Length == 0 || host == "none" || onlyHere && !Here(host)) throw new ShowGone("no server is asked");
                var n = new ShowLine(host, port, Fits(called) ? called : "Player", Bridge.Version, ShowPrints.All(Here(host)));
                n.Over += said => Ended(n, said);
                if (n.Name != name) Forget();                                   // (what is his looks different in a list)
                lock (gate) { line = n; since = Environment.TickCount64; open = "open"; note = null; tries = 0; hasBeen = true; name = n.Name; write = n.CanWrite; have = n.Have; most = n.Most; today = n.Today; retry.Change(Timeout.Infinite, Timeout.Infinite); }
                if (!n.Alive) throw new ShowGone("it ended at once");
                Tell(); return n;
            }
            catch (Exception e) when (e is ShowNo or ShowGone) { Closed(e); throw new PaintException(State()["note"]?.GetValue<string>() ?? Shut); }
        }
    }

    /// <summary>The server has ended the line. After some silence that is its way: the next question makes a new one. With a word: closed, or banned.</summary>
    static void Ended(ShowLine l, ShowNo? said)
    {
        lock (gate) { if (line != l) return; line = null; }
        if (said is { Code: 100 or 101 or 11 }) Closed(said);
    }

    static void Closed(Exception why)
    {
        bool tell;
        lock (gate)
        {
            line = null; failed = Environment.TickCount64;
            var n = why switch
            {
                ShowNo { Code: 11 } b => Banned(b),
                ShowNo { Code: 10 } v when !(Version.TryParse(v.Text, out var wants) && Version.TryParse(Bridge.Version, out var ours) && wants < ours) => "The Showcase needs the newest Calypso. Update first, then come back.",
                ShowNo { Code: 101 or 6 } => "The Showcase is packed right now. Give it a minute.",
                ShowNo { Code: 12 } => "Your name is playing on another PC right now. The Showcase opens here when that game is over.",
                _ => Shut,
            };
            tell = open != "closed" || note != n; if (tell) Log.Write("showcase: closed (" + why.Message + ")");
            open = "closed"; note = n;
            if (shown) retry.Change((why is ShowNo { Code: 11 or 10 } ? 600 : again[Math.Min(tries, again.Length - 1)]) * 1000, Timeout.Infinite);
            tries++;
        }
        if (tell) Tell();
    }
    static void Tell() => Changed?.Invoke();

    /// <summary>The words of the game (tm_online.cpp, tm_ban_notice).</summary>
    static string Banned(ShowNo b)
    {
        uint left = b.Seconds, unit = left > 86400 ? 86400u : left > 3600 ? 3600u : 60u, many = left / unit + (left % unit != 0 ? 1u : 0);
        return "You are banned from online play, and the Showcase is part of it." + (b.Text.Length > 0 ? " Reason: " + b.Text + (b.Text[^1] is '.' or '!' or '?' ? "" : ".") : "")
            + (left == 0 ? " This ban does not end." : " Time left: " + many.ToString(CultureInfo.InvariantCulture) + (unit == 86400 ? " day" : unit == 3600 ? " hour" : " minute") + (many == 1 ? "." : "s."));
    }

    static string Words(ShowNo n)
    {
        string In() => n.Seconds switch { 0 => "a moment", < 90 => n.Seconds + (n.Seconds == 1 ? " second" : " seconds"), < 5400 => (n.Seconds + 59) / 60 + " minutes", _ => (n.Seconds + 3599) / 3600 + " hours" };
        return n.Code switch
        {
            11 => Banned(n), 100 => Shut, 101 => "The Showcase is packed right now. Give it a minute.", 102 => NoName,
            103 => "That one is gone: somebody took it down.", 104 => "The creator keeps this paint job for himself.", 105 => "This paint job is in the Showcase already.", 106 => "This paint job was taken out of the Showcase. It cannot come back.",
            107 => "You have " + most + " paint jobs in the Showcase already. Delete one to make room.", 108 => "Enough for today! You can share the next one in " + In() + ".", 109 => "Not so fast! You can comment again in " + In() + ".",
            110 => "That is enough talk for today. You can comment again in " + In() + ".", 111 => "Nice try! Not on your own.", 112 => "That is empty or too long.", 113 => "The picture did not come out right. Try again.",
            114 => "This paint job is damaged. Put it on your car once more, then try again.", 115 => "The Showcase is full to the roof. Try again another day.", 116 => "The Showcase could not keep that. Try again later.", 117 => "You have reported this already.",
            118 => "Not so fast! Try again in " + In() + ".", 119 => "That one is not yours.", _ => "That did not work. Try again.",
        };
    }

    /// <summary>One question, or a few that belong together. twice: when the line turns out to be dead it is done once more on a new one (not what would then be there twice).</summary>
    static T Do<T>(Func<ShowLine, T> what, bool twice = true)
    {
        for (int i = 0; ; i++)
        {
            var l = Line();
            try { return what(l); }
            catch (ShowNo e)
            {
                if (e.Code is 100 or 101 or 11) { Closed(e); l.Dispose(); } else Log.Write("showcase: the server says " + e.Code);
                throw new PaintException(Words(e));
            }
            catch (Exception e) when (e is ShowGone or InvalidDataException)
            {
                Log.Write("showcase: " + e.Message); l.Dispose(); lock (gate) if (line == l) line = null;
                if (i > 0 || !twice) throw new PaintException(twice ? "The Showcase does not answer. Try again in a moment." : "The line broke in the middle of it. Look whether it is there, then try again.");
            }
        }
    }

    // ---------------- what is in it ----------------
    /// <summary>A text of somebody else: one line, no signs that steer the writing or that nobody can see.</summary>
    internal static string Clean(byte[] utf8)
    {
        var s = new StringBuilder();
        foreach (var r in Encoding.UTF8.GetString(utf8).EnumerateRunes())
            if (Rune.IsWhiteSpace(r) || Rune.IsControl(r)) { if (s.Length > 0 && s[^1] != ' ') s.Append(' '); }
            else if (Rune.GetUnicodeCategory(r) is not (UnicodeCategory.Format or UnicodeCategory.PrivateUse or UnicodeCategory.OtherNotAssigned or UnicodeCategory.Surrogate) && r.Value != 0xFFFD) s.Append(r.ToString());
        return s.ToString().Trim();
    }

    sealed record Paint(uint Id, bool Open, bool Mine, int Type, string By, string Beneath, string Title, JsonObject Item);

    static Paint One(ShowLine.Reader r)
    {
        uint id = r.U32(), when = r.U32(); int type = r.U16(), stars = r.U16(); uint votes = r.U32(), down = r.U32(), talk = r.U32(); int flags = r.U8(), my = r.U8(); string by = r.Text(16), beneath = Convert.ToHexStringLower(r.Take(10)), title = Clean(r.Blob());
        var car = PaintFiles.Cars.FirstOrDefault(c => c.Type == type); var n = id.ToString(CultureInfo.InvariantCulture); if (title.Length == 0) title = "Untitled";
        return new(id, (flags & 1) != 0, (flags & 2) != 0, type, by, beneath, title, new JsonObject
        {
            ["id"] = n, ["title"] = title, ["car"] = car?.Name ?? "", ["type"] = type, ["carTitle"] = car?.Title ?? "A newer car", ["by"] = by, ["stars"] = Math.Round(Math.Min(stars, 500) / 100.0, 1, MidpointRounding.AwayFromZero), ["votes"] = votes, ["downloads"] = down,
            ["comments"] = talk, ["when"] = Time(when), ["canWear"] = (flags & 1) != 0 && car != null, ["mine"] = (flags & 2) != 0, ["myStars"] = Math.Min(my, 5), ["reported"] = (flags & 4) != 0, ["worn"] = PaintStore.HasShown(n),
            ["picture"] = Pictures + n + ".jpg", ["small"] = Pictures + n + "_small.jpg",
        });
    }
    /// <summary>The Linux launcher shows the page and the disc from one address (Linux\WinHost.cs): there the page's own scripts are changed for it, not what is in a message.</summary>
    static readonly string Pictures = Os.Linux ? "/disc/show/" : AssetServer.Origin + "show/";
    static string Time(uint t) => DateTimeOffset.FromUnixTimeSeconds(t).UtcDateTime.ToString("yyyy-MM-ddTHH:mm:ssZ", CultureInfo.InvariantCulture);

    static readonly Dictionary<(int, int, int), (long At, string Json)> lists = new();
    static void Forget() { lock (lists) lists.Clear(); }

    /// <param name="sort">new, top, down, mine</param>
    /// <param name="type">900 to 1027, 0: every car</param>
    public static JsonObject List(string sort, int type, int from)
    {
        int order = sort switch { "top" => 1, "down" => 2, "mine" => 3, _ => 0 };
        lock (lists) if (lists.TryGetValue((order, type, from), out var l) && Environment.TickCount64 - l.At < 15_000) return JsonNode.Parse(l.Json)!.AsObject();
        var o = Do(c =>
        {
            var r = c.Ask(ShowLine.LIST, new ShowLine.Writer().U8(order).U16(type).U32((uint)from).U8(Part).Bytes, ShowLine.LISTED); uint all = r.U32(); int n = r.U8();
            var items = new JsonArray(); for (int i = 0; i < n; i++) items.Add(One(r).Item);
            return new JsonObject { ["items"] = items, ["next"] = n > 0 && from + n < all ? from + n : null, ["total"] = all };
        });
        lock (lists) { if (lists.Count >= 40) lists.Clear(); lists[(order, type, from)] = (Environment.TickCount64, o.ToJsonString()); }
        return o;
    }

    public static JsonObject Item(string id) => Do(c => { var o = Talk(c, Id(id), 0); o["item"] = Get(c, Id(id)).Item; return o; });
    public static JsonObject Comments(string id, uint before) => Do(c => Talk(c, Id(id), before));
    static Paint Get(ShowLine c, uint id) => One(c.Ask(ShowLine.ONE, new ShowLine.Writer().U32(id).Bytes, ShowLine.PAINT));

    static JsonObject Talk(ShowLine c, uint id, uint before)
    {
        var r = c.Ask(ShowLine.NOTES, new ShowLine.Writer().U32(id).U32(before).U8(Notes).Bytes, ShowLine.NOTED); uint all = r.U32(), last = 0; int n = r.U8(); var a = new JsonArray();
        for (int i = 0; i < n; i++)
        {
            last = r.U32(); uint when = r.U32(); int flags = r.U8(); string by = r.Text(16), text = Clean(r.Blob());
            a.Add(new JsonObject { ["id"] = last.ToString(CultureInfo.InvariantCulture), ["by"] = by, ["text"] = text, ["when"] = Time(when), ["mine"] = (flags & 1) != 0, ["canDelete"] = (flags & 2) != 0, ["reported"] = (flags & 4) != 0 });
        }
        return new JsonObject { ["comments"] = a, ["next"] = n == Notes && all > n ? last : null };
    }

    internal static uint Id(string s) => uint.TryParse(s, NumberStyles.None, CultureInfo.InvariantCulture, out uint n) && n > 0 && s[0] != '0' ? n : throw new PaintException("That one is gone: somebody took it down.");

    public static JsonObject Rate(string id, int stars) => Done(new JsonObject { ["item"] = Do(c => One(c.Ask(ShowLine.RATE, new ShowLine.Writer().U32(Id(id)).U8(stars).Bytes, ShowLine.PAINT)).Item) });
    public static JsonObject Allow(string id, bool on) => Done(new JsonObject { ["item"] = Do(c => One(c.Ask(ShowLine.SWITCH, new ShowLine.Writer().U32(Id(id)).U8(on ? 1 : 0).Bytes, ShowLine.PAINT)).Item) });
    public static JsonObject Say(string id, string text)
    {
        text = Whole(text, MostText, "Your comment is empty.", "Your comment is too long: " + MostText + " letters at most.");
        Do(c => c.Ask(ShowLine.SAY, new ShowLine.Writer().U32(Id(id)).Blob(Encoding.UTF8.GetBytes(text)).Bytes, ShowLine.NOTED), twice: false);
        return Done(Item(id));
    }
    public static JsonObject Unsay(string id, string comment) { Do(c => Gone(c, ShowLine.UNSAY, new ShowLine.Writer().U32(Id(comment)).Bytes)); return Done(Item(id)); }
    public static void Delete(string id) { Do(c => Gone(c, ShowLine.DELETE, new ShowLine.Writer().U32(Id(id)).Bytes)); lock (gate) have = Math.Max(0, have - 1); Forget(); foreach (var small in new[] { false, true }) try { File.Delete(FileOf(Id(id), small)); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { } Tell(); }
    /// <summary>Deleted; also when it was gone already (the line had died after the question).</summary>
    static bool Gone(ShowLine c, byte kind, byte[] body) { try { c.Ask(kind, body, ShowLine.DONE); } catch (ShowNo e) when (e.Code == 103) { } return true; }
    public static void Report(string id, string? comment) => Do(c =>
    {
        try { c.Ask(ShowLine.REPORT, new ShowLine.Writer().U32(Id(id)).U32(comment == null ? 0 : Id(comment)).Bytes, ShowLine.DONE); } catch (ShowNo e) when (e.Code == 117) { }
        Forget(); return true;
    });
    static JsonObject Done(JsonObject o) { Forget(); return o; }

    static string Whole(string s, int most, string empty, string much)
    {
        s = Clean(Encoding.UTF8.GetBytes(s)); if (s.Length == 0) throw new PaintException(empty);
        return s.EnumerateRunes().Count() <= most ? s : throw new PaintException(much);
    }

    // ---------------- giving and taking ----------------
    static int sharing;

    public static JsonObject Share(string design, string title, bool open, byte[] picture, byte[] small)
    {
        title = Whole(title, MostTitle, "Give it a title first.", "The title is too long: " + MostTitle + " letters at most.");
        if (!IsPicture(picture, 1280, 720, MostPicture) || !IsPicture(small, 480, 270, MostSmall)) throw new PaintException("The picture did not come out right. Try again.");
        var (cdz, beneath, type, _, _) = PaintStore.ForShare(design); PaintStore.CheckShared(cdz, type);
        var b = Convert.FromHexString(beneath); if (b.Length != 10 || b[3] > 11 || cdz.Length > MostCdz) throw new PaintException("This paint job is damaged. Put it on your car once more, then try again.");
        if (Interlocked.Exchange(ref sharing, 1) == 1) throw new PaintException("One at a time! The last one is still on its way.");
        try
        {
            var head = new ShowLine.Writer().U8(open ? 1 : 0).U16(type).Raw(b).U32((uint)picture.Length).U32((uint)small.Length).U32((uint)cdz.Length).Raw(SHA256.HashData(cdz)).Blob(Encoding.UTF8.GetBytes(title)).Bytes;
            var files = new byte[picture.Length + small.Length + cdz.Length]; picture.CopyTo(files, 0); small.CopyTo(files, picture.Length); cdz.CopyTo(files, picture.Length + small.Length);
            var p = Do(c => One(c.Share(head, files, Percent("share", null))), twice: false);
            Keep(p.Id, false, picture); Keep(p.Id, true, small);
            lock (gate) { have++; today = Math.Max(0, today - 1); }
            Tell(); return Done(new JsonObject { ["item"] = p.Item });
        }
        finally { sharing = 0; }
    }

    /// <summary>Fetches a paint job and puts it on.</summary>
    public static JsonObject Wear(string id, int[] pads)
    {
        var n = Id(id); var p = Do(c => Get(c, n));
        if (PaintStore.WhyNot(p.Type) is { } no) throw new PaintException(no);      // before it is fetched, and counted
        if (!p.Open && !p.Mine) throw new PaintException(Words(new ShowNo(104)));
        if (p.Beneath.Length != 20 || Convert.ToInt32(p.Beneath.Substring(6, 2), 16) > 11) throw new PaintException("This paint job is damaged. Nothing on your car has changed.");
        var cdz = Do(c => c.Fetch(n, 3, MostCdz, Percent("wear", id)));
        PaintStore.CheckShared(cdz, p.Type);
        int number = PaintStore.Wear(id, p.By, p.Title, p.Beneath, cdz, Picture(n, false), pads);
        Forget(); Log.Write("showcase: number " + id + " for car " + p.Type + " is number " + number + " here");
        return new JsonObject { ["number"] = number, ["item"] = Do(c => Get(c, n)).Item };
    }

    static Action<int> Percent(string what, string? id) { long at = 0; return p => { var now = Environment.TickCount64; if (p < 100 && now - at < 200) return; at = now; Busy?.Invoke(what, id, p); }; }

    // ---------------- the pictures ----------------
    static readonly SemaphoreSlim fetching = new(6);                            // more at once would only stand in each other's way
    static readonly Dictionary<(uint, bool), Task<byte[]?>> under = new();
    static long kept = -1;

    static string Folder { get { var (h, p) = Where(Server); return Path.Combine(Paths.Root, "cache", "showcase", Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(h.ToLowerInvariant() + ":" + p)))[..8]); } }
    static string FileOf(uint id, bool small) => Path.Combine(Folder, id.ToString(CultureInfo.InvariantCulture) + (small ? "_small" : "") + ".jpg");

    /// <summary>For https://disc.calypso/show/{id}.jpg and {id}_small.jpg (AssetServer.cs): image/jpeg of the right size, or nothing. Waits for the network.</summary>
    public static bool TryPicture(string file, out byte[] body)
    {
        body = Array.Empty<byte>(); if (!file.EndsWith(".jpg", StringComparison.Ordinal)) return false;
        file = file[..^4]; bool small = file.EndsWith("_small", StringComparison.Ordinal); if (small) file = file[..^6];
        if (file.Length == 0 || file[0] == '0' || !uint.TryParse(file, NumberStyles.None, CultureInfo.InvariantCulture, out uint id)) return false;
        if (Picture(id, small) is not { } b) return false;
        body = b; return true;
    }

    static byte[]? Picture(uint id, bool small)
    {
        TaskCompletionSource<byte[]?> t; Task<byte[]?>? his; byte[]? b = null;
        lock (under) { if (!under.TryGetValue((id, small), out his)) { t = new(); under[(id, small)] = t.Task; } else t = null!; }
        if (his != null) return his.Wait(40_000) ? his.Result : null;           // somebody fetches it already
        try { b = Kept(id, small) ?? Fetched(id, small); }
        catch (PaintException) { }                                              // (closed, gone: the page shows none)
        catch (Exception e) { Log.Write("showcase: picture " + id + ": " + e.Message); }
        finally { lock (under) under.Remove((id, small)); t.SetResult(b); }
        return b;
    }

    static byte[]? Kept(uint id, bool small)
    {
        var f = FileOf(id, small);
        try { var i = new FileInfo(f); if (!i.Exists || i.Length > MostPicture) return null; var b = File.ReadAllBytes(f); if (!Right(b, small)) return null; if (DateTime.UtcNow - i.LastWriteTimeUtc > TimeSpan.FromDays(1)) i.LastWriteTimeUtc = DateTime.UtcNow; return b; }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return null; }
    }

    static byte[]? Fetched(uint id, bool small)
    {
        if (!fetching.Wait(30_000)) return null;
        try
        {
            var b = Do(c =>
            {
                for (int i = 0; ; i++)
                    try { return c.Fetch(id, (byte)(small ? 2 : 1), small ? MostSmall : MostPicture); }
                    catch (ShowNo e) when (e.Code == 118 && i < 3) { Thread.Sleep((int)Math.Clamp(e.Seconds, 1, 5) * 1000); }      // too fast: a little later
            });
            if (!Right(b, small)) { Log.Write("showcase: picture " + id + " is no picture of ours"); return null; }
            Keep(id, small, b); return b;
        }
        finally { fetching.Release(); }
    }
    static bool Right(byte[] b, bool small) => small ? IsPicture(b, 480, 270, MostSmall) : IsPicture(b, 1280, 720, MostPicture);

    static void Keep(uint id, bool small, byte[] b)
    {
        try
        {
            Directory.CreateDirectory(Folder); SafeFile.Write(FileOf(id, small), b);
            lock (lists)
            {
                if (kept >= 0 && (kept += b.Length) <= MostCache) return;
                var all = new DirectoryInfo(Path.Combine(Paths.Root, "cache", "showcase")).GetFiles("*", SearchOption.AllDirectories).OrderBy(f => f.LastWriteTimeUtc).ToList(); kept = all.Sum(f => f.Length);
                if (kept > MostCache) foreach (var f in all) { if (kept <= MostCache * 3 / 4) break; try { long l = f.Length; f.Delete(); kept -= l; } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { } }
            }
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("showcase: a picture is not kept: " + e.Message); }
    }

    /// <summary>A JPEG of this size: its parts follow one another, one frame, the end where the file ends.</summary>
    internal static bool IsPicture(byte[] b, int width, int height, int most)
    {
        if (b.Length < 100 || b.Length > most || b[0] != 0xFF || b[1] != 0xD8 || b[^2] != 0xFF || b[^1] != 0xD9) return false;
        bool sized = false;
        for (int at = 2; at + 4 <= b.Length;)
        {
            if (b[at] != 0xFF) return false;
            int k = b[at + 1], l = b[at + 2] << 8 | b[at + 3]; if (k is 0 or 0xFF or 0xD8 or 0xD9 or (>= 0xD0 and <= 0xD7) || l < 2 || at + 2 + l > b.Length) return false;
            if (k == 0xDA) return sized;                                        // from here on the picture itself
            if (k is >= 0xC0 and <= 0xCF and not (0xC4 or 0xC8 or 0xCC))
            {
                if (sized || l < 8 || k is not (0xC0 or 0xC1 or 0xC2) || (b[at + 5] << 8 | b[at + 6]) != height || (b[at + 7] << 8 | b[at + 8]) != width) return false;
                sized = true;
            }
            at += 2 + l;
        }
        return false;
    }
}
