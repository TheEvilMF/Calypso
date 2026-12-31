// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Buffers.Binary;
using System.Globalization;
using System.IO.Pipes;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>"Playing Calypso" in the player's own Discord. While the game runs this asks the Discord program on the same PC (a named pipe on Windows, a socket on Linux: discord-ipc-0 to 9)
/// to show it; no server, no account, no key is involved, and where no Discord runs nothing happens. What the game does stands in last_match\now.json, which it writes itself
/// (twistedmetal\src\tm_last_match.cpp): menus or match, kind of match, map, car. No name, no room and no address is in there or goes out.
/// Discord takes the status away by itself when the pipe is closed. Settings: discordStatus.</summary>
public static class DiscordStatus
{
    /// <summary>The number of "Calypso" among Discord's applications: public, every status carries it.</summary>
    const string App = "1586315552186437805";
    const string Page = "https://github.com/TheEvilMF/Calypso";
    static readonly object gate = new(); static Thread? thread;
    static string File_ => Path.Combine(Paths.Root, "last_match", "now.json");

    /// <summary>Once, when the launcher starts.</summary>
    public static void Start(Func<bool> wanted)
    {
        GameLauncher.Started += _ => Follow(wanted, true);
        Task.Run(() => { try { if (GameLauncher.RunningGamePid() != 0) Follow(wanted, false); } catch (Exception e) { Log.Write("discord: " + e.Message); } });      // a game that a closed launcher left running
    }

    static void Follow(Func<bool> wanted, bool fresh)
    {
        lock (gate)
        {
            if (thread is { IsAlive: true }) return;
            if (fresh) try { File.Delete(File_); } catch (Exception) { }      // of the last time
            thread = new Thread(() => { try { Run(wanted, () => GameLauncher.RunningGamePid() != 0, File_); } catch (Exception e) { Log.Write("discord: " + e.Message); } }) { IsBackground = true, Name = "Calypso Discord status" };
            thread.Start();
        }
    }

