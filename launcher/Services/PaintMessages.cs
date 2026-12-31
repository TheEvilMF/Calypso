// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>The Paint Shop's messages (the page's side of them: ui\paint\io.js; what they do to the files: PaintStore.cs):
///   paint.cars     [{name, type, title, there, isNew}]   in the order of the page's strip; there: its files are on this PC
///   paint.list     {designs:[{id, name, car, type, changed, number, pads, stale, share, from}], playing, last}   newest first. number: what the game knows it by, 0 = never put on; pads: who wears it; stale: changed since it was
///                  put on; share: may it go to the Showcase: yes, put = put it on first, stale = put it on again first, show = it is from there; from: {item, creator, wheel} or null: a paint job out of the Showcase (PaintShow.cs), not to be opened;
///                  last: the car of the last match, 0 = none yet
///   paint.buffer   {bytes} -> {buffer:n}: memory both sides see, for what is too large for a message. It comes as the event sharedbufferreceived with {"buffer":n}, before or after the answer, and goes with the next
///                  command that names it (or after a minute). Such a command has buffer:n and parts:[[name, at, length], ..]
///   paint.save     {id, parts: file undo? preview} -> null
///   paint.put      {doc, name, type, words:{k1:[r,g,b], skin, k2:[r,g,b], wheel:[r,g,b]}, pads:[0..3], parts: colour finish cdz} -> {number}
///   paint.wear     {id, pads} -> {number}: one out of the Showcase that is here already, on the car again
///   paint.off      {type, pads} -> null: factory paint        paint.remove  {id} -> null
///   paint.thumb    {name, parts: jpeg} -> null                 paint.clip    {name, parts: png} -> null: the file and the picture onto the clipboard
///   paint.saveAs   {name, parts: bytes} -> {path} | null       paint.pick    -> {token, name} | null: a picture that is watched from now on       (both wait for the player: not in the row of the others)
/// Events: {event:'paintChosen'} the game has changed who wears what; {event:'paintSheet', token} a watched picture was saved again.
/// Pictures and layers stay on this PC: what other players get is the .cdz, the finished paint.</summary>
public sealed partial class Bridge
{
    const long MostShared = 256L << 20;

    void StartPaint()
    {
        PaintDialogs.Silent = host.Silent;
        PaintStore.ChosenChanged += OnPaintChosen;
        PaintDialogs.SheetChanged += OnPaintSheet;
        Enqueue(() =>
        {
            try { PaintStore.CleanUp(Playing()); }
            catch (Exception e) { Log.Write("designs, cleaning up: " + e.Message); }
        });
    }

    void StopPaint()
    {
        PaintStore.ChosenChanged -= OnPaintChosen;
        PaintDialogs.SheetChanged -= OnPaintSheet;
        PaintStore.Stop(); PaintDialogs.Stop();
    }

    void OnPaintChosen() => Event(new JsonObject { ["event"] = "paintChosen" });
    void OnPaintSheet(string token) => Event(new JsonObject { ["event"] = "paintSheet", ["token"] = token });

    /// <summary>A command that waits for the player in a window of Windows: on a thread of its own, or every other message would wait with it.</summary>
    static bool IsPaintDialog(string cmd) => cmd is "paint.saveAs" or "paint.pick";
    static void OnOwnThread(Action a) { var t = new Thread(() => a()) { IsBackground = true, Name = "Calypso file window" }; if (!Os.Linux) t.SetApartmentState(ApartmentState.STA); t.Start(); }

    /// <summary>A game that may have the files of the designs open. (Tests: with CALYPSO_DESIGNS it is a copy somewhere else, so any counts.)</summary>
    static bool Playing() => GameLauncher.RunningGamePid() != 0 || (Environment.GetEnvironmentVariable("CALYPSO_DESIGNS") is { Length: > 0 } && System.Diagnostics.Process.GetProcessesByName("twistedmetal").Length > 0);

