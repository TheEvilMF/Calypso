using System.Globalization;
using System.Net;
using System.Net.Http.Headers;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json.Nodes;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>
/// GameBanana's list of mods for this game: what is asked of it, how often, and what is believed. https and its own hosts only, checked again at
/// every step it leads on; one request a second (pictures two at a time), answers kept; no cookies, no account, and nothing about the player in a
/// request. It is asked only while somebody looks at the mods or loads one. Its interface (apiv11, what the website itself uses) is not
/// documented and may change: then the list is empty and the mods that are here go on working. Who uses this: ModShop.cs.
/// </summary>
public static class GameBanana
{
    public const int Game = 26812;                                  // "Twisted Metal (2012)"
#if UPDATE_TEST
    /// <summary>Tests only (launcher\tests\gb_fake.py on this PC): a build of its own, never for players.</summary>
    static readonly Uri? fake = Environment.GetEnvironmentVariable("CALYPSO_GB_SERVER") is { Length: > 0 } s ? new Uri(s) : null;
    static readonly int pace = int.TryParse(Environment.GetEnvironmentVariable("CALYPSO_GB_PACE"), out var p) ? p : 1000, patience = int.TryParse(Environment.GetEnvironmentVariable("CALYPSO_GB_PATIENCE"), out var w) ? w : 15000;
    static Uri Site => fake ?? new("https://gamebanana.com/");
    static bool Test(Uri u) => fake != null && u.Scheme == "http" && u.Host == fake.Host && u.Port == fake.Port && u.UserInfo.Length == 0;
#else
    const int pace = 1000, patience = 15000;
    static Uri Site { get; } = new("https://gamebanana.com/");
    static bool Test(Uri u) => false;
#endif
    /// <summary>GameBanana itself, or a machine of it.</summary>
    public static bool Allowed(Uri u) => u.IsAbsoluteUri && (u.Scheme == "https" && u.Port == 443 && u.UserInfo.Length == 0 && (u.IdnHost == "gamebanana.com" || u.IdnHost.EndsWith(".gamebanana.com", StringComparison.Ordinal)) || Test(u));

    /// <summary>Its word goes to the pages: noanswer, gone, checking, damaged, room, big.</summary>
    public sealed class Failed(string word, string what) : IOException(what) { public readonly string Word = word; }

    /// <summary>One file of a mod. Checked: GameBanana has looked at it, found nothing and says its checksum. Bad: it has looked at it, and it is not clean. Old: put aside by its author.</summary>
    public sealed record Pack(int Id, string Name, long Size, long Date, string Md5, bool Checked, bool Old, string Version, string Text, bool Bad = false);
    /// <summary>Looked: its own page was read, too (before that the files and the warnings are not known).</summary>
    public sealed record Entry(int Id, string Name, string Author, string Version, string Text, string Licence, int Likes, long Date, string? Picture, bool Shown, bool Rated, bool Flashing, bool Looked, IReadOnlyList<Pack> Files)
    {
        /// <summary>All the words of its page, not only the beginning that is shown: for which Calypso it is may stand at the end (ModMade.cs).</summary>
        public string Full { get; init; } = "";
        public string Page => "https://gamebanana.com/mods/" + Id.ToString(CultureInfo.InvariantCulture);
    }

    static string Cache => Path.Combine(Paths.Root, "cache", "gamebanana");

    // ------------------------------------------------------------------------------------------------------------- asking
    static readonly HttpClient http = new(new SocketsHttpHandler { UseCookies = false, UseProxy = true, AllowAutoRedirect = false, ConnectTimeout = TimeSpan.FromSeconds(8), PooledConnectionLifetime = TimeSpan.FromMinutes(5), MaxResponseHeadersLength = 64 }) { Timeout = Timeout.InfiniteTimeSpan };
    const int Quiet = 4000;      // so long without a byte: the pages say that it is waited for
    static readonly SemaphoreSlim turn = new(1), pictures = new(2); static long next;