    /// <summary>--discord &lt;now.json&gt;, for tests: the same without a game, until a file "stop" lies beside it.</summary>
    public static int Test(string file) { var stop = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(file))!, "stop"); Run(() => true, () => !File.Exists(stop), file, t => File.AppendAllText(file + ".log", t + "\n")); return 0; }

    static void Run(Func<bool> wanted, Func<bool> runs, string file, Action<string>? say = null)
    {
        long began = DateTimeOffset.UtcNow.ToUnixTimeSeconds(), next = 0, sentAt = -100000; string? sent = null; Stream? to = null; bool told = false; int misses = 0;
        try
        {
            while (runs())
            {
                long now = Environment.TickCount64;
                if (!wanted()) { to?.Dispose(); to = null; sent = null; }
                else
                {
                    if (to == null && now >= next)
                    {
                        to = Open(); sent = null; next = now + (++misses < 4 ? 10000 : 30000);      // Discord may still be starting
                        if (to != null && !told) { told = true; Log.Write("discord: the status is shown"); }
                    }
                    if (to != null)
                    {
                        var act = Activity(file, began); var s = act.ToJsonString();
                        // its own limit: five in 20 seconds; the same again once a minute, or a Discord that was started anew would show nothing
                        if (now - sentAt >= (s != sent ? 5000 : 60000))
                        {
                            sentAt = now;
                            var answer = Ask(to, 1, new JsonObject { ["cmd"] = "SET_ACTIVITY", ["args"] = new JsonObject { ["pid"] = Environment.ProcessId, ["activity"] = act }, ["nonce"] = Guid.NewGuid().ToString() });
                            say?.Invoke(answer ?? "no answer"); if (answer != null) sent = s; else { to.Dispose(); to = null; next = now + 10000; }
                        }
                    }
                }
                Thread.Sleep(1000);
            }
        }
        finally { to?.Dispose(); }
    }

    /// <summary>What the friends see: a line about what is played, a line about where, and since when.</summary>
    static JsonObject Activity(string file, long began)
    {
        string where = "", mode = "", map = "", car = "";
        try { if (JsonNode.Parse(File.ReadAllText(file)) is JsonObject o) { string T(string k) => o[k] is JsonValue v && v.TryGetValue(out string? s) ? Clean(s) : ""; where = T("where"); mode = T("mode"); map = T("map"); car = T("car"); } }
        catch (Exception e) when (e is IOException or JsonException or UnauthorizedAccessException) { }      // not there yet, or just being written
        string top = where != "match" ? "In the menus" : mode switch { "online" => "Online match", "story" => "Story mode", "split" => "Split screen", "challenge" => "Challenge match", "training" => "Live training", _ => "In a match" };
        string low = where != "match" ? "" : map != "" && car != "" ? map + ", driving " + car : map != "" ? map : car != "" ? "Driving " + car : "";
        var a = new JsonObject { ["details"] = top };
        if (low.Length >= 2) a["state"] = low;
        a["timestamps"] = new JsonObject { ["start"] = began };
        a["buttons"] = new JsonArray(new JsonObject { ["label"] = "Get Calypso", ["url"] = Page });
        return a;
    }
    static string Clean(string? s) { var t = string.Concat((s ?? "").Where(c => !char.IsControl(c))).Trim(); return t.Length > 48 ? t[..48] : t; }

    static IEnumerable<string> Places()
    {
        if (OperatingSystem.IsWindows()) { for (int i = 0; i < 10; i++) yield return "discord-ipc-" + i.ToString(CultureInfo.InvariantCulture); yield break; }
        var dirs = new[] { "XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP" }.Select(Environment.GetEnvironmentVariable).Where(d => !string.IsNullOrEmpty(d)).Append("/tmp").Distinct();
        foreach (var d in dirs)
            foreach (var below in new[] { "", "app/com.discordapp.Discord", "snap.discord", ".flatpak/com.discordapp.Discord/xdg-run", "app/dev.vencord.Vesktop", ".flatpak/dev.vencord.Vesktop/xdg-run" })      // as it is, Flatpak, Snap
                for (int i = 0; i < 10; i++) { var p = Path.Combine(d!, below, "discord-ipc-" + i.ToString(CultureInfo.InvariantCulture)); if (File.Exists(p)) yield return p; }
    }

    static Stream? Open()
    {
        foreach (var name in Places())
        {
            NamedPipeClientStream? p = null;
            try
            {
                p = new NamedPipeClientStream(".", name, PipeDirection.InOut, PipeOptions.Asynchronous); p.Connect(200);      // (.NET takes a whole path as a name on Linux: the socket itself)
                if (Ask(p, 0, new JsonObject { ["v"] = 1, ["client_id"] = App }) is { } hello && hello.Contains("\"READY\"")) return p;
            }
            catch (Exception e) when (e is IOException or TimeoutException or UnauthorizedAccessException or OperationCanceledException or InvalidOperationException or System.Net.Sockets.SocketException) { }
            p?.Dispose();
        }
        return null;
    }

    /// <summary>One message and its answer, or null: a number of four bytes for its kind, one for its length, then the text.</summary>
    static string? Ask(Stream to, int kind, JsonObject what)
    {
        try
        {
            using var end = new CancellationTokenSource(4000); Send(to, kind, Encoding.UTF8.GetBytes(what.ToJsonString()), end.Token);
            for (int i = 0; i < 8; i++)
            {
                var head = new byte[8]; to.ReadExactlyAsync(head, end.Token).AsTask().GetAwaiter().GetResult();
                int k = BinaryPrimitives.ReadInt32LittleEndian(head), n = BinaryPrimitives.ReadInt32LittleEndian(head.AsSpan(4)); if (n is < 0 or > 1 << 20) return null;
                var b = new byte[n]; to.ReadExactlyAsync(b, end.Token).AsTask().GetAwaiter().GetResult();
                if (k == 3) { Send(to, 4, b, end.Token); continue; }      // it asks whether we are there
                return k == 1 ? Encoding.UTF8.GetString(b) : null;                   // 2: it closes
            }
        }
        catch (Exception e) when (e is IOException or OperationCanceledException or ObjectDisposedException or InvalidOperationException) { }
        return null;
    }
    static void Send(Stream to, int kind, byte[] text, CancellationToken end)
    {
        var b = new byte[8 + text.Length]; BinaryPrimitives.WriteInt32LittleEndian(b, kind); BinaryPrimitives.WriteInt32LittleEndian(b.AsSpan(4), text.Length); text.CopyTo(b, 8);
        to.WriteAsync(b, end).AsTask().GetAwaiter().GetResult(); to.FlushAsync(end).GetAwaiter().GetResult();
    }
}
