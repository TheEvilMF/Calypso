// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Diagnostics;
using System.Globalization;
using System.Reflection;
using System.Text.Json;
using System.Text.Json.Nodes;
using Calypso.Host;

namespace Calypso;

/// <summary>The launcher's side of the page.
/// Page -> launcher:  window.chrome.webview.postMessage({id, cmd, args})
/// Launcher -> page:  {id, ok:true, result} or {id, ok:false, error}   (the reply to that id)
///                    {event:'preparing', done, total} (the pictures of the mods, before a start), {event:'gameStarted', pid}, {event:'gameExited', code, pid},
///                    (gameExited has a trouble when it was one: StartTrouble.Why), {event:'gameStep', step} (how far a start is), {event:'gameWaits', on} (it runs, but no window has come),
///                    {event:'bakeStarted', waiting}, {event:'bakeProgress', phase, done, total}, {event:'bakeFinished', code}
///                    (Evil HD making new textures after a game), {event:'closeAsked', reason:'game'|'bake'} (the window
///                    was asked to close, e.g. Alt+F4, while the game or the bake this launcher started runs),
///                    {event:'files', files} (the game's files are changed: {program, linux}, or null: all is right; as in state: GameFiles.cs),
///                    {event:'settingsChanged', settings}, {event:'inputChanged', input}   (somebody else wrote the file: the game's
///                    own PC SETTINGS page), {event:'window', maximized}   (from the window itself: WinHost)
/// Commands:
///   state            {version, root, disc:{found,path}, game:{built,path,eboot,ebootPath}, settings:{...},
///                     evilHd:{packFound,textures,bytes,waiting,tool,esrgan}, gameRunning, gamePid, baking, bake, settingsError,
///                     monitors, input, pc}
///                    (pc = what calypso_pc.exe says about this PC: {card:{name,memory,shared}, sets:[{id,scale,aniso,ao,mblur}],
///                    best:<id>}, null while or when it does not answer; {event:'pc', pc} when it has)
///                    (disc.path is where the game files are expected while they are missing: the #setup page shows it;
///                    gameRunning / baking also count a game or bake this launcher did not start)
///   status           {gameRunning, gamePid, baking, bake:{phase,done,total}|null}   (cheap: the page polls it)
///   settings.get     the settings {key: value}
///   settings.set     {key, value} -> the settings after the change (saved at once); error when the key or value is refused,
///                    or when Calypso.json cannot be written (the change is then used until Calypso closes)
///   settings.reset   {keys?:[...]} -> the settings with those (default: all) core keys back to their defaults (saved)
///   songs.list       [{index, title, artist, url:'https://disc.calypso/music/<i>.mp3', score, seconds}]  ([] without the disc)
///   play             {dryRun?:bool} -> {started, pid, error, folder, stopped, notice, env}; 'gameStarted' comes first on a real start
///   play.stop        ends the start while the mods are prepared: play then answers stopped
///   mods.list, mods.set {id, on}   -> {problems, mods} (ModsNode)
///   shop.*           the page MODS: Services\ModsMessages.cs
///   music.folder -> {path, there}   music.pick -> {path} | null   (the songs of a folder: OwnMusic.Folder; the page keeps the choice as ownMusicFolder)
///   lists.list | lists.add {link} | lists.name {address, name} | lists.remove {address}   -> {lists:[{address, kind, name, picture}], added, named (false: Spotify did not say its name)}   (OwnMusic)
///   input.set        {key, value} or {values:{key: value, ...}} -> input (as in state): writes input.cfg
///   input.keys       {keys:[{when, key, to}, ...]} -> input: the whole keyboard and mouse map; without keys: back to the defaults
///   input.reset      -> input: the controller settings of input.cfg back to the defaults (keyboard lines stay)
///   evilhd.make      {word:"go"|"pause"|"no"} -> evilHd.make: the whole pack, made in the background on a player's PC (EvilHdMaker.cs);
///                    {event:'evilMake', all, make} follows whenever something of it changes
///   evilhd.bake      -> null: makes the textures waiting in evilhd\new now (bakeStarted ... bakeFinished follow)
///   play             {dryRun?:bool, careful?:bool} -> {started, pid, error, folder, stopped, notice, env}; play.stop; play.end (a game that shows no window goes); play.report -> {text};
///                    play.anew (Linux: Wine's folder goes, the next start makes it)
///   openFolder       {which:'saves'|'logs'|'playlogs'|'root'|'mods'|'evilhd'|'wrapper'} -> {path}   (Explorer opens it)
///   paint.*          the Paint Shop: Services\PaintMessages.cs
///   update.check     {wait: ms} -> update (as in state: Updater.Status()), asked again when the last answer is old; update.now, update.stop, update.seen -> update
///                    update.back (to the version before, while the new one's game was never at its title), update.stay -> update
///                    {event:'update', update} while it loads and when it is there; null: this Calypso has no updates
///   window.minimize, window.close {force?:bool} -> {closed} (not forced: refused while the game or the bake this launcher
///                    started runs; 'closeAsked' follows), window.maximize (and back), window.dragStart, window.resizeStart {edge}
///   log              {text}: a line from the page into launcher.log
/// Window commands run at once on the window's thread; everything else runs in order, one at a time, on a worker (a
/// volume slider's settings.set calls land in the order they were sent).</summary>
public sealed partial class Bridge
{
    readonly WinHost host;
    readonly bool allowPlay;
    readonly object gate = new();        // the settings object
    readonly object chainGate = new();
    Task chain = Task.CompletedTask;
    readonly Settings settings;
    JsonObject? pc;                      // calypso_pc.exe's answer (PcInfo)
    readonly FileSystemWatcher? files;   // Calypso.json and input.cfg, which the game's own page writes too
    readonly System.Threading.Timer filesTimer;
    string inputShown = "";              // input.cfg as the page has it
    int lastPid;                         // the game this launcher started last (gameExited names it)
    volatile CancellationTokenSource? playStop;   // ends the start that is under way

