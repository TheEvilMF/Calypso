// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>The page SHOWCASE (what each message brings: our notes, section 2; the server's side: Showcase.cs). Each command on a thread of its own: it may wait for the network, and nothing waits for it.
///   show.open -> state, show.leave      show.list {sort, type, from}      show.item {id}, show.comments {id, from}      show.rate {id, stars}, show.comment {id, text}, show.uncomment {id, comment}, show.report {id, comment?}
///   show.share {design, title, canWear, buffer, parts: jpeg small}, show.allow {id, on}, show.delete {id}      show.wear {id, pads}
/// Events: {event:'show', state}, {event:'showBusy', what:'share'|'wear', id, done}. An error is always a sentence for the player.</summary>
public sealed partial class Bridge
{
    void StartShow()
    {
        Showcase.Use(() => { lock (gate) return (settings.OnlineServer, settings.PlayerName); }, onlyHere: !allowPlay);
        Showcase.Changed += OnShow; Showcase.Busy += OnShowBusy; GameLauncher.Exited += OnShowPlayed;
    }
    void StopShow() { Showcase.Changed -= OnShow; Showcase.Busy -= OnShowBusy; GameLauncher.Exited -= OnShowPlayed; Showcase.Stop(); }
    void OnShowPlayed(int code) => Showcase.Played();
    void OnShow() => Event(new JsonObject { ["event"] = "show", ["state"] = Showcase.State() });
    void OnShowBusy(string what, string? id, int done) => Event(new JsonObject { ["event"] = "showBusy", ["what"] = what, ["id"] = id, ["done"] = done });

    static bool IsShow(string cmd) => cmd.StartsWith("show.", StringComparison.Ordinal);
    static void OnShowThread(Action a) => new Thread(() => a()) { IsBackground = true, Name = "Calypso Showcase page" }.Start();

    JsonNode? Show(string cmd, JsonObject args)
    {
        string Id(string key = "id") => Str(args, key) ?? "";
        try
        {
            switch (cmd)
            {
                case "show.open": return Showcase.Open();
                case "show.leave": Showcase.Leave(); return null;
                case "show.list": { int t = args["type"] == null ? 0 : (int)Whole(args["type"], 0, 1027, "the car"); return Showcase.List(Str(args, "sort") ?? "new", t == 0 ? 0 : Type(args), args["from"] == null ? 0 : (int)Whole(args["from"], 0, 1_000_000, "where to go on")); }
                case "show.item": return Showcase.Item(Id());
                case "show.comments": return Showcase.Comments(Id(), args["from"] == null ? 0 : (uint)Whole(args["from"], 0, uint.MaxValue, "where to go on"));
                case "show.rate": return Showcase.Rate(Id(), (int)Whole(args["stars"], 1, 5, "the stars"));
                case "show.comment": return Showcase.Say(Id(), Str(args, "text") ?? "");
                case "show.uncomment": return Showcase.Unsay(Id(), Id("comment"));
                case "show.report": Showcase.Report(Id(), args["comment"] == null ? null : Id("comment")); return null;
                case "show.share": { var p = Parts(args, "jpeg", "small"); return Showcase.Share(Design(args, "design"), Str(args, "title") ?? "", Bool(args, "canWear"), p["jpeg"], p["small"]); }
                case "show.allow": return Showcase.Allow(Id(), Bool(args, "on"));
                case "show.delete": Showcase.Delete(Id()); return null;
                case "show.wear": return Showcase.Wear(Id(), Pads(args));
                default: throw new ArgumentException("unknown command '" + cmd + "'");
            }
        }
        catch (PaintException e) { throw new BridgeException(e.Message); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write(cmd + ": " + e); throw new BridgeException(PaintStore.Why(e, Path.Combine(Paths.DesignsDir, "designs"))); }
    }
}
