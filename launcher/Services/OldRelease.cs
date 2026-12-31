// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.IO.Compression;
using System.Net;

namespace Calypso;

/// <summary>Files of an older version of Calypso out of its own release on GitHub, for the mods made for exactly that one (ModHouse.cs): its list has to be signed with our key and to be of that very version; every file is as the list says. Kept in `dir`, each under its checksum.</summary>
public static class OldRelease
{
    /// <summary>.../releases/latest/download/ -> .../releases/download/v1.1.7/</summary>
    static string At(string version) { const string newest = "/releases/latest/download"; var s = Updater.Server.TrimEnd('/'); return s.EndsWith(newest, StringComparison.Ordinal) ? s[..^newest.Length] + "/releases/download/v" + version + "/" : s + "/v" + version + "/"; }

    public static async Task<UpdateList> List(string version, CancellationToken c)
    {
        using var m = new MemoryStream(); using var quiet = CancellationTokenSource.CreateLinkedTokenSource(c); quiet.CancelAfter(20000);
        try
        {
            using var r = await Updater.Get(Updater.ListName, 0, quiet.Token, At(version)); r.EnsureSuccessStatusCode(); using var s = await r.Content.ReadAsStreamAsync(quiet.Token); var b = new byte[65536];
            for (int n; (n = await s.ReadAsync(b, quiet.Token)) > 0;) { m.Write(b, 0, n); if (m.Length > 8 << 20) throw new InvalidDataException("the list has no end"); }
        }
        catch (Exception e) when (!c.IsCancellationRequested && e is HttpRequestException or OperationCanceledException or IOException) { throw new GameBanana.Failed("nocalypso", "the list of " + version + ": " + e.Message); }
        try { var l = UpdateList.Read(m.ToArray(), Updater.Key); return l.Version == version ? l : throw new InvalidDataException("it is the list of " + l.Version); }
        catch (Exception e) when (e is InvalidDataException or System.Text.Json.JsonException or InvalidOperationException or NullReferenceException) { throw new GameBanana.Failed("nocalypso", "the list of " + version + ": " + e.Message); }
    }

    /// <summary>The packs that have these files in them.</summary>
    public static List<UpdateList.Pack> Packs(UpdateList l, IEnumerable<string> want) { var left = want.ToHashSet(); return l.Packs.Where(k => k.Inside.Count(left.Remove) > 0).ToList(); }

    public static async Task Load(UpdateList l, Dictionary<string, long> want, string dir, Action<long, long> step, CancellationToken c)
    {
        Directory.CreateDirectory(dir); var packs = Packs(l, want.Keys.Where(h => !File.Exists(Path.Combine(dir, h)))); long all = packs.Sum(k => k.Bytes), before = 0; step(0, all);
        foreach (var k in packs)
        {
            var part = Path.Combine(dir, k.Sha + ".part");
            for (int again = 0; ; again++)
                try
                {
                    long at = File.Exists(part) ? new FileInfo(part).Length : 0; if (at > k.Bytes) { File.Delete(part); at = 0; }
                    if (at < k.Bytes)
                    {
                        using var quiet = CancellationTokenSource.CreateLinkedTokenSource(c); quiet.CancelAfter(30000); using var r = await Updater.Get(k.Name, at, quiet.Token, At(l.Version)); r.EnsureSuccessStatusCode();
                        if (at > 0 && (r.StatusCode != HttpStatusCode.PartialContent || r.Content.Headers.ContentRange?.From != at)) at = 0;
                        using var s = await r.Content.ReadAsStreamAsync(quiet.Token); using var o = new FileStream(part, at > 0 ? FileMode.Append : FileMode.Create, FileAccess.Write, FileShare.Read); var b = new byte[1 << 17];
                        for (int n; (n = await s.ReadAsync(b, quiet.Token)) > 0;) { quiet.CancelAfter(30000); if ((at += n) > k.Bytes) break; o.Write(b, 0, n); step(before + at, all); }
                    }
                    if (new FileInfo(part).Length < k.Bytes) throw new IOException("it broke off"); if (new FileInfo(part).Length > k.Bytes || Updater.Sha(part) != k.Sha) { File.Delete(part); throw new IOException("arrived damaged: " + k.Name); }
                    break;
                }
                catch (Exception e) when (!c.IsCancellationRequested && e is HttpRequestException or OperationCanceledException or IOException && !Os.FullDisc(e))
                {
                    Log.Write("mods: " + l.Version + ": " + e.Message); if (again == 3) throw new GameBanana.Failed("nocalypso", e.Message); await Task.Delay(500 << again, c);
                }
            using (var z = ZipFile.OpenRead(part))
                foreach (var h in k.Inside)
                {
                    if (!want.TryGetValue(h, out var size) || File.Exists(Path.Combine(dir, h))) continue; c.ThrowIfCancellationRequested(); var to = Path.Combine(dir, h) + ".new"; var b = new byte[1 << 17]; long at = 0;
                    using (var s = (z.GetEntry(h) ?? throw new GameBanana.Failed("nocalypso", "not in it: " + h)).Open()) using (var o = File.Create(to)) for (int n; at <= size && (n = s.Read(b)) > 0; at += n) o.Write(b, 0, n);
                    if (at != size || Updater.Sha(to) != h) { File.Delete(to); throw new GameBanana.Failed("nocalypso", "damaged in " + k.Name); } File.Move(to, Path.Combine(dir, h), true);
                }
            File.Delete(part); before += k.Bytes;
        }
    }
}