    public static string Version { get; } =
        typeof(Bridge).Assembly.GetCustomAttribute<AssemblyInformationalVersionAttribute>()?.InformationalVersion
        ?? typeof(Bridge).Assembly.GetName().Version?.ToString(3) ?? "1.1.0";

    /// <param name="allowPlay">false in --shot runs (and with CALYPSO_NO_PLAY=1): 'play' then only answers dry runs</param>
    public Bridge(WinHost host, bool allowPlay)
    {
        this.host = host; this.allowPlay = allowPlay;
        settings = Settings.Load();
        if (settings.LastError != null) Log.Write("settings: " + settings.LastError);
        settings.KeepGood();
        filesTimer = new System.Threading.Timer(_ => Enqueue(TakeFiles));
        files = WatchFiles();
        GameLauncher.LogLine += OnGameLog;
        GameLauncher.Preparing += OnPreparing;
        GameLauncher.Started += OnGameStarted;
        GameLauncher.Exited += OnGameExited;
        DiscordStatus.Start(() => settings.Discord);
        StartTrouble.Name = () => settings.PlayerName;
        StartTrouble.Step += OnStep; StartTrouble.Waits += OnWaits;
        GameLauncher.BakeStarted += OnBakeStarted;
        GameLauncher.BakeProgress += OnBakeProgress;
        GameLauncher.BakeFinished += OnBakeFinished;
        host.CloseGuard = CloseReason;
        host.CloseAsked += OnCloseAsked;
        host.Place = settings.Get(PlaceKey) as string;
        host.Placed += place => Enqueue(() => settings.Set(PlaceKey, place));
        if (!Os.Linux) GameLauncher.ScreenBack();  // a rate a game left behind when even its guard was gone
        if (settings.FirstStart && !Os.Linux) Enqueue(AskPc);   // before the page's first question: it shows what suits this PC from the start
        else Task.Run(AskPc);
        StartPaint(); StartShop(); StartShow();
        EvilHdMaker.Changed += OnEvilMake;
        if (allowPlay) EvilHdMaker.Begin();
        Updater.Changed += OnUpdate; Updater.Go += OnUpdateGo;
    }

    // ---------------- updates (Updater.cs) ----------------
    static JsonNode? PageUpdate() => Updater.Status();
    void OnUpdate() => Event(new JsonObject { ["event"] = "update", ["update"] = PageUpdate() });
    void OnUpdateGo() => host.Close();
    bool confirmed;
    /// <summary>The page asks for its state for the first time: this version works. From here on the server is asked, too.</summary>
    void UpdateFirst() { if (confirmed || !Paths.Player) return; confirmed = true; if (allowPlay) Updater.Confirm(); _ = Task.Run(() => Updater.Check(TimeSpan.Zero)); LookAtFiles(); }
    void UpdateState(JsonObject o)
    {
        if (!Paths.Player) return;
        o["update"] = PageUpdate(); if (Updater.News() is { } news) o["news"] = news;
        lock (gate) o["files"] = changed?.DeepClone();
    }
    JsonObject? changed;                 // the game's files that are not Calypso's own any more (GameFiles.cs); null: all is right
    /// <summary>Looks at the start and after each game; the page hears of it when it is known.</summary>
    void LookAtFiles() => Task.Run(() =>
    {
        try { var now = GameFiles.Look(); lock (gate) changed = now; Event(new JsonObject { ["event"] = "files", ["files"] = now?.DeepClone() }); }
        catch (Exception e) { Log.Write("files: " + e.Message); }
    });
    JsonNode? Update(string cmd, JsonObject args)
    {
        switch (cmd)
        {
            case "update.now": Updater.Now(); break;
            case "update.stop": Updater.Stop(); break;
            case "update.seen": Updater.Seen(); break;
            case "update.stay": Updater.Stay(); break;
            case "update.back": if (Updater.Return() is { } no) throw new BridgeException(no); break;
            case "update.check": Updater.Check(TimeSpan.FromMinutes(10)).Wait(args["wait"] is JsonValue v && v.TryGetValue<int>(out var ms) ? Math.Clamp(ms, 0, 5000) : 0); break;
            default: throw new ArgumentException("unknown command '" + cmd + "'");
        }
        return PageUpdate();
    }
    void OnEvilMake(bool all) => Event(new JsonObject { ["event"] = "evilMake", ["all"] = all, ["make"] = EvilHdMaker.Status() });