    /// <summary>from: the first byte that is wanted, -1 all of it; to: the last one, or null.</summary>
    static async Task<HttpResponseMessage> Get(Uri at, long from, long? last, CancellationToken c)
    {
        for (int led = 0; ; led++)
        {
            if (!Allowed(at)) { Log.Write("mods: refused to go to " + at.Scheme + "://" + at.Host + ":" + at.Port); throw new Failed("noanswer", "led away"); }
            using var q = new HttpRequestMessage(HttpMethod.Get, at); q.Headers.UserAgent.ParseAdd("Calypso"); if (from >= 0) q.Headers.Range = new RangeHeaderValue(from, last);
            var r = await http.SendAsync(q, HttpCompletionOption.ResponseHeadersRead, c);
            if ((int)r.StatusCode is not (301 or 302 or 303 or 307 or 308)) return r;
            var to = r.Headers.Location is { } l ? new Uri(at, l) : null; r.Dispose();
            if (to == null || led == 5) { Log.Write("mods: led on too often from " + at.Host); throw new Failed("noanswer", "led on too often"); }
            at = to;
        }
    }
    /// <summary>One answer, whole, of at most so many bytes. null: there is no such thing.</summary>
    static async Task<byte[]?> Ask(string what, int most, bool picture, CancellationToken stop)
    {
        using var c = CancellationTokenSource.CreateLinkedTokenSource(stop); var one = picture ? pictures : turn; await one.WaitAsync(stop);
        try
        {
            if (!picture) { var wait = next - Environment.TickCount64; if (wait > 0) await Task.Delay((int)Math.Min(wait, pace), stop); next = Environment.TickCount64 + pace; }
            c.CancelAfter(patience);
            using var r = await Get(new Uri(Site, what), -1, null, c.Token); if (r.StatusCode is HttpStatusCode.NotFound or HttpStatusCode.Gone) return null;
            if (!r.IsSuccessStatusCode) throw new Failed("noanswer", "it says " + (int)r.StatusCode); if (r.Content.Headers.ContentLength > most) throw new Failed("noanswer", "an answer of " + r.Content.Headers.ContentLength + " bytes");
            using var s = await r.Content.ReadAsStreamAsync(c.Token); using var m = new MemoryStream(); var b = new byte[65536];
            for (int n; (n = await s.ReadAsync(b, c.Token)) > 0;) { m.Write(b, 0, n); if (m.Length > most) throw new Failed("noanswer", "an answer without an end"); }
            return m.ToArray();
        }
        catch (OperationCanceledException) when (!stop.IsCancellationRequested) { throw new Failed("noanswer", "no answer after " + patience / 1000 + " s"); }
        catch (HttpRequestException e) { throw new Failed("noanswer", e.Message); }
        catch (IOException e) when (e is not Failed) { throw new Failed("noanswer", e.Message); }
        finally { one.Release(); }
    }

