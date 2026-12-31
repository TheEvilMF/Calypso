// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>Reads a command a line, {"cmd", ...}, and answers each with a line {"ok", "result"|"error", "ms"}; events come as lines with "event". For show_test.py.
/// prints {test}: the PC's prints, in hex (only into the pipe of the test)      who {name, pc, server}: another player from now on (PS3_NET_PC)</summary>
static class ShowTest
{
    static string server = "", name = ""; static readonly object o = new();
    static void Put(JsonObject j) { lock (o) { Console.Out.WriteLine(j.ToJsonString()); Console.Out.Flush(); } }
    static void Main()
    {
        Showcase.Use(() => (server, name), true);
        Showcase.Changed += () => Put(new JsonObject { ["event"] = "show", ["state"] = Showcase.State() });
        Showcase.Busy += (w, i, p) => Put(new JsonObject { ["event"] = "showBusy", ["what"] = w, ["id"] = i, ["done"] = p });
        while (Console.In.ReadLine() is { } l)
        {
            var a = JsonNode.Parse(l)!.AsObject(); string S(string k) => a[k]?.GetValue<string>() ?? ""; int N(string k) => a[k]?.GetValue<int>() ?? 0; var t = System.Diagnostics.Stopwatch.StartNew(); JsonNode? r = null; string? no = null;
            try
            {
                switch (S("cmd"))
                {
                    case "prints": { var all = new JsonArray(); foreach (var p in ShowPrints.All(a["test"]!.GetValue<bool>())) all.Add(p.Kind + ":" + Convert.ToHexStringLower(p.Value)); r = all; break; }
                    case "who": Showcase.Stop(); server = S("server"); name = S("name"); Environment.SetEnvironmentVariable("PS3_NET_PC", S("pc")); break;
                    case "open": r = Showcase.Open(); break;
                    case "state": r = Showcase.State(); break;
                    case "leave": Showcase.Leave(); break;
                    case "list": r = Showcase.List(S("sort"), N("type"), N("from")); break;
                    case "item": r = Showcase.Item(S("id")); break;
                    case "comments": r = Showcase.Comments(S("id"), (uint)N("from")); break;
                    case "rate": r = Showcase.Rate(S("id"), N("stars")); break;
                    case "comment": r = Showcase.Say(S("id"), S("text")); break;
                    case "uncomment": r = Showcase.Unsay(S("id"), S("comment")); break;
                    case "report": Showcase.Report(S("id"), a["comment"] == null ? null : S("comment")); break;
                    case "share": r = Showcase.Share(S("design"), S("title"), N("open") == 1, File.ReadAllBytes(S("jpeg")), File.ReadAllBytes(S("small"))); break;
                    case "allow": r = Showcase.Allow(S("id"), N("on") == 1); break;
                    case "delete": Showcase.Delete(S("id")); break;
                    case "wear": r = Showcase.Wear(S("id"), new[] { 0 }); break;
                    case "picture": r = new AssetServer(null).TryServe(new Uri("https://disc.calypso/show/" + S("file")), out var b, out var mime) ? mime + " " + b.Length : null; break;
                    case "pictures": { var g = Enumerable.Range(1, N("n")).Select(i => Task.Run(() => Showcase.TryPicture(i + "_small.jpg", out _))).ToArray(); Task.WaitAll(g); r = g.Count(x => x.Result); break; }
                }
            }
            catch (PaintException e) { no = e.Message; }
            catch (Exception e) { no = "NOT A SENTENCE: " + e; }
            var q = new JsonObject { ["ok"] = no == null, ["ms"] = t.ElapsedMilliseconds }; if (no == null) q["result"] = r; else q["error"] = no; Put(q);
        }
        Showcase.Stop();
    }
}