    /// <summary>Asks calypso_pc.exe about this PC (about a quarter of a second) and tells the page.</summary>
    void AskPc()
    {
        string screen; int monitor;
        lock (gate) { screen = settings.MonitorName; monitor = settings.Monitor; }
        var answer = PcInfo.Ask(screen, monitor);
        EvilHdMaker.Know(answer);
        if (answer == null) return;
        var id = screen.Length == 0 && monitor > 0 ? PcInfo.ScreenId(answer, monitor) : null;
        lock (gate)
        {
            pc = answer; settings.SuitThisPc(PcInfo.BestSet(answer));
            if (id != null && settings.Monitor == monitor) { settings.Set("monitorName", id); settings.Set("monitor", 0); }      // the number of an older file: another screen as soon as one is unplugged
        }
        Event(new JsonObject { ["event"] = "pc", ["pc"] = answer.DeepClone(), ["settings"] = id == null && !(Os.Linux && settings.FirstStart) ? null : SettingsNode() });
    }
    const string PlaceKey = "launcherWindow";            // Calypso.json: the window's size and place (WinHost.Place)

    /// <summary>Stops listening to the game (the window has closed).</summary>
    public void Detach()
    {
        EvilHdMaker.Changed -= OnEvilMake; EvilHdMaker.End();
        GameLauncher.LogLine -= OnGameLog;
        GameLauncher.Preparing -= OnPreparing;
        GameLauncher.Started -= OnGameStarted;
        GameLauncher.Exited -= OnGameExited;
        StartTrouble.Step -= OnStep; StartTrouble.Waits -= OnWaits;
        GameLauncher.BakeStarted -= OnBakeStarted;
        GameLauncher.BakeProgress -= OnBakeProgress;
        GameLauncher.BakeFinished -= OnBakeFinished;
        Updater.Changed -= OnUpdate; Updater.Go -= OnUpdateGo;
        host.CloseGuard = null;
        host.CloseAsked -= OnCloseAsked;
        StopPaint(); StopShop(); StopShow();
        files?.Dispose();
        filesTimer.Dispose();
    }

    FileSystemWatcher? WatchFiles()
    {
        try
        {
            var w = new FileSystemWatcher(Paths.Root) { NotifyFilter = NotifyFilters.FileName | NotifyFilters.LastWrite };
            w.Filters.Add(Path.GetFileName(Paths.SettingsFile));
            w.Filters.Add(Path.GetFileName(Paths.InputConfig));
            w.Filters.Add(Path.GetFileName(Paths.InputLayout));
            void Soon() { try { filesTimer.Change(150, Timeout.Infinite); } catch (ObjectDisposedException) { } }
            w.Changed += (_, _) => Soon();
            w.Created += (_, _) => Soon();
            w.Renamed += (_, _) => Soon();
            w.EnableRaisingEvents = true;
            return w;
        }
        catch (Exception e) { Log.Write("watching the settings files: " + e.Message); return null; }
    }

    /// <summary>What somebody else wrote into Calypso.json or input.cfg goes to the page (our own writes change nothing here).</summary>
    void TakeFiles()
    {
        if (GameLauncher.HasGuest) return;                  // (what a mod's program writes there does not count: ModSafe.cs puts it back)
        if (settings.Reload())
        {
            Log.Write("settings: changed in the game's PC SETTINGS");
            Event(new JsonObject { ["event"] = "settingsChanged", ["settings"] = SettingsNode() });
        }
        var had = inputShown;
        var now = Input();
        if (now != null && inputShown != had) Event(new JsonObject { ["event"] = "inputChanged", ["input"] = now });
    }

    // ---------------- messages ----------------
    /// <summary>A message from the page (WinHost.Message: on the window's thread).</summary>
    public void OnMessage(string json)
    {
        JsonNode? m;
        try
        {
            m = JsonNode.Parse(json);
            // (a page that posts JSON.stringify(...) sends a string: take the object inside)
            if (m is JsonValue sv && sv.TryGetValue<string>(out var inner)) m = JsonNode.Parse(inner);
        }
        catch { Log.Write("bad message " + Short(json)); return; }
        if (m is not JsonObject o) { Log.Write("bad message (not an object) " + Short(json)); return; }

        var id = o["id"]?.DeepClone();
        var cmd = o["cmd"] is JsonValue cv && cv.TryGetValue<string>(out var c) ? c : null;
        var args = o["args"] is JsonObject a ? (JsonObject)a.DeepClone() : new JsonObject();
        if (string.IsNullOrEmpty(cmd)) { Reply(id, false, null, "no cmd"); return; }
        string name = cmd;

        switch (name)
        {
            // the window's own: at once, on its thread (the answer first: after close there is no page to answer)
            case "window.minimize": Reply(id, true, null); host.Minimize(); return;
            case "window.close":
            {
                var why = Bool(args, "force") ? null : CloseReason();
                if (why != null)
                {
                    // the game or the bake this launcher started still runs: the page asks the player first
                    Reply(id, true, new JsonObject { ["closed"] = false, ["reason"] = why });
                    return;
                }
                Reply(id, true, new JsonObject { ["closed"] = true });
                host.Close();
                return;
            }
            case "window.dragStart": Reply(id, true, null); host.DragStart(); return;
            case "window.maximize": Reply(id, true, null); host.ToggleMaximize(); return;
            case "window.resizeStart": Reply(id, true, null); host.ResizeStart(args["edge"] is JsonValue ev && ev.TryGetValue<int>(out var edge) ? edge : 0); return;
            case "play.stop": Reply(id, true, null); playStop?.Cancel(); return;
        }

        // a start (many pictures in the mods) and a look at the mods (a big .zip) can take minutes: they come after what was
        // asked before them, and nothing waits for them
        if (name is "update.check" or "lists.add" or "play" or "mods.list" or "install.look" or "install.found" || name.StartsWith("shop.", StringComparison.Ordinal)) Enqueue(() => Task.Run(() => Answer(id, name, args)));
        else if (name is "install.pick" or "music.pick" || IsPaintDialog(name)) OnOwnThread(() => Answer(id, name, args));
        else if (IsShow(name)) OnShowThread(() => Answer(id, name, args));      // (the network: nothing waits for it)
        else Enqueue(() => Answer(id, name, args));
    }

