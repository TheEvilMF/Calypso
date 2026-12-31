// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>The page MODS (ui\mods.js):
///   shop.state {kind?, words?, anew?}   -> ModShop.Node(); with a kind the list is shown (newest, liked, find), without one only what is here
///   shop.link   -> {n, file, there} or null: the mod of a link that waits (ModLink.cs), asked for and put first in the list
///   shop.more, shop.open {n}, shop.page {n} (its page at GameBanana, in the browser)
///   shop.get {n, file?, no?, sure?}, shop.stop {n}, shop.seen {n}      sure: he said yes to a mod that brings its own program, to that of this file
///   shop.away {n}                                                     what lies there of an older copy of it, put in by hand, is taken away
///   shop.play {n, what?} (what: the word on another of its buttons), shop.end (what the mod has started goes), shop.heard {id, yes}
///   shop.set {n, on}, shop.top {n}, shop.remove {n}, shop.update {n: 0 = all, file?, sure?}, shop.updates (asks for newer ones), shop.alloff, shop.backon   -> ModShop.Node()
///   {event:'mods', mods} follows whenever something is different, at most five times a second, once the page has asked for the state.</summary>
public sealed partial class Bridge
{
    volatile bool shopSeen; int shopWaits; long shopAt;
    void StartShop() { ModShop.Changed += OnShop; ModProgram.Changed += OnMod; }
    void StopShop() { ModShop.Changed -= OnShop; ModProgram.Changed -= OnMod; }
    /// <summary>A mod with a program of its own came, went, or left something to say. After it has gone the settings are read again: it may have changed the file.</summary>
    void OnMod() { OnShop(); var was = guest; guest = ModProgram.Now != null; if (guest) return; Enqueue(TakeFiles); if (was) host.RestoreIfMinimized(); }
    volatile bool guest;
    void OnShop()
    {
        if (!shopSeen || Interlocked.Exchange(ref shopWaits, 1) == 1) return;
        Task.Delay((int)Math.Clamp(shopAt + 200 - Environment.TickCount64, 0, 200)).ContinueWith(_ => { shopWaits = 0; shopAt = Environment.TickCount64; try { Event(new JsonObject { ["event"] = "mods", ["mods"] = ModShop.Node() }); } catch (Exception e) { Log.Write("mods: " + e); } }, TaskScheduler.Default);
    }
    JsonNode? Shop(string cmd, JsonObject args)
    {
        int Num(string k) => args[k] is JsonValue v && v.TryGetValue<int>(out var n) && n >= 0 ? n : 0; var n = Num("n");
        try
        {
            switch (cmd)
            {
                case "shop.state": shopSeen = true; if (Str(args, "kind") is { } kind) ModShop.Show(kind, Str(args, "words") ?? "", Bool(args, "anew")); ModShop.Look(false); break;
                case "shop.link": { if (ModLink.Waiting() is not { } l) return null; bool there; try { there = ModShop.Link(l.Mod); } catch (GameBanana.Failed) { throw new BridgeException("GameBanana does not answer. Try the link again."); } return new JsonObject { ["n"] = l.Mod, ["file"] = l.File, ["there"] = there }; }
                case "shop.more": ModShop.More(); break;
                case "shop.open": ModShop.Open(n); break;
                case "shop.page": ModsHand.Page(n); return null;
                case "shop.get": if (!allowPlay && Environment.GetEnvironmentVariable("CALYPSO_NO_PLAY") != "1") throw new BridgeException("Nothing is installed in this run (--shot)."); ModShop.Get(n, Num("file"), Num("no"), false, Bool(args, "sure")); break;
                case "shop.away": ModShop.Away(n); break;
                case "shop.play":
                    if (!allowPlay && Environment.GetEnvironmentVariable("CALYPSO_NO_PLAY") != "1") throw new BridgeException("Nothing is started in this run (--shot).");
                    { Settings s; lock (gate) s = settings; if (ModProgram.Start(n, Str(args, "what") ?? "play", s) is { } why) throw new BridgeException(why); break; }
                case "shop.end": ModProgram.EndIt(); break;
                case "shop.heard": ModProgram.Heard(Num("id"), Bool(args, "yes")); break;
                case "shop.stop": ModShop.Stop(n); break;
                case "shop.seen": ModShop.Seen(n); break;
                case "shop.set": ModShop.Set(n, Bool(args, "on")); break;
                case "shop.top": ModShop.Top(n); break;
                case "shop.remove": ModShop.Remove(n); break;
                case "shop.update": ModShop.Update(n, Num("file"), Bool(args, "sure")); break;
                case "shop.updates": ModShop.Updates(); break;
                case "shop.alloff": ModShop.AllOff(); break;
                case "shop.backon": ModShop.BackOn(); break;
                default: throw new ArgumentException("unknown command '" + cmd + "'");
            }
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + e.Message); throw new BridgeException(NotSaved); }
        return ModShop.Node();
    }
}