    static byte[]? Kept(string name, TimeSpan age)
    {
        try { var f = new FileInfo(Path.Combine(Cache, name)); return f.Exists && f.Length > 0 && (DateTime.UtcNow - f.LastWriteTimeUtc) is var d && d >= TimeSpan.Zero && d <= age ? File.ReadAllBytes(f.FullName) : null; }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return null; }
    }
    static void Keep(string name, byte[] b)
    {
        try { Directory.CreateDirectory(Cache); SafeFile.Write(Path.Combine(Cache, name), b); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: not kept: " + e.Message); }
    }
    static JsonObject Object(byte[] b) { try { return JsonNode.Parse(b) as JsonObject ?? throw new Failed("noanswer", "not the form we know"); } catch (System.Text.Json.JsonException e) { throw new Failed("noanswer", "not the form we know: " + e.Message); } }

    static string S(JsonNode? o, string k) => (o as JsonObject)?[k] is JsonValue v ? v.TryGetValue<string>(out var s) ? s : v.TryGetValue<long>(out var n) ? n.ToString(CultureInfo.InvariantCulture) : "" : "";
    static long N(JsonNode? o, string k) => (o as JsonObject)?[k] is JsonValue v ? v.TryGetValue<long>(out var n) ? n : v.TryGetValue<string>(out var s) && long.TryParse(s, NumberStyles.None, CultureInfo.InvariantCulture, out n) ? n : 0 : 0;
    static bool B(JsonNode? o, string k) => (o as JsonObject)?[k] is JsonValue v && v.TryGetValue<bool>(out var b) && b;

    // ------------------------------------------------------------------------------------------------------------- the list
    public sealed record Page(List<Entry> Mods, bool More, bool Old);

    /// <summary>kind: newest, liked or find. Kept ten minutes; without an answer an older one is still shown (Old).</summary>
    public static async Task<Page> List(string kind, string words, int page, bool anew, CancellationToken c)
    {
        var what = "apiv11/Mod/Index?_nPerpage=15&_aFilters%5BGeneric_Game%5D=" + Game + (kind == "find" ? "&_aFilters%5BGeneric_Name%5D=contains%2C" + Uri.EscapeDataString(words) : "") + "&_nPage=" + page.ToString(CultureInfo.InvariantCulture) + "&_sSort=" + (kind == "liked" ? "Generic_MostLiked" : "Generic_Newest");
        var name = "list_" + kind + "_" + (kind == "find" ? Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(words)))[..16] + "_" : "") + page.ToString(CultureInfo.InvariantCulture) + ".json";
        var b = anew ? null : Kept(name, TimeSpan.FromMinutes(10)); bool old = false;
        if (b == null)
            try { b = await Ask(what, 4 << 20, false, c) ?? throw new Failed("noanswer", "no such list"); Read(b); Keep(name, b); }
            catch (Failed e) { Log.Write("mods: " + e.Message); b = Kept(name, TimeSpan.FromDays(60)); if (b == null) throw; old = true; }
        var (l, more) = Read(b); return new(l, more, old);
    }
    static (List<Entry>, bool) Read(byte[] b)
    {
        var o = Object(b); if (o["_aRecords"] is not JsonArray a) throw new Failed("noanswer", "not the form we know");
        var l = new List<Entry>(); foreach (var r in a.OfType<JsonObject>()) if (S(r, "_sModelName") is "Mod" or "" && One(r, false) is { Shown: true } m) l.Add(m);
        return (l, a.Count > 0 && !(o["_aMetadata"] is JsonObject d && B(d, "_bIsComplete")));
    }

    static Entry? One(JsonObject r, bool looked)
    {
        var id = N(r, "_idRow"); if (id is <= 0 or > 999_999_999) return null;
        string? pic = null;
        if ((r["_aPreviewMedia"] as JsonObject)?["_aImages"] is JsonArray { Count: > 0 } im && im[0] is JsonObject i)
        {
            var file = S(i, "_sFile530") is { Length: > 0 } f ? f : S(i, "_sFile220") is { Length: > 0 } g ? g : S(i, "_sFile");
            if (file.Length > 0 && Uri.TryCreate(S(i, "_sBaseUrl") + "/" + file, UriKind.Absolute, out var u) && Allowed(u)) pic = u.AbsoluteUri;
        }
        bool shown = S(r, "_sInitialVisibility") == "show" && !B(r, "_bIsWithheld") && !B(r, "_bIsTrashed") && !B(r, "_bIsPrivate"), rated = B(r, "_bHasContentRatings"), flash = false;
        if (r["_aContentRatings"] is JsonObject ratings)
            foreach (var (_, v) in ratings)
            {
                rated = true; var w = v is JsonValue x && x.TryGetValue<string>(out var t) ? t : "";
                if (w.Contains("Flashing", StringComparison.OrdinalIgnoreCase)) flash = true; else if (!fine.IsMatch(w)) shown = false;
            }
        var files = new List<Pack>();
        if (r["_aFiles"] is JsonArray a)
            foreach (var f in a.OfType<JsonObject>().Take(60))
                if (N(f, "_idRow") is > 0 and <= 999_999_999 and var fid)
                    files.Add(new((int)fid, Plain(S(f, "_sFile"), 100), N(f, "_nFilesize"), N(f, "_tsDateAdded"), S(f, "_sMd5Checksum").ToLowerInvariant(),
                        S(f, "_sAnalysisState") == "done" && S(f, "_sAnalysisResult") == "ok" && S(f, "_sAvState") == "done" && S(f, "_sAvResult") == "clean" && md5.IsMatch(S(f, "_sMd5Checksum").ToLowerInvariant()), B(f, "_bIsArchived"), Plain(S(f, "_sVersion"), 20), Plain(S(f, "_sDescription"), 160),
                        S(f, "_sAnalysisState") == "done" && S(f, "_sAnalysisResult") is not ("ok" or "") || S(f, "_sAvState") == "done" && S(f, "_sAvResult") is not ("clean" or "")));
        var text = Plain(Words(S(r, "_sDescription")), 160); var more = Plain(Words(S(r, "_sText")), 600); if (text.Length == 0) text = more; else if (more.Length > 0) text = Plain(text + ". " + more, 600);
        return new((int)id, Plain(S(r, "_sName"), 160) is { Length: > 0 } n ? n : "Mod " + id, Plain(S(r["_aSubmitter"], "_sName"), 60), Plain(S(r, "_sVersion"), 20), text, Licence(S(r, "_sLicense")), (int)Math.Clamp(N(r, "_nLikeCount"), 0, 9_999_999),
            Math.Max(N(r, "_tsDateModified"), N(r, "_tsDateUpdated")), pic, shown, rated, flash, looked, files.OrderByDescending(f => f.Date).ThenByDescending(f => f.Id).ToList()) { Full = Words(S(r, "_sDescription")) + "\n" + Words(S(r, "_sText")) };
    }
    static readonly Regex md5 = new(@"\A[0-9a-f]{32}\z", RegexOptions.CultureInvariant);
    // what a game for grown-ups may show anyway. Everything else GameBanana warns of (nudity and its kind, and what it may think of later) is not listed
    static readonly Regex fine = new(@"\b(crude|profane|profanity|blood|gore|violence|violent|alcohol|tobacco|drugs?|gambling|loud|jump ?scares?)\b", RegexOptions.CultureInvariant | RegexOptions.IgnoreCase);

    /// <summary>Everything about one mod. Kept until its date changes; without an answer nothing is known. null: it is gone, or not to be shown.</summary>
    public static async Task<Entry?> Look(int id, long date, bool anew, CancellationToken c)
    {
        var name = "mod_" + id.ToString(CultureInfo.InvariantCulture) + ".json"; var b = anew ? null : Kept(name, TimeSpan.FromDays(60)); Entry? m = null;
        if (b != null) try { m = Mine(Object(b), id); if (m == null || m.Date < date) b = null; } catch (Failed) { b = null; }
        if (b == null) { b = await Ask("apiv11/Mod/" + id.ToString(CultureInfo.InvariantCulture) + "/ProfilePage", 4 << 20, false, c); if (b == null) return null; m = Mine(Object(b), id); Keep(name, b); }
        return m is { Shown: true } ? m : null;
    }
    static Entry? Mine(JsonObject o, int id) => N(o, "_idRow") == id && N(o["_aGame"], "_idRow") == Game ? One(o, true) : null;

    /// <summary>The names in an archive, before it is loaded. They never change: a new archive has a new number.</summary>
    public static async Task<List<string>> Names(int file, CancellationToken c)
    {
        var name = "names_" + file.ToString(CultureInfo.InvariantCulture) + ".txt"; var b = Kept(name, TimeSpan.FromDays(365));
        if (b == null) { b = await Ask("apiv11/File/" + file.ToString(CultureInfo.InvariantCulture) + "/RawFileList", 16 << 20, false, c) ?? throw new Failed("gone", "no list of names"); Keep(name, b); }
        return Encoding.UTF8.GetString(b).Split('\n').Select(l => l.TrimEnd('\r')).Where(l => l.Length > 0).ToList();
    }

    /// <summary>The picture of a mod: where it lies here, or null. A JPEG or a PNG of at most 1 MB; anything else is not taken.</summary>
    public static async Task<string?> Picture(Entry m, CancellationToken c)
    {
        if (m.Picture == null) return null; var name = "picture_" + m.Id.ToString(CultureInfo.InvariantCulture) + "_" + Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(m.Picture)))[..8]; var file = Path.Combine(Cache, name);
        if (File.Exists(file)) return file; var b = await Ask(m.Picture, 1 << 20, true, c); if (b == null || Mime(b) == null) { if (b != null) Log.Write("mods: " + m.Id + ": its picture is no JPEG or PNG"); return null; }
        Keep(name, b); return File.Exists(file) ? file : null;
    }
    public static string? Mime(byte[] b) => b is [0xFF, 0xD8, 0xFF, ..] ? "image/jpeg" : b is [0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, ..] ? "image/png" : null;

    // ------------------------------------------------------------------------------------------------------------- loading
    const int Lines = 4; const long Large = 8 << 20;      // a file of that size comes in four pieces at once, over as many lines
    /// <summary>What belongs to the file that is loaded to `part`: the part itself and its other pieces (part + 1, 2, 3).</summary>
    public static bool Mine(string part, string file) => file.StartsWith(part, StringComparison.Ordinal) && file.Length <= part.Length + 1;
    /// <summary>Loads one file to `part` and looks at its size and checksum; what it says of itself is GameBanana's word. A large one comes in pieces, side by side; when GameBanana does not want that, or a piece breaks off,
    /// over one line, and nothing that is here is fetched twice. Its SHA-256.</summary>
    public static async Task<string> Load(Pack f, string part, Action<string, long> step, CancellationToken stop)
    {
        if (f.Size is <= 0 or > ModPack.MostPacked) throw new Failed("big", f.Size + " bytes");
        static long Len(string file) => new FileInfo(file) is { Exists: true } i ? i.Length : 0;
        int n = f.Size >= Large ? Lines : 1, most = 0; long Begin(int k) => k >= n ? f.Size : f.Size / n * k; string At(int k) => k == 0 ? part : part + k.ToString(CultureInfo.InvariantCulture);
        long here = 0, came = 0, far = 0; var began = Environment.TickCount64; bool one = false, whole = false; int refused = 0;      // here: of all its pieces, the bytes that are here; whole: it comes from the first byte to the last, without pieces; refused: so often it did not let us begin in the middle, over one line
        using var quiet = new Timer(_ => step("again", Interlocked.Read(ref here)));

        // one piece over one line. ready: the line is open and gives pieces, from this address
        async Task Piece(int k, Uri from, Action<Uri>? ready, CancellationToken all)
        {
            long at = Len(At(k)), end = (whole ? f.Size : Begin(k + 1)) - Begin(k); if (at >= end) return;
            using var c = CancellationTokenSource.CreateLinkedTokenSource(all); c.CancelAfter(patience);
            using var r = await Get(from, n == 1 && at == 0 ? -1 : Begin(k) + at, n == 1 ? null : Begin(k + 1) - 1, c.Token);
            if (r.StatusCode is HttpStatusCode.NotFound or HttpStatusCode.Gone) throw new Failed("gone", "the file is not there any more"); if (!r.IsSuccessStatusCode) { if (one && Begin(k) + at > 0) refused++; throw new HttpRequestException("it says " + (int)r.StatusCode); }
            bool pieces = r.StatusCode == HttpStatusCode.PartialContent && r.Content.Headers.ContentRange?.From == Begin(k) + at;
            if (Begin(k) + at > 0 && !pieces) { if (k > 0) { one = true; throw new HttpRequestException("it gives no pieces"); } Interlocked.Add(ref here, -at); at = 0; }            // (it begins again)
            if (!pieces) { whole = true; end = f.Size; } else ready?.Invoke(r.RequestMessage?.RequestUri ?? from);
            using var s = await r.Content.ReadAsStreamAsync(c.Token); using var o = new FileStream(At(k), at > 0 ? FileMode.Append : FileMode.Create, FileAccess.Write, FileShare.Read, 1 << 18); var b = new byte[1 << 17];
            while (at < end || end == f.Size)
            {
                c.CancelAfter(patience); int got = await s.ReadAsync(b, c.Token); if (got == 0) break;      // (so long without a byte: broken off)
                if (end == f.Size && at + got > end) throw new Failed("damaged", "it is longer than GameBanana says"); got = (int)Math.Min(got, end - at); o.Write(b, 0, got); at += got;
                Interlocked.Add(ref came, got); quiet.Change(Quiet, Timeout.Infinite); step("load", Interlocked.Add(ref here, got));
            }
            if (at < end) throw new IOException("broke off after " + at + " of " + end + " bytes" + (n > 1 && !whole ? ", piece " + (k + 1) : ""));
        }
        // what is still missing, all at once or one after the other
        async Task All()
        {
            var lack = Enumerable.Range(0, n).Where(k => Len(At(k)) < Begin(k + 1) - Begin(k)).ToList(); if (lack.Count == 0) return; var dl = new Uri(Site, "dl/" + f.Id.ToString(CultureInfo.InvariantCulture)); quiet.Change(Quiet, Timeout.Infinite);
            if (one || lack.Count == 1) { most = Math.Max(most, 1); foreach (var k in lack) { if (whole) break; await Piece(k, dl, null, stop); } return; }
            using var all = CancellationTokenSource.CreateLinkedTokenSource(stop); var open = new TaskCompletionSource<Uri?>(TaskCreationOptions.RunContinuationsAsynchronously);
            async Task Guard(Task t) { try { await t; } catch (Exception e) when (e is Failed || e is IOException && Os.FullDisc(e)) { all.Cancel(); throw; } }      // (nothing more to be had: the others need not go on)
            var l = new List<Task> { Guard(Piece(lack[0], dl, u => open.TrySetResult(u), all.Token)) }; most = Math.Max(most, 1);
            if (await Task.WhenAny(open.Task, l[0]) == open.Task && open.Task.Result is { } at) { foreach (var k in lack.Skip(1)) l.Add(Guard(Piece(k, at, null, all.Token))); most = lack.Count; }      // (GameBanana is asked for the file once; its machine that has it gives the pieces)
            try { await Task.WhenAll(l); }
            catch (Exception) { stop.ThrowIfCancellationRequested(); one = true; var e = l.Where(t => t.IsFaulted).Select(t => t.Exception!.InnerException!).ToList(); if ((e.FirstOrDefault(x => x is Failed || Os.FullDisc(x)) ?? e.FirstOrDefault()) is { } x) System.Runtime.ExceptionServices.ExceptionDispatchInfo.Throw(x); throw; }
            if (!whole && l.Count < lack.Count) foreach (var k in lack.Skip(1)) await Piece(k, dl, null, stop);
        }
        void Said(string how) { var ms = Math.Max(1, Environment.TickCount64 - began); if (came > 0) Log.Write("mods: " + f.Id + ": " + how + " " + (came / 1048576.0).ToString("0.0", CultureInfo.InvariantCulture) + " MB in " + (ms / 1000.0).ToString("0.0", CultureInfo.InvariantCulture) + " s, " + (came / 1048.576 / ms).ToString("0.00", CultureInfo.InvariantCulture) + " MB/s, " + most + (most == 1 ? " line" : " lines") + (one && n > 1 ? ", then one" : "")); came = 0; began = Environment.TickCount64; }

        for (int again = 0; ; again++)
        {
            try
            {
                if (refused == 2) { refused = again = 0; far = 0; for (int k = 0; k < n; k++) File.Delete(At(k)); n = 1; }
                if (Len(part) > f.Size) File.Delete(part);
                if (n > 1 && Len(part) > Begin(1)) { for (int k = 1; k < n; k++) File.Delete(At(k)); n = 1; }      // (from a time when it came whole)
                for (int k = 1; k < n; k++) if (Len(At(k)) > Begin(k + 1) - Begin(k)) File.Delete(At(k));
                here = 0; for (int k = 0; k < n; k++) here += Len(At(k)); if (here - far >= 1 << 20) again = 0; far = Math.Max(far, here);      // (it goes on, if with breaks: only a line that brings nothing is given up)
                step(again == 0 ? "load" : "again", here); whole = false; await All(); quiet.Change(Timeout.Infinite, Timeout.Infinite);
                if (whole) for (int k = 1; k < n; k++) File.Delete(At(k));
                else for (int k = 1; k < n; k++) { stop.ThrowIfCancellationRequested(); using (var o = new FileStream(part, FileMode.Append, FileAccess.Write)) using (var i = File.OpenRead(At(k))) await i.CopyToAsync(o, 1 << 20, stop); if (Len(part) != Begin(k + 1)) { File.Delete(part); throw new IOException("the pieces do not fit"); } File.Delete(At(k)); }
                n = 1; Said("loaded");
                step("check", 0); using var sha = IncrementalHash.CreateHash(HashAlgorithmName.SHA256); using var sum = IncrementalHash.CreateHash(HashAlgorithmName.MD5);
                using (var i = File.OpenRead(part)) { var b = new byte[1 << 18]; long at2 = 0; for (int got; (got = i.Read(b)) > 0;) { stop.ThrowIfCancellationRequested(); sha.AppendData(b, 0, got); sum.AppendData(b, 0, got); step("check", at2 += got); } }
                if (Convert.ToHexStringLower(sum.GetHashAndReset()) != f.Md5) { File.Delete(part); throw new Failed("damaged", "another checksum than GameBanana says"); }
                return Convert.ToHexStringLower(sha.GetHashAndReset());
            }
            catch (Exception e) when (e is not Failed && !stop.IsCancellationRequested && (e is HttpRequestException or OperationCanceledException || e is IOException && !Os.FullDisc(e)))
            {
                quiet.Change(Timeout.Infinite, Timeout.Infinite); Said("broke off after"); Log.Write("mods: " + f.Id + ": " + (e is OperationCanceledException ? "no byte for " + patience / 1000 + " s" : e.Message)); if (again == 3) throw new Failed("noanswer", e.Message); step("again", here); await Task.Delay(Math.Min(pace, 1000) << again, stop);
            }
            catch (IOException e) when (Os.FullDisc(e)) { throw new ModPack.Refused(ModPack.No.Room, "", f.Size * 2 + ModPack.Spare); }
            catch (Exception) when (stop.IsCancellationRequested) { Said("stopped after"); throw; }
        }
    }

    // ------------------------------------------------------------------------------------------------------------- texts of strangers
    static readonly Regex breaks = new(@"<\s*/?\s*(?:br|p|li|ul|ol|div|h[1-6]|tr)\b[^>]*>", RegexOptions.CultureInvariant | RegexOptions.IgnoreCase), hidden = new(@"<\s*(script|style)\b.*?<\s*/\s*\1\s*>", RegexOptions.CultureInvariant | RegexOptions.IgnoreCase | RegexOptions.Singleline), tags = new("<[^>]*>", RegexOptions.CultureInvariant);
    /// <summary>A page's words without its form.</summary>
    static string Words(string html) { if (html.Length > 20_000) html = html[..20_000]; return ends.Replace(WebUtility.HtmlDecode(tags.Replace(breaks.Replace(hidden.Replace(html, " "), " \n "), "")), ". "); }
    static readonly Regex ends = new(@"(?<=[\p{L}\p{N})])\s*\n\s*(?=\S)", RegexOptions.CultureInvariant);      // (a headline or a point of a list without a full stop: all of it stands in one line)
    static string Licence(string s)
    {
        var m = Regex.Match(s, @"creativecommons\.org/licenses/([a-z-]{2,12})/([0-9.]{3})", RegexOptions.CultureInvariant); if (m.Success) return "CC " + m.Groups[1].Value.ToUpperInvariant() + " " + m.Groups[2].Value;
        return Plain(Words(s), 40);
    }
    /// <summary>One line: no control signs, no signs that turn the direction of a text, no more than so many letters.</summary>
    public static string Plain(string? s, int most)
    {
        var b = new StringBuilder();
        foreach (var r in (s ?? "").EnumerateRunes())
        {
            if (b.Length >= most - 1) break; var k = Rune.GetUnicodeCategory(r);
            if (r.Value == 0xFFFD || k is UnicodeCategory.Control or UnicodeCategory.Format or UnicodeCategory.LineSeparator or UnicodeCategory.ParagraphSeparator or UnicodeCategory.SpaceSeparator or UnicodeCategory.PrivateUse) { if (b.Length > 0 && b[^1] != ' ') b.Append(' '); } else b.Append(r.ToString());
        }
        return b.ToString().TrimEnd();
    }
}