    void Answer(JsonNode? id, string name, JsonObject args)
    {
        JsonNode? result;
        try { result = Handle(name, args); }
        catch (BridgeException e) { Reply(id, false, null, e.Message); return; }
        catch (Exception e)                    // what went wrong is for the log: the player gets the page's own words
        {
            Log.Write("cmd " + name + ": " + e);
            Reply(id, false, null);
            return;
        }
        Reply(id, true, result);
    }

    void Enqueue(Action a)
    {
        lock (chainGate)
            chain = chain.ContinueWith(_ => a(), CancellationToken.None, TaskContinuationOptions.None, TaskScheduler.Default);
    }

    JsonNode? Handle(string cmd, JsonObject args)
    {
        switch (cmd)
        {
            case "state": return State();
            case "status": return Status();
            case "pc.look": Task.Run(AskPc); return null;      // the screens may have changed while another window was in front; the answer comes as {event:'pc'}
            case "settings.get": return SettingsNode();
            case "settings.set": return SetSetting(args);
            case "settings.reset": return ResetSettings(args);
            case "songs.list": return SongList();
            case "play": return Play(Bool(args, "dryRun"), Bool(args, "careful"));
            case "play.end": return new JsonObject { ["ended"] = GameLauncher.End() };
            case "play.report": return new JsonObject { ["text"] = StartTrouble.Report() };
#if LINUX
            case "play.anew": if (GameLauncher.IsRunning) throw new BridgeException("Twisted Metal is already running. Close it first."); Wine.Forget(); return null;
#endif
            case "input.set": return SetInput(args);
            case "input.keys": return SetKeys(args);
            case "input.reset": InputConfig.ResetController(); return Input();
            case "evilhd.bake": return BakeNow();
            case "evilhd.make": EvilHdMaker.Tell(Str(args, "word") ?? ""); return EvilHdMaker.Status();      // go | pause | no
            case "mods.list": return ModsNode();
            case "mods.set":
                try { Mods.Set(Str(args, "id") ?? "", Bool(args, "on")); }
                catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("mods: " + e.Message); throw new BridgeException(NotSaved); }
                return ModsNode();
            case "lists.list": return OwnMusic.Node();
            case "lists.add": { var (item, why) = OwnMusic.Add(Str(args, "link") ?? "").GetAwaiter().GetResult(); return item == null ? throw new BridgeException(why) : OwnMusic.Node(item); }
            case "lists.name": OwnMusic.Rename(Str(args, "address") ?? "", Str(args, "name") ?? ""); return OwnMusic.Node();
            case "lists.remove": OwnMusic.Remove(Str(args, "address") ?? ""); return OwnMusic.Node();
            // the songs of a folder: which one it is; another one (null: the window was closed without a choice)
            case "music.folder": return OwnMusic.Folder(settings.OwnMusicFolder);
            case "music.pick": { var is_ = OwnMusic.Folder(settings.OwnMusicFolder); return PlayerSetup.Folder(host.Handle, "The folder with your songs", is_["there"]!.GetValue<bool>() ? (string?)is_["path"] : null) is { } f ? new JsonObject { ["path"] = f } : null; }
            case "openFolder": return OpenFolder(Str(args, "which") ?? "root");
            case "setup.start": { var why = Setup.Start(); return new JsonObject { ["started"] = why == null, ["error"] = why, ["setup"] = SetupNode() }; }
            case "setup.status": return SetupNode();
            // a player's Calypso: his disc, one button (PlayerSetup.cs, ui\install.js)
            case "install.found": return PlayerSetup.Found();
            case "install.pick": { var p = PlayerSetup.Pick(host.Handle, Str(args, "what") ?? "image"); return p == null ? null : new JsonObject { ["path"] = p }; }
            case "install.look": return PlayerSetup.Look(Str(args, "path") ?? "", Str(args, "key"));
            case "install.start": { var why = PlayerSetup.Start(Str(args, "path")); if (why != null) throw new BridgeException(why); return PlayerSetup.Status(); }
            case "install.tell": PlayerSetup.Tell(Str(args, "word") ?? ""); return PlayerSetup.Status();
            case "install.rebuild": { var why = PlayerSetup.Rebuild(); if (why != null) throw new BridgeException(why); return PlayerSetup.Status(); }      // the game's code was damaged (ui\trouble.js)
            case "install.report": return new JsonObject { ["text"] = PlayerSetup.Report() };
            case "log": Log.Write("page: " + (Str(args, "text") ?? args.ToJsonString())); return null;
            default:
                if (cmd.StartsWith("paint.", StringComparison.Ordinal)) return Paint(cmd, args);
                if (cmd.StartsWith("update.", StringComparison.Ordinal)) return Update(cmd, args);
                if (cmd.StartsWith("shop.", StringComparison.Ordinal)) return Shop(cmd, args);
                if (IsShow(cmd)) return Show(cmd, args);
                throw new ArgumentException("unknown command '" + cmd + "'");
        }
    }

    // ---------------- state ----------------
    JsonObject State()
    {
        UpdateFirst();
        var root = Try(() => Paths.Root, "root");
        var disc = Try(() => Paths.DiscRoot, "disc");
        host.UseDisc(disc);   // (game files put in while the launcher is open: served from now on)
        string build;
        lock (gate) build = settings.Build;
        // the program Play starts for the chosen build (play.bat's fallback included); while neither is built, the one
        // the player is expected to build
        var exe = Try(() => Paths.GameExeFor(build), "game exe");
        bool built = exe != null && File.Exists(exe) && (!Paths.Player || PlayerSetup.Done);
        if (!built) exe = Try(() => build == "ref" && !Paths.Player ? Paths.RefExe : Paths.RustExe, "game exe");
        var eboot = Try(() => Paths.EbootFor(build), "eboot");
        var expected = root != null ? Path.Combine(root, "game", "disc", "PS3_GAME") : null;

        var evil = new JsonObject { ["packFound"] = false, ["textures"] = 0, ["bytes"] = 0, ["waiting"] = 0, ["tool"] = false, ["esrgan"] = false };
        try
        {
            var st = GameLauncher.EvilHdStatus();
            evil = new JsonObject
            {
                ["packFound"] = st.PackFound, ["textures"] = st.PackTextures, ["bytes"] = st.PackBytes, ["waiting"] = st.Waiting,
                ["tool"] = st.ToolFound, ["esrgan"] = st.EsrganFound, ["make"] = EvilHdMaker.Status(),
            };
        }
        catch (Exception e) { Log.Write("evil hd status: " + e.Message); }

        if (!GameLauncher.HasGuest) { settings.Reload(); settings.OwnGame(); }
        settings.EvilHdOnce();
        var settingsError = settings.TakeNotice() ?? (settings.SaveError != null ? "Your settings cannot be saved. Is the Calypso folder write-protected?" : null);
        var o = new JsonObject
        {
            ["version"] = Version,
            ["root"] = root,
            ["disc"] = new JsonObject { ["found"] = disc != null, ["path"] = disc ?? expected },
            ["game"] = new JsonObject
            {
                ["built"] = built, ["path"] = exe,
                ["eboot"] = eboot != null && File.Exists(eboot), ["ebootPath"] = eboot,
            },
            ["settings"] = SettingsNode(),
            ["evilHd"] = evil,
            ["settingsError"] = settingsError,
            ["monitors"] = Monitors(),
            ["pc"] = PcNode(),
            ["songsOfAFolder"] = !Os.Linux,      // the game plays them with Windows' decoders
            ["upscalers"] = Upscalers(), ["dlss"] = Dlss(exe), ["dlss5"] = Wrapper.Node(settings.Dlss5),
            ["onlineServer"] = Paths.OnlineServer,
            ["input"] = Input(),
            ["setup"] = SetupNode(),
            ["ships"] = Ships(exe), ["licenses"] = File.Exists(Licenses),
            ["lastMatch"] = LastMatch.Node(), ["playNow"] = PlayNow, ["playMod"] = PlayMod, ["playWhat"] = Program.PlayWhat, ["modNews"] = ModProgram.Now != null || ModProgram.Words.Count > 0, ["links"] = ModLink.On,
        };
        foreach (var kv in Status()) o[kv.Key] = kv.Value?.DeepClone();
        UpdateState(o);
        return o;
    }

    /// <summary>Which of DLSS, FSR and XeSS came with this Calypso: their makers' files beside the game program (CREDITS names them then, as their licenses ask).</summary>
    static JsonArray Ships(string? exe)
    {
        var a = new JsonArray(); var at = exe != null ? Path.GetDirectoryName(exe) : null;
        if (Wrapper.Here) a.Add("dlss5");
        if (at != null) foreach (var (name, file) in new[] { ("dlss", "nvngx_dlss.dll"), ("fsr", "amd_fidelityfx_upscaler_dx12.dll"), ("xess", "libxess.dll") }) if (File.Exists(Path.Combine(at, file))) a.Add(name);
        return a;
    }
    /// <summary>Is there a switch DLSS on the page Evil HD? Where the package came with NVIDIA's file, also when it is gone by now (the page says so), and where the switch is on already. Never on Linux.</summary>
    bool Dlss(string? exe)
    {
        if (Os.Linux) return false; if (settings.Dlss) return true; if (exe == null || Path.GetDirectoryName(exe) is not { } at) return false; if (File.Exists(Path.Combine(at, "nvngx_dlss.dll"))) return true;
        try { return File.ReadAllText(Path.Combine(at, "release.json")).Contains("nvngx_dlss.dll", StringComparison.Ordinal); } catch (Exception) { return false; }      // (a developer's own build has no list)
    }

    /// <summary>What DLSS, FSR and XeSS answered on this PC when they were last chosen (the game writes it): {dlss:"yes"|"no Needs an NVIDIA GeForce RTX card.", ...}.</summary>
    static JsonObject Upscalers()
    {
        var o = new JsonObject();
        try { foreach (var l in File.ReadAllLines(Path.Combine(Paths.Root, "cache", "upscaler", "status.txt"))) { int i = l.IndexOf('='); if (i > 0 && l[..i] is "dlss" or "fsr" or "xess") o[l[..i]] = l[(i + 1)..]; } }
        catch (Exception) { }                          // (never chosen: nothing is known yet)
        return o;
    }

    JsonNode? PcNode() { lock (gate) return pc?.DeepClone(); }

    /// <summary>The mods in Root\mods: {problems:[a line for each file that is of no use], mods:[{id, name, author, version, text, files, textures, balance, on, picture}]}.</summary>
    static JsonObject ModsNode()
    {
        var arr = new JsonArray();
        foreach (var m in Mods.List())
            arr.Add(new JsonObject
            {
                ["id"] = m.Id, ["name"] = m.Name, ["author"] = m.Author, ["version"] = m.Version, ["text"] = m.Text, ["files"] = m.Files, ["textures"] = m.Textures,
                ["balance"] = m.Balance, ["on"] = m.On, ["picture"] = m.Picture != null,
            });
        var wrong = new JsonArray();
        foreach (var l in Mods.Problems) wrong.Add(l);
        return new JsonObject { ["problems"] = wrong, ["mods"] = arr };
    }

    /// <summary>The first-time setup (tools\setup.ps1): running, done, failed, and the last lines of its log.</summary>
    static JsonObject SetupNode()
    {
        if (Paths.Player) return PlayerSetup.Status();
        var (running, done, failed, tail) = Setup.Status();
        var lines = new JsonArray();
        foreach (var l in tail) lines.Add(l);
        return new JsonObject { ["running"] = running, ["done"] = done, ["failed"] = failed, ["lines"] = lines };
    }

    /// <summary>--play-mod: the page presses PLAY on a mod that brings its own program as soon as it is there. Once; 0: none.</summary>
    static int PlayMod { get { var n = Program.PlayMod; Program.PlayMod = 0; return n; } }
    /// <summary>--play: the page presses PLAY as soon as it is there. Once.</summary>
    static bool PlayNow { get { var p = Program.PlayAtOnce; Program.PlayAtOnce = false; return p; } }

    static bool endUnseen = true;        // a game may have ended without GameLauncher seeing it (a crash while Calypso was closed): KeyHelp

    /// <summary>Is a game or a bake running (this launcher's, or one started elsewhere), and how far the bake is.</summary>
    static JsonObject Status()
    {
        var (extGame, extBake) = GameLauncher.FindRunning();
        int pid = GameLauncher.IsRunning ? GameLauncher.Pid : extGame;
        if (pid != 0) endUnseen = true; else if (endUnseen) { endUnseen = false; KeyHelp.Restore(); }
        bool baking = GameLauncher.IsBaking || extBake != 0;
        JsonObject? bake = null;
        if (baking)
        {
            try
            {
                var b = GameLauncher.BakeProgressNow();
                if (b != null) bake = new JsonObject { ["phase"] = b.Phase, ["done"] = b.Done, ["total"] = b.Total };
            }
            catch (Exception e) { Log.Write("bake progress: " + e.Message); }
        }
        return new JsonObject
        {
            ["gameRunning"] = pid != 0,
            ["gamePid"] = pid,
            ["gameOurs"] = GameLauncher.IsRunning,
            ["baking"] = baking,
            ["bake"] = bake,
        };
    }

    /// <summary>The displays in the order the game counts them for PS3_MONITOR (the 'monitor' setting: 1 = the first):
    /// [{name:'2560 x 1440 · 165 Hz · main', primary, width, height, hz}].</summary>
    static JsonArray Monitors()
    {
        var arr = new JsonArray();
        try
        {
            foreach (var d in GameLauncher.Displays())
            {
                var name = d.Width > 0 ? d.Width + " \u00d7 " + d.Height : "Display";
                if (d.RefreshHz > 1) name += " \u00b7 " + d.RefreshHz + " Hz";
                if (d.Primary) name += " \u00b7 main";
                arr.Add(new JsonObject { ["name"] = name, ["primary"] = d.Primary, ["width"] = d.Width, ["height"] = d.Height, ["hz"] = d.RefreshHz });
            }
        }
        catch (Exception e) { Log.Write("displays: " + e.Message); }
        return arr;
    }

    /// <summary>The player's input.cfg (next to play.bat; PAD_CONFIG), as the Controls page shows it (InputConfig.Read).</summary>
    JsonObject? Input()
    {
        try { var o = InputConfig.Read(); inputShown = o.ToJsonString(); return o; }
        catch (Exception e) { Log.Write("input.cfg: " + e.Message); return null; }
    }

    JsonNode? SetKeys(JsonObject args)
    {
        try { InputConfig.SetKeys(args["keys"] as JsonArray); }
        catch (IOException e) { Log.Write("input.cfg: " + e.Message); throw new BridgeException(NotSaved); }
        catch (UnauthorizedAccessException e) { Log.Write("input.cfg: " + e.Message); throw new BridgeException(NotSaved); }
        return Input();
    }

    JsonNode? SetInput(JsonObject args)
    {
        var changes = new List<(string, JsonNode?)>();
        if (args["values"] is JsonObject vals)
            foreach (var kv in vals) changes.Add((kv.Key, kv.Value));
        else
        {
            var key = Str(args, "key");
            if (string.IsNullOrEmpty(key)) throw new ArgumentException("input.set needs a key");
            changes.Add((key, args["value"]));
        }
        try { InputConfig.Set(changes); }
        catch (IOException e) { Log.Write("input.cfg: " + e.Message); throw new BridgeException(NotSaved); }
        catch (UnauthorizedAccessException e) { Log.Write("input.cfg: " + e.Message); throw new BridgeException(NotSaved); }
        return Input();
    }

    // ---------------- settings ----------------
    const string NotSaved = "Your change could not be saved. Is the Calypso folder write-protected?";

    JsonNode SettingsNode()
    {
        lock (gate)
        {
            var o = new JsonObject();
            foreach (var kv in settings.ToDictionary()) o[kv.Key] = ToNode(kv.Value);
            return o;
        }
    }

    JsonNode SetSetting(JsonObject args)
    {
        var key = Str(args, "key");
        if (string.IsNullOrEmpty(key)) throw new ArgumentException("settings.set needs a key");
        var raw = args["value"]?.ToJsonString() ?? "null";
        using var doc = JsonDocument.Parse(raw);
        lock (gate)
        {
            settings.Reload();                         // (a choice the game wrote a moment ago is what this one is compared with)
            if (!settings.Set(key, doc.RootElement.Clone()))
                throw new ArgumentException("the setting '" + key + "' cannot be " + raw);
            if (!settings.AutoSave) settings.Save();   // (Settings saves on every change by itself)
            if (settings.SaveError != null)
            {
                Log.Write("settings: " + settings.SaveError);
                throw new BridgeException(NotSaved);
            }
            if (key == "dlss5" && settings.Dlss5) Wrapper.Lay();
            if (key == "monitorName") Task.Run(AskPc);   // the best preset depends on the screen
            return SettingsNode();
        }
    }

    JsonNode ResetSettings(JsonObject args)
    {
        List<string>? keys = null;
        if (args["keys"] is JsonArray arr)
        {
            keys = new List<string>();
            foreach (var k in arr) if (k is JsonValue v && v.TryGetValue<string>(out var s)) keys.Add(s);
        }
        lock (gate)
        {
            settings.Reload();
            settings.Reset(keys);
            if (!settings.AutoSave) settings.Save();
            Log.Write("settings reset: " + (keys == null ? "all" : string.Join(", ", keys)));
            if (settings.SaveError != null)
            {
                Log.Write("settings: " + settings.SaveError);
                throw new BridgeException(NotSaved);
            }
            return SettingsNode();
        }
    }

    // ---------------- songs ----------------
    JsonArray SongList()
    {
        var arr = new JsonArray();
        var disc = Try(() => Paths.DiscRoot, "disc");
        host.UseDisc(disc);
        if (disc == null) return arr;
        // the list the asset server plays from (/music/<index>.mp3), so the numbers always match
        foreach (var s in host.Assets.GetSongs())
            arr.Add(new JsonObject
            {
                ["index"] = s.Index,
                ["title"] = s.Title,
                ["artist"] = s.Artist,
                ["url"] = WinHost.DiscOrigin + "music/" + s.Index.ToString(CultureInfo.InvariantCulture) + ".mp3",
                ["score"] = s.Score,
                ["seconds"] = double.IsFinite(s.Seconds) ? s.Seconds : 0,
            });
        return arr;
    }

    // ---------------- play ----------------
    JsonNode Play(bool dryRun, bool careful)
    {
        if (!dryRun && !allowPlay) throw new BridgeException("Play is turned off in this run (--shot or CALYPSO_NO_PLAY=1).");
        if (!dryRun && Updater.Placing) throw new BridgeException("One moment: Calypso is being updated.");
        settings.Reload();
        var stop = playStop = new CancellationTokenSource();
        var r = GameLauncher.Launch(settings, dryRun, stop.Token, careful);   // (refuses by itself while a game or an Evil HD bake runs)
        Log.Write((dryRun ? "play (dry run): " : "play: ") + (r.Started ? "started, pid " + r.Pid : "not started") + (r.Error != null ? " - " + r.Error : ""));
        var env = new JsonObject();
        if (r.Env != null)
            foreach (var kv in r.Env.OrderBy(k => k.Key, StringComparer.OrdinalIgnoreCase)) env[kv.Key] = kv.Value;
        return new JsonObject { ["started"] = r.Started, ["pid"] = r.Pid, ["error"] = r.Error, ["folder"] = r.Folder, ["stopped"] = !r.Started && r.Error == null, ["notice"] = r.Notice, ["env"] = env };
    }

    JsonNode? BakeNow()
    {
        if (!allowPlay) throw new BridgeException("Making textures is turned off in this run (--shot or CALYPSO_NO_PLAY=1).");
        string? why;
        lock (gate) why = GameLauncher.BakeNow(settings);
        if (why != null) throw new BridgeException(why);
        Log.Write("Evil HD: making the waiting textures now (asked on the Evil HD page)");
        return null;
    }

    // GameLauncher's events (Started on the thread that called Launch, the others on its watcher thread): to the page
    void OnPreparing(int done, int total) => Event(new JsonObject { ["event"] = "preparing", ["done"] = done, ["total"] = total });
    void OnGameStarted(int pid) { lastPid = pid; Event(new JsonObject { ["event"] = "gameStarted", ["pid"] = pid }); }
    void OnGameExited(int code)
    {
        settings.Reload();                              // the page asks for the state after gameExited
        Event(new JsonObject { ["event"] = "gameExited", ["code"] = code, ["pid"] = lastPid, ["trouble"] = StartTrouble.Last?.DeepClone() });
        Updater.GameEnded(code); _ = Updater.Check(TimeSpan.FromMinutes(1));      // the server may have refused him just now: too old
        if (Paths.Player) LookAtFiles();               // (also before he is started once more: it looks in the background)
        if (GameLauncher.Again) { Event(new JsonObject { ["event"] = "again" }); return; }      // (his mods are different: the page starts the game once more, as if PLAY was pressed)
        host.RestoreIfMinimized(); if (GameLauncher.NextMod is { Mod: > 0 } n) Event(new JsonObject { ["event"] = "playMod", ["n"] = n.Mod, ["what"] = n.What });      // (he pressed PLAY on it in the game: the page presses it here)
    }
    void OnStep(string step) => Event(new JsonObject { ["event"] = "gameStep", ["step"] = step });
    void OnWaits(bool on) => Event(new JsonObject { ["event"] = "gameWaits", ["on"] = on });
    void OnBakeStarted(int waiting) => Event(new JsonObject { ["event"] = "bakeStarted", ["waiting"] = waiting });
    void OnBakeProgress(GameLauncher.BakeInfo b) =>
        Event(new JsonObject { ["event"] = "bakeProgress", ["phase"] = b.Phase, ["done"] = b.Done, ["total"] = b.Total });
    void OnBakeFinished(int code) => Event(new JsonObject { ["event"] = "bakeFinished", ["code"] = code });
    static void OnGameLog(string line) => Log.Write("game: " + line);

    void Event(JsonObject o) => host.Post(o.ToJsonString());

    // ---------------- closing ----------------
    /// <summary>Why the window should not just close now: 'game' (the game this launcher started runs with Evil HD on:
    /// closing skips the bake after it) or 'bake' (the bake runs). Null = close (a game without Evil HD keeps running
    /// on its own and needs nothing from the launcher).</summary>
    static string? CloseReason() => PlayerSetup.Running ? "setup" : GameLauncher.BakeFollows ? "game" : GameLauncher.IsBaking ? "bake" : null;

    void OnCloseAsked(string reason) => Event(new JsonObject { ["event"] = "closeAsked", ["reason"] = reason });

    // ---------------- folders ----------------
    /// <summary>The licenses of everything in the package that others made, in one file (tools/make_release.py). CREDITS opens it.</summary>
    static string Licenses => Path.Combine(Paths.Root, "licenses", "ALL LICENSES.txt");
    JsonNode OpenFolder(string which)
    {
        var dir = which switch
        {
            "saves" => Paths.SavesDir,                        // play.bat: PS3_GAMEDATA_ROOT
            "logs" => Path.Combine(Paths.Root, Paths.Player ? "logs" : "runs"),       // launcher.log, and play\out.txt + err.txt of the game
            "playlogs" => Paths.RunDir,
            "root" => Paths.Root,
            "mods" => Mods.Dir,
            "evilhd" => Path.GetDirectoryName(Paths.EvilHdPack) ?? Paths.Root,
            "licenses" => Path.Combine(Paths.Root, "licenses"),
            "wrapper" => Wrapper.Dir,                         // the player's nvngx_dlssnr.dll goes there
            _ => throw new ArgumentException("unknown folder '" + which + "'"),
        };
#if LINUX
        if (which != "licenses" || !File.Exists(Licenses)) Directory.CreateDirectory(dir); else dir = Licenses;
        Desk.Open(dir); return new JsonObject { ["path"] = dir };
#else
        if (which == "licenses" && File.Exists(Licenses)) { using (Process.Start(new ProcessStartInfo("notepad.exe") { UseShellExecute = false, ArgumentList = { Licenses } })) { } return new JsonObject { ["path"] = Licenses }; }      // the one file with all of them
        Directory.CreateDirectory(dir); if (which == "wrapper") Wrapper.Lay();
        var psi = new ProcessStartInfo("explorer.exe") { UseShellExecute = false };
        psi.ArgumentList.Add(dir);
        using (Process.Start(psi)) { }
        return new JsonObject { ["path"] = dir };
#endif
    }

    // ---------------- helpers ----------------
    void Reply(JsonNode? id, bool ok, JsonNode? result, string? error = null)
    {
        var o = new JsonObject { ["id"] = id, ["ok"] = ok };
        if (ok) o["result"] = result;
        else o["error"] = error ?? "That did not work. Try again.";
        host.Post(o.ToJsonString());
    }

    static string? Str(JsonObject a, string key) => a[key] is JsonValue v && v.TryGetValue<string>(out var s) ? s : null;
    static bool Bool(JsonObject a, string key) => a[key] is JsonValue v && v.TryGetValue<bool>(out var b) && b;
    static string Short(string s) => s.Length > 200 ? s[..200] + "..." : s;

    static string? Try(Func<string?> f, string what)
    {
        try { return f(); }
        catch (Exception e) { Log.Write(what + ": " + e.Message); return null; }
    }

    /// <summary>A settings value as JSON (the settings keep plain values; anything else goes through the serializer).</summary>
    static JsonNode? ToNode(object? v) => v switch
    {
        null => null,
        JsonNode n => n.DeepClone(),
        JsonElement e => e.ValueKind == JsonValueKind.Undefined ? null : JsonNode.Parse(e.GetRawText()),
        string s => JsonValue.Create(s),
        bool b => JsonValue.Create(b),
        int i => JsonValue.Create(i),
        long l => JsonValue.Create(l),
        double d => double.IsFinite(d) ? JsonValue.Create(d) : null,
        float f => float.IsFinite(f) ? JsonValue.Create((double)f) : null,
        decimal m => JsonValue.Create(m),
        Enum en => JsonValue.Create(en.ToString()),
        _ => JsonSerializer.SerializeToNode(v, v.GetType()),
    };

    sealed class BridgeException(string message) : Exception(message);
}