    JsonNode? Paint(string cmd, JsonObject args)
    {
        try
        {
            switch (cmd)
            {
                case "paint.cars":
                    return new JsonArray(PaintFiles.Cars.Select(c => (JsonNode)new JsonObject { ["name"] = c.Name, ["type"] = c.Type, ["title"] = c.Title, ["there"] = PaintFiles.There(c), ["isNew"] = c.IsNew }).ToArray());
                case "paint.list":
                    return new JsonObject
                    {
                        ["designs"] = new JsonArray(PaintStore.List().Select(d => (JsonNode)new JsonObject
                        {
                            ["id"] = d.Id, ["name"] = d.Name, ["car"] = d.Car, ["type"] = d.Type, ["changed"] = d.Changed.ToString("yyyy-MM-ddTHH:mm:ss.fffZ", System.Globalization.CultureInfo.InvariantCulture), ["number"] = d.Number,
                            ["pads"] = new JsonArray(d.Pads.Select(p => (JsonNode)p).ToArray()), ["stale"] = d.Stale, ["share"] = d.Share,
                            ["from"] = d.From is { } f ? new JsonObject { ["item"] = f.Item, ["creator"] = f.Creator, ["wheel"] = f.Wheel } : null,
                        }).ToArray()),
                        ["playing"] = Playing(), ["last"] = PaintStore.LastCar(),
                    };
                case "paint.buffer": return new JsonObject { ["buffer"] = host.Share(Whole(args["bytes"], 1, MostShared, "the size of the memory")) };
                case "paint.save":
                {
                    var p = Parts(args, "file", "undo?", "preview");
                    PaintStore.Save(Design(args, "id"), p["file"], p.GetValueOrDefault("undo"), p["preview"]);
                    return null;
                }
                case "paint.put":
                {
                    var p = Parts(args, "colour", "finish", "cdz");
                    var w = args["words"] as JsonObject ?? throw Odd("the colours beneath the design");
                    string words = Rgb(w["k1"]) + " " + Whole(w["skin"], 0, 11, "the factory skin") + " " + Rgb(w["k2"]) + " " + Rgb(w["wheel"]);
                    return new JsonObject { ["number"] = PaintStore.PutOnCar(Design(args, "doc"), Str(args, "name") ?? "", Type(args), words, Pads(args), p["colour"], p["finish"], p["cdz"]) };
                }
                case "paint.wear": return new JsonObject { ["number"] = PaintStore.WearAgain(Design(args, "id"), Pads(args)) };
                case "paint.off": PaintStore.TakeOff(Type(args), Pads(args)); return null;
                case "paint.remove": PaintStore.Remove(Design(args, "id"), Playing()); return null;
                case "paint.thumb": { var p = Parts(args, "jpeg"); PaintStore.KeepPicture((PaintFiles.Named(Str(args, "name")) ?? throw Odd("the car")).Name, p["jpeg"]); return null; }
                case "paint.clip": { var p = Parts(args, "png"); PaintDialogs.Copy(Str(args, "name") ?? "", p["png"]); return null; }
                case "paint.saveAs":
                {
                    var p = Parts(args, "bytes");
                    return PaintDialogs.SaveAs(host.Handle, Str(args, "name") ?? "", p["bytes"]) is { } path ? new JsonObject { ["path"] = path } : null;
                }
                case "paint.pick": return PaintDialogs.Pick(host.Handle) is { } sheet ? new JsonObject { ["token"] = sheet.Token, ["name"] = sheet.Name } : null;
                default: throw new BridgeException("unknown command '" + cmd + "'");
            }
        }
        catch (PaintException e) { Log.Write(cmd + ": " + e.Message); throw new BridgeException(e.Message); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write(cmd + ": " + e); throw new BridgeException(PaintStore.Why(e, Path.Combine(Paths.DesignsDir, "designs"))); }
        catch (Exception e) when (e is not BridgeException) { Log.Write(cmd + ": " + e); throw new BridgeException("That did not work. Try again."); }
    }

    // ---- nothing the page sends is taken as it is
    static PaintException Odd(string what) => new("The Paint Shop asked for something Calypso cannot do (" + what + "). Nothing was changed.");
    static long Whole(JsonNode? n, long least, long most, string what) => n is JsonValue v && v.TryGetValue<long>(out var i) && i >= least && i <= most ? i : throw Odd(what);
    static string Design(JsonObject a, string key) => Str(a, key) is { } s && PaintStore.IsId(s) ? s : throw Odd("the number of the design");
    static int Type(JsonObject a) { int t = (int)Whole(a["type"], 900, 1027, "the car"); return PaintFiles.Cars.Any(c => c.Type == t) ? t : throw Odd("the car"); }
    static int[] Pads(JsonObject a) => a["pads"] is JsonArray { Count: <= 4 } l ? l.Select(p => (int)Whole(p, 0, 3, "the player")).Distinct().ToArray() : throw Odd("the players");
    static string Rgb(JsonNode? n) => n is JsonArray { Count: 3 } l ? string.Concat(l.Select(c => Whole(c, 0, 255, "a colour").ToString("x2"))) : throw Odd("a colour");

    /// <summary>What a command brings in shared memory: copies of its parts, checked against the memory's borders. The memory is given back. A name with "?" may be missing.</summary>
    Dictionary<string, byte[]> Parts(JsonObject args, params string[] names)
    {
        using var m = host.TakeShared(Whole(args["buffer"], 1, int.MaxValue, "the memory")) ?? throw new PaintException("The Paint Shop took too long to hand over its pictures. Try again.");
        var found = new Dictionary<string, byte[]>();
        foreach (var p in args["parts"] as JsonArray ?? new JsonArray())
        {
            if (p is not JsonArray { Count: 3 } q || q[0] is not JsonValue v || !v.TryGetValue<string>(out var name) || !(names.Contains(name) || names.Contains(name + "?")) || found.ContainsKey(name)) throw Odd("a part it does not know");
            long at = Whole(q[1], 0, m.Size, "part '" + name + "'"), length = Whole(q[2], 1, m.Size - at, "part '" + name + "'");
            found[name] = m.Read(at, (int)length);
        }
        foreach (var n in names) if (!n.EndsWith('?') && !found.ContainsKey(n)) throw Odd("part '" + n + "' is missing");
        return found;
    }
}
