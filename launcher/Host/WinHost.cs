// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Collections.Concurrent;
using System.Runtime.InteropServices;
using System.Text.Json;
using Microsoft.Web.WebView2.Core;

namespace Calypso.Host;

/// <summary>The launcher's window: a plain Win32 window with no frame of its own (the page
/// draws the top bar and the window buttons; the bridge's window.dragStart moves it, see <see cref="DragStart"/>), WebView2
/// filling it.
///   https://ui.calypso/   the page: launcher\ui next to Calypso.exe (SetVirtualHostNameToFolderMapping)
///   https://disc.calypso/ the player's own game files, answered by <see cref="AssetServer"/> (WebResourceRequested, off the
///                         window's thread, with HTTP ranges so the music player can seek)
/// The page is drawn for <see cref="DesignWidth"/> x <see cref="DesignHeight"/> (the Design A mockups' size) and zoomed to the
/// window at any size and DPI. Pulled at its edges the window keeps that 16:10 shape; maximized or snapped it takes the shape
/// it gets, and the page's backdrop fills what is left (app.js: fit).
/// --shot: the window opens without taking the focus, sound muted, visits the hash routes and saves a PNG of each.</summary>
public sealed class WinHost
{
    public const string UiHost = "ui.calypso";
    public const string DiscHost = "disc.calypso";
    public const string UiOrigin = "https://" + UiHost + "/";
    public const string DiscOrigin = "https://" + DiscHost + "/";
    public const int DesignWidth = 1600, DesignHeight = 1000;
    const string ClassName = "CalypsoLauncher";
    const string Title = "Calypso";

    /// <summary>A message from the page (its JSON, as WebMessageAsJson gives it), on the window's thread.</summary>
    public event Action<string>? Message;

    /// <summary>Asked when the window is told to close from outside the page (Alt+F4, the taskbar's Close): a reason
    /// keeps it open (and <see cref="CloseAsked"/> tells the page, which asks the player); null lets it close. Not asked
    /// for <see cref="Close"/>. Window's thread.</summary>
    public Func<string?>? CloseGuard { get; set; }
    /// <summary>Right after an update: nothing of the page as the browser remembers it.</summary>
    public bool FreshPage { get; init; }

    /// <summary>A close from outside was held back (the guard's reason). Window's thread.</summary>
    public event Action<string>? CloseAsked;

    readonly object assetGate = new();
    AssetServer assets;
    string? assetDisc;
    readonly string uiDir, dataDir;
    readonly bool devTools;
    readonly string? shotDir;
    IntPtr hwnd;
    WndProc? proc;   // kept alive: the window calls it
    CoreWebView2Environment? env;
    CoreWebView2Controller? ctl;
    CoreWebView2? web;
    readonly ConcurrentQueue<Action> queue = new();
    bool shotStarted, closing, closeForced;
    int exitCode;
    uint windowThread;
    long lastHeldClose = long.MinValue / 2;   // when a close from outside was last held back (Environment.TickCount64)
    bool maximized;

    /// <summary>Where the player left the window: "x,y,width,height" in pixels, ",max" behind it when it was maximized. Null: the
    /// first start.</summary>
    public string? Place { get; set; }

    /// <summary>The player moved, sized or maximized the window: the new <see cref="Place"/>. Window's thread.</summary>
    public event Action<string>? Placed;

    /// <param name="discRoot">the player's PS3_GAME folder (Paths.DiscRoot; null while missing): https://disc.calypso/*</param>
    /// <param name="uiDir">the folder with index.html (mapped to https://ui.calypso/)</param>
    /// <param name="dataDir">WebView2's user data folder (%LOCALAPPDATA%\Calypso\WebView2)</param>
    /// <param name="devTools">F12, the context menu and the browser's own keys (reload etc.)</param>
    /// <param name="shotDir">--shot: save the pages as PNG files here, then close</param>
    public WinHost(string? discRoot, string uiDir, string dataDir, bool devTools, string? shotDir)
    {
        this.uiDir = uiDir; this.dataDir = dataDir; this.devTools = devTools; this.shotDir = shotDir;
        assets = MakeAssets(discRoot);
        assetDisc = discRoot;
    }

    /// <summary>What https://disc.calypso/ serves.</summary>
    public AssetServer Assets { get { lock (assetGate) return assets; } }

    /// <summary>Serve this disc from now on (the bridge calls it with Paths.DiscRoot on every 'state'): a player who puts
    /// the game files in while the first-run page is open gets the art and music without starting Calypso again. Any
    /// thread; nothing happens when it is the same folder.</summary>
    public void UseDisc(string? discRoot)
    {
        lock (assetGate)
        {
            if (string.Equals(discRoot, assetDisc, StringComparison.OrdinalIgnoreCase)) return;
            Log.Write("game files " + (discRoot ?? "gone") + (assetDisc == null ? " (found)" : " (were " + assetDisc + ")"));
            assets = MakeAssets(discRoot);
            assetDisc = discRoot;
        }
    }

    static AssetServer MakeAssets(string? discRoot)
    {
        AssetServer a;
        try { a = new AssetServer(discRoot); }
        catch (Exception e) { Log.Write("asset server (" + discRoot + "): " + e); a = new AssetServer(null); }
        try
        {
            a.ErrorLog = s => Log.Write("disc: " + s);
            if (discRoot != null) _ = a.PrewarmAsync();   // the backdrop, logo and plates decoded while the window opens
        }
        catch (Exception e) { Log.Write("asset prewarm: " + e.Message); }
        return a;
    }

    /// <summary>The installed WebView2 runtime's version, or null when there is none (Windows 11 always has it; Windows 10
    /// nearly always, through Edge).</summary>
    public static string? RuntimeVersion()
    {
        try { return CoreWebView2Environment.GetAvailableBrowserVersionString(); } catch { return null; }
    }

    /// <summary>A launcher window already open (another Calypso.exe)? Brings it to the front. False when there is none.</summary>
    public static bool ActivateExisting()
    {
        var h = FindWindow(ClassName, null);
        if (h == IntPtr.Zero) return false;
        if (IsIconic(h)) ShowWindow(h, 9);
        SetForegroundWindow(h);
        return true;
    }

    /// <summary>A native error box (for before the window exists).</summary>
    public static void ShowError(string text) => MessageBox(IntPtr.Zero, text, Title, 0x10);

    /// <summary>The same with one more button, which opens a web page.</summary>
    public static void ShowError(string text, string button, string url)
    {
        const int open = 100;
        var p = Marshal.AllocHGlobal(Marshal.SizeOf<TASKDIALOG_BUTTON>());
        Marshal.StructureToPtr(new TASKDIALOG_BUTTON { id = open, text = button }, p, false);
        var c = new TASKDIALOGCONFIG
        {
            cbSize = Marshal.SizeOf<TASKDIALOGCONFIG>(), dwFlags = 0x8 /* Esc closes it */, dwCommonButtons = 0x20 /* Close */, pszWindowTitle = Title,
            hMainIcon = 0xFFFE /* the error sign */, pszContent = text, cButtons = 1, pButtons = p, nDefaultButton = open,
        };
        if (TaskDialogIndirect(ref c, out var pressed, IntPtr.Zero, IntPtr.Zero) == 0 && pressed == open) OpenUrl(url);
        Marshal.DestroyStructure<TASKDIALOG_BUTTON>(p);
        Marshal.FreeHGlobal(p);
    }

    /// <summary>Opens the window on the page and returns when it closes, with the exit code (0 fine; --shot: 1 a picture
    /// failed, 2 the page did not load or timed out; 3 WebView2 failed).</summary>
    public int Run()
    {
        SetProcessDpiAwarenessContext(new IntPtr(-4));   // per monitor v2 (the manifest says so too)
        var hinst = GetModuleHandle(null);
        proc = WindowProc;
        // the exe's own icon (calypso.ico: the compiler stores it as resource 32512), at the system's big and small sizes
        var bigIcon = LoadImage(hinst, new IntPtr(32512), 1, GetSystemMetrics(11), GetSystemMetrics(12), 0);
        var smallIcon = LoadImage(hinst, new IntPtr(32512), 1, GetSystemMetrics(49), GetSystemMetrics(50), 0);
        if (bigIcon == IntPtr.Zero) bigIcon = LoadIcon(IntPtr.Zero, new IntPtr(32512));
        if (smallIcon == IntPtr.Zero) smallIcon = bigIcon;
        var wc = new WNDCLASSEX
        {
            cbSize = Marshal.SizeOf<WNDCLASSEX>(), style = 0x0003, lpfnWndProc = proc, hInstance = hinst,
            hCursor = LoadCursor(IntPtr.Zero, 32512), hbrBackground = CreateSolidBrush(0x0008090b), lpszClassName = ClassName,
            hIcon = bigIcon, hIconSm = smallIcon,
        };
        if (RegisterClassEx(ref wc) == 0)
        {
            Log.Write("RegisterClassEx failed: " + Marshal.GetLastWin32Error());
            return 3;
        }

        var (first, startMaximized) = FirstPlace();
        int x = first.left, y = first.top, w = first.right - x, h = first.bottom - y;
        const uint style = 0x00C00000 | 0x00080000 | 0x00020000 | 0x00010000 | 0x00040000;   // caption, system menu, minimize, maximize, sizing border
        uint exStyle = 0;
        if (shotDir != null && Environment.GetEnvironmentVariable("CALYPSO_SHOT_VISIBLE") != "1")
        {
            // --shot: drawn off the screen, no taskbar button, never activated, so a run (an agent's, a test's) does not
            // pop up over whatever the player has in front (CALYPSO_SHOT_VISIBLE=1: centred like a normal start)
            exStyle = 0x00000080 /* WS_EX_TOOLWINDOW */ | 0x08000000 /* WS_EX_NOACTIVATE */;
            x = GetSystemMetrics(76) /* SM_XVIRTUALSCREEN */ - w - 400;
            y = GetSystemMetrics(77) /* SM_YVIRTUALSCREEN */;
        }
        hwnd = CreateWindowEx(exStyle, ClassName, Title, style, x, y, w, h, IntPtr.Zero, IntPtr.Zero, hinst, IntPtr.Zero);
        if (hwnd == IntPtr.Zero)
        {
            Log.Write("CreateWindowEx failed: " + Marshal.GetLastWin32Error());
            return 3;
        }
        var m = new MARGINS { cyBottomHeight = 1 };
        DwmExtendFrameIntoClientArea(hwnd, ref m);          // keeps Windows' own shadow and rounded corners
        int dark = 1; DwmSetWindowAttribute(hwnd, 20, ref dark, 4);
        SetWindowPos(hwnd, IntPtr.Zero, 0, 0, 0, 0, 0x0027);  // frame changed: our WM_NCCALCSIZE takes effect

        windowThread = GetCurrentThreadId();
        SynchronizationContext.SetSynchronizationContext(new Ctx(this));
        if (Trace) Log.Write("window thread " + windowThread);
        _ = StartWebView();
        ShowWindow(hwnd, shotDir != null ? 4 /* SW_SHOWNOACTIVATE: an agent's run takes nobody's focus */ : startMaximized ? 3 : 5);
        UpdateWindow(hwnd);
        if (shotDir != null) _ = Watchdog();

        while (GetMessage(out var msg, IntPtr.Zero, 0, 0) > 0)
        {
            TranslateMessage(ref msg);
            DispatchMessage(ref msg);
        }
        try { ctl?.Close(); } catch { }
        Log.Write("window closed (exit code " + exitCode + ")");
        return exitCode;
    }

    async Task StartWebView()
    {
        try
        {
            Directory.CreateDirectory(dataDir);
            // (--shot: the window may sit behind others, unfocused: keep it drawing and its timers running at full speed, so
            // every picture shows the page as it is now)
            var browserArgs = "--autoplay-policy=no-user-gesture-required " + (shotDir == null
                ? "--disable-features=msSmartScreenProtection"
                : "--disable-features=msSmartScreenProtection,CalculateNativeWinOcclusion --disable-background-timer-throttling --disable-renderer-backgrounding --disable-backgrounding-occluded-windows");
            var opt = new CoreWebView2EnvironmentOptions(browserArgs);
            env = await CoreWebView2Environment.CreateAsync(null, dataDir, opt);
            ctl = await env.CreateCoreWebView2ControllerAsync(hwnd);
            ctl.DefaultBackgroundColor = System.Drawing.Color.FromArgb(255, 11, 9, 8);   // #0b0908, the page's own background
            web = ctl.CoreWebView2;
            var s = web.Settings;
            s.AreDevToolsEnabled = devTools;
            s.AreDefaultContextMenusEnabled = devTools;
            s.AreBrowserAcceleratorKeysEnabled = devTools;
            s.IsZoomControlEnabled = false;
            s.IsStatusBarEnabled = false;
            s.IsPinchZoomEnabled = false;
            s.IsSwipeNavigationEnabled = false;
            s.IsPasswordAutosaveEnabled = false;
            s.IsGeneralAutofillEnabled = false;
            // No CSS app-region: with it on, WebView2 recomputes the page's drag region on this thread without pause (measured
            // 2026-12-21: 60-70 % of a core for as long as the window is open, which also delayed every await here by seconds).
            // The page sends window.dragStart on a press in an empty part of its top bar instead (DragStart below).
            s.IsNonClientRegionSupportEnabled = false;
            web.SetVirtualHostNameToFolderMapping(UiHost, uiDir, CoreWebView2HostResourceAccessKind.Deny);
            if (FreshPage) try { await web.Profile.ClearBrowsingDataAsync(CoreWebView2BrowsingDataKinds.DiskCache); } catch (Exception e) { Log.Write("page cache: " + e.Message); }
            web.AddWebResourceRequestedFilter(DiscOrigin + "*", CoreWebView2WebResourceContext.All);
            web.WebResourceRequested += OnRequest;
            web.WebMessageReceived += OnMessage;
            // The fonts of this PC for the Paint Shop's texts: our own page may read their names without a question. Allowed
            // beforehand, too: without a click just before (a controller's button is none) the browser refuses before it asks.
            web.PermissionRequested += (_, e) => { if (e.PermissionKind == CoreWebView2PermissionKind.LocalFonts && IsOurs(e.Uri)) e.State = CoreWebView2PermissionState.Allow; };
            _ = web.Profile.SetPermissionStateAsync(CoreWebView2PermissionKind.LocalFonts, UiOrigin, CoreWebView2PermissionState.Allow);
            web.NewWindowRequested += (_, e) => { e.Handled = true; OpenUrl(e.Uri); };
            web.NavigationStarting += (_, e) =>
            {
                // Only our own page lives in this window; a link elsewhere opens in the player's browser.
                if (!IsOurs(e.Uri)) { e.Cancel = true; OpenUrl(e.Uri); }
            };
            web.FrameNavigationStarting += (_, e) => { if (!IsOurs(e.Uri)) e.Cancel = true; };
            web.NavigationCompleted += OnNavigated;
            // An error in the page's script (also one that keeps app.js from loading at all) goes to the launcher's log.
            web.GetDevToolsProtocolEventReceiver("Runtime.exceptionThrown").DevToolsProtocolEventReceived +=
                (_, e) => { var t = e.ParameterObjectAsJson; Log.Write("PAGE SCRIPT ERROR: " + (t.Length > 900 ? t[..900] : t)); };
            _ = web.CallDevToolsProtocolMethodAsync("Runtime.enable", "{}");
            web.ProcessFailed += OnProcessFailed;
            ctl.RasterizationScaleChanged += (_, _) => Resize();
            if (shotDir != null) web.IsMuted = true;   // the page starts a song on open: not during an agent's run
            ctl.IsVisible = !IsIconic(hwnd);
            Resize();
            var start = shotDir != null ? "#" + ShotRoutes()[0]
                      : Environment.GetEnvironmentVariable("CALYPSO_START") is { Length: > 1 } st && st[0] == '#' ? st : "";
            web.Navigate(UiOrigin + "index.html" + start);
            ctl.MoveFocus(CoreWebView2MoveFocusReason.Programmatic);
            Log.Write("webview " + env.BrowserVersionString + ", page " + uiDir + ", data " + dataDir);
        }
        catch (Exception e)
        {
            Log.Write("webview: " + e);
            if (shotDir == null)
                MessageBox(hwnd, "Calypso could not open its window. Start it again. If that does not help, restart your PC.", Title, 0x10);
            else Console.Error.WriteLine("webview failed: " + e.Message);
            exitCode = 3;
            Close();
        }
    }

    /// <summary>CALYPSO_TRACE=1: every disc request and slow window-thread work goes to launcher.log.</summary>
    static readonly bool Trace = Environment.GetEnvironmentVariable("CALYPSO_TRACE") == "1";

    static bool IsOurs(string uri) => uri.StartsWith(UiOrigin, StringComparison.OrdinalIgnoreCase);

    void OnNavigated(object? sender, CoreWebView2NavigationCompletedEventArgs e)
    {
        Resize();   // (the zoom again: a new document may start at the default)
        if (!e.IsSuccess) Log.Write("page load failed: " + e.WebErrorStatus);
        TellMaximized();
        if (shotDir == null || shotStarted) return;
        shotStarted = true;
        if (!e.IsSuccess) { exitCode = 2; Close(); return; }
        _ = Shot();
    }

    void OnProcessFailed(object? sender, CoreWebView2ProcessFailedEventArgs e)
    {
        Log.Write("webview process failed: " + e.ProcessFailedKind);
        try
        {
            if (e.ProcessFailedKind == CoreWebView2ProcessFailedKind.BrowserProcessExited) { exitCode = 3; Close(); }
            else if (e.ProcessFailedKind is CoreWebView2ProcessFailedKind.RenderProcessExited or CoreWebView2ProcessFailedKind.RenderProcessUnresponsive)
                web?.Reload();
        }
        catch (Exception x) { Log.Write("after process failure: " + x.Message); }
    }

    // ---------------- https://disc.calypso/ : the player's game files ----------------
    void OnRequest(object? sender, CoreWebView2WebResourceRequestedEventArgs e)
    {
        var uriText = e.Request.Uri;
        if (!uriText.StartsWith(DiscOrigin, StringComparison.OrdinalIgnoreCase)) return;
        string? range = null;
        try { if (e.Request.Headers.Contains("Range")) range = e.Request.Headers.GetHeader("Range"); } catch { }
        var head = string.Equals(e.Request.Method, "HEAD", StringComparison.OrdinalIgnoreCase);
        var deferral = e.GetDeferral();
        var server = Assets;
        // Decoding a texture or pulling the MP3 out of a song takes a moment: off the window's thread (AssetServer is
        // thread-safe), then the answer on it.
        Task.Run(() =>
        {
            byte[]? body = null; var mime = "application/octet-stream";
            try
            {
                var uri = new Uri(uriText);
                // /evilhd/*: the before/after pair from the player's own Evil HD pack (made on this PC); the rest: the disc
                if (uri.AbsolutePath.StartsWith("/evilhd/", StringComparison.OrdinalIgnoreCase))
                {
                    if (EvilHdPreview.TryServe(uri.AbsolutePath, out var png)) { body = png; mime = "image/png"; }
                }
                else if (uri.AbsolutePath.StartsWith("/mods/", StringComparison.OrdinalIgnoreCase))      // a mod's preview picture
                {
                    if (Mods.TryPicture(Uri.UnescapeDataString(uri.AbsolutePath[6..]), out var pic, out var pm)) { body = pic; mime = pm; }
                }
                else if (server.TryServe(uri, out var b, out var mt)) { body = b; mime = mt; }
            }
            catch (Exception x) { Log.Write("asset " + uriText + ": " + x.Message); body = null; }
            if (Trace) Log.Write("disc " + (head ? "HEAD " : "GET ") + uriText + (range != null ? " [" + range + "]" : "") + " -> " + (body?.Length ?? -1));
            Invoke(() =>
            {
                try { e.Response = Respond(body, mime, range, head); }
                catch (Exception x) { Log.Write("asset response " + uriText + ": " + x.Message); }
                finally { deferral.Complete(); }
            });
        });
    }

    CoreWebView2WebResourceResponse Respond(byte[]? body, string mime, string? range, bool head)
    {
        // the page (https://ui.calypso) may also fetch() these (songs.json), which is cross-origin: allow exactly that origin
        const string common = "Access-Control-Allow-Origin: https://" + UiHost + "\r\nCache-Control: no-store";
        if (body == null) return env!.CreateWebResourceResponse(null, 404, "Not Found", common);
        long len = body.Length, start = 0, end = len - 1;
        int status = 200; var reason = "OK";
        var headers = "Content-Type: " + mime + "\r\nAccept-Ranges: bytes\r\n" + common;
        if (range != null)
        {
            if (!TryRange(range, len, out start, out end))
                return env!.CreateWebResourceResponse(null, 416, "Range Not Satisfiable", "Content-Range: bytes */" + len + "\r\n" + common);
            status = 206; reason = "Partial Content";
            headers += "\r\nContent-Range: bytes " + start + "-" + end + "/" + len;
        }
        var count = (int)(end - start + 1);
        headers += "\r\nContent-Length: " + count;
        var stream = head ? null : new MemoryStream(body, (int)start, count, false);
        return env!.CreateWebResourceResponse(stream, status, reason, headers);
    }

    /// <summary>"bytes=a-b", "bytes=a-" or "bytes=-n" (the first range only). False = not satisfiable.</summary>
    static bool TryRange(string h, long len, out long start, out long end)
    {
        start = 0; end = len - 1;
        if (!h.StartsWith("bytes=", StringComparison.OrdinalIgnoreCase)) return false;
        var spec = h[6..].Split(',')[0].Trim();
        var dash = spec.IndexOf('-');
        if (dash < 0) return false;
        var a = spec[..dash].Trim(); var b = spec[(dash + 1)..].Trim();
        if (a.Length == 0)
        {
            if (!long.TryParse(b, out var suffix) || suffix <= 0) return false;
            start = Math.Max(0, len - suffix);
        }
        else
        {
            if (!long.TryParse(a, out start) || start < 0) return false;
            if (b.Length > 0)
            {
                if (!long.TryParse(b, out var e) || e < start) return false;
                end = Math.Min(e, len - 1);
            }
        }
        return start < len && start <= end;
    }

    // ---------------- the page's messages ----------------
    void OnMessage(object? sender, CoreWebView2WebMessageReceivedEventArgs e)
    {
        // only the launcher's own page speaks to the launcher
        if (!IsOurs(e.Source)) { Log.Write("message from " + e.Source + " left out"); return; }
        string json;
        try { json = e.WebMessageAsJson; } catch (Exception x) { Log.Write("message: " + x.Message); return; }
        if (Trace) Log.Write("page: " + (json.Length > 160 ? json[..160] + "..." : json));
        try { Message?.Invoke(json); } catch (Exception x) { Log.Write("message handler: " + x); }
    }

    /// <summary>Sends one JSON message to the page (chrome.webview 'message' event, e.data = the object). Any thread.</summary>
    public void Post(string json) => Invoke(() =>
    {
        try { web?.PostWebMessageAsJson(json); } catch (Exception e) { Log.Write("post: " + e.Message); }
    });

    /// <summary>The window, for a window of Windows that opens in front of it.</summary>
    public IntPtr Handle => hwnd;
    /// <summary>A --shot run: nothing may appear on the screen.</summary>
    public bool Silent => shotDir != null;

    // ---------------- memory both sides see ----------------
    /// <summary>For what is too large for a message (a finished paint is 56 MB; as text it would take many times as long): memory the page fills and the launcher reads, without a copy in between.</summary>
    public sealed class SharedMemory(WinHost host, CoreWebView2SharedBuffer buffer) : IDisposable
    {
        readonly IntPtr at = buffer.Buffer;
        public long Size { get; } = (long)buffer.Size;
        /// <summary>A copy of a piece. Any thread.</summary>
        public byte[] Read(long from, int length)
        {
            if (from < 0 || length < 0 || from + length > Size) throw new ArgumentOutOfRangeException(nameof(from));
            var b = GC.AllocateUninitializedArray<byte>(length);
            Marshal.Copy(new IntPtr(at.ToInt64() + from), b, 0, length);
            return b;
        }
        public void Dispose() => host.Invoke(buffer.Dispose);      // (WebView2's objects belong to the window's thread)
    }

    readonly ConcurrentDictionary<long, SharedMemory> shared = new();      // whoever takes one out gives it back
    long lastShared;

    /// <summary>Makes memory of this size and sends it to the page (event sharedbufferreceived, {"buffer": n}). Returns n. One that nobody takes goes after a minute. Not on the window's thread.</summary>
    public long Share(long bytes)
    {
        var done = new TaskCompletionSource<long>(TaskCreationOptions.RunContinuationsAsynchronously);
        Invoke(() =>
        {
            try
            {
                if (shared.Count >= 4) throw new PaintException("The Paint Shop is still busy. Try again in a moment.");
                var b = env!.CreateSharedBuffer((ulong)bytes); var n = ++lastShared;
                shared[n] = new SharedMemory(this, b);
                web!.PostSharedBufferToScript(b, CoreWebView2SharedBufferAccess.ReadWrite, "{\"buffer\":" + n + "}");
                _ = Task.Delay(60_000).ContinueWith(_ => TakeShared(n)?.Dispose());
                done.SetResult(n);
            }
            catch (Exception e) { done.SetException(e); }
        });
        return done.Task.GetAwaiter().GetResult();
    }

    /// <summary>The memory with this number, to be disposed by the caller; null: there is none (any more). Any thread.</summary>
    public SharedMemory? TakeShared(long n) => shared.TryRemove(n, out var m) ? m : null;

    /// <summary>Runs an action on the window's thread. Any thread.</summary>
    public void Invoke(Action a)
    {
        queue.Enqueue(a);
        if (hwnd != IntPtr.Zero) PostMessage(hwnd, WM_RUN, IntPtr.Zero, IntPtr.Zero);
    }

    public void Minimize() => Invoke(() => ShowWindow(hwnd, 6));
    /// <summary>Closes the window (not asking <see cref="CloseGuard"/>: the caller has decided).</summary>
    public void Close() => Invoke(() => { closing = true; closeForced = true; PostMessage(hwnd, 0x0010, IntPtr.Zero, IntPtr.Zero); });
    public void Activate() => Invoke(() => { if (IsIconic(hwnd)) ShowWindow(hwnd, 9); SetForegroundWindow(hwnd); });
    /// <summary>Back from the taskbar if minimized (when the game closes); otherwise leaves the window as it is.</summary>
    public void RestoreIfMinimized() => Invoke(() => { if (IsIconic(hwnd)) { ShowWindow(hwnd, 9); SetForegroundWindow(hwnd); } });

    public void ToggleMaximize() => Invoke(() => ShowWindow(hwnd, IsZoomed(hwnd) ? 9 : 3));

    /// <summary>Moves the window with the mouse, as a press on a title bar would (for a page that sends window.dragStart on
    /// mousedown; CSS app-region is not used, see StartWebView). Nothing happens when the button is already up again.</summary>
    public void DragStart() => PressFrame(2 /* HTCAPTION */);

    /// <summary>Sizes the window with the mouse, as a press on that edge of a frame would. The page covers the whole window, so
    /// its own strips along the edges ask for it (window.resizeStart).</summary>
    /// <param name="edge">HTLEFT 10, HTRIGHT 11, HTTOP 12, HTTOPLEFT 13, HTTOPRIGHT 14, HTBOTTOM 15, HTBOTTOMLEFT 16, HTBOTTOMRIGHT 17</param>
    public void ResizeStart(int edge) { if (edge is >= 10 and <= 17) PressFrame(edge); }

    void PressFrame(int part) => Invoke(() =>
    {
        // GetAsyncKeyState reads the physical button: with the buttons swapped (left-handed mouse) the primary one is
        // VK_RBUTTON
        int primary = GetSystemMetrics(23 /* SM_SWAPBUTTON */) != 0 ? 0x02 : 0x01;
        if ((GetAsyncKeyState(primary) & 0x8000) == 0) return;
        GetCursorPos(out var p);
        ReleaseCapture();
        SendMessage(hwnd, 0x00A1 /* WM_NCLBUTTONDOWN */, new IntPtr(part), new IntPtr((p.y << 16) | (p.x & 0xFFFF)));
    });

    void Resize()
    {
        if (ctl == null || hwnd == IntPtr.Zero) return;
        GetClientRect(hwnd, out var r);
        int cw = r.right - r.left, ch = r.bottom - r.top;
        if (cw <= 0 || ch <= 0) return;   // minimized
        try
        {
            ctl.Bounds = new System.Drawing.Rectangle(0, 0, cw, ch);
            // the page's viewport is 1600 x 1000 CSS pixels (more on one side in another shape) whatever the window's size and
            // the monitor's scale
            var scale = ctl.RasterizationScale > 0 ? ctl.RasterizationScale : 1.0;
            var z = Math.Clamp(Math.Min(cw / (scale * DesignWidth), ch / (scale * DesignHeight)), 0.25, 4.0);
            if (Math.Abs(ctl.ZoomFactor - z) > 0.0005) ctl.ZoomFactor = z;
        }
        catch (Exception e) { Log.Write("resize: " + e.Message); }
    }

    // ---------------- size and place ----------------
    /// <summary>The smallest window: 1067 x 667 at 100 %, where the smallest letters can still be read.</summary>
    const double SmallestScale = 2.0 / 3;

    /// <summary>CALYPSO_SCREEN=1366x728@96: the free part of the screen and its DPI for a test, instead of the real ones.</summary>
    static readonly (RECT work, double scale)? testScreen = TestScreen();
    static (RECT, double)? TestScreen()
    {
        var p = (Environment.GetEnvironmentVariable("CALYPSO_SCREEN") ?? "").Split('x', '@');
        return p.Length == 3 && int.TryParse(p[0], out var w) && int.TryParse(p[1], out var h) && int.TryParse(p[2], out var dpi)
            ? (new RECT { right = w, bottom = h }, dpi / 96.0) : null;
    }

    /// <summary>The free part of a screen (without the taskbar) and Windows' scale there (1 = 100 %).</summary>
    static (RECT work, double scale) ScreenOf(IntPtr monitor)
    {
        if (testScreen is { } t) return t;
        var mi = new MONITORINFO { cbSize = Marshal.SizeOf<MONITORINFO>() };
        GetMonitorInfo(monitor, ref mi);
        return (mi.rcWork, GetDpiForMonitor(monitor, 0, out var dpi, out _) == 0 ? dpi / 96.0 : 1);
    }

    /// <summary>The biggest the page can be on a screen (1 = 1600 x 1000 pixels).</summary>
    static double Fit(RECT work) => Math.Min((work.right - work.left) / (double)DesignWidth, (work.bottom - work.top) / (double)DesignHeight);
    static double Smallest((RECT work, double scale) s) => Math.Min(SmallestScale * s.scale, Fit(s.work));
    static (int w, int h) SizeAt(double k) => ((int)(DesignWidth * k + .01), (int)(DesignHeight * k + .01));

    /// <summary>In the page's shape (by its width), no bigger than the free part of its screen, and nowhere outside it.</summary>
    static RECT Inside(RECT r, (RECT work, double scale) s)
    {
        var (w, h) = SizeAt(Math.Clamp((r.right - r.left) / (double)DesignWidth, Smallest(s), Fit(s.work)));
        int x = Math.Clamp(r.left, s.work.left, s.work.right - w), y = Math.Clamp(r.top, s.work.top, s.work.bottom - h);
        return new RECT { left = x, top = y, right = x + w, bottom = y + h };
    }

    /// <summary>Where the window opens: where the player left it, if that screen is still there; else in the middle of the main
    /// one, 1600 x 1000 at Windows' scale, on a big screen at least three quarters of what fits.</summary>
    (RECT place, bool maximized) FirstPlace()
    {
        if (shotDir != null)
        {
            // 1600 x 1000 pixels, so the pictures match the mockups pixel for pixel; CALYPSO_SHOT_SIZE=1067x667: another size
            var size = (Environment.GetEnvironmentVariable("CALYPSO_SHOT_SIZE") ?? "").Split('x');
            return size.Length == 2 && int.TryParse(size[0], out var sw) && int.TryParse(size[1], out var sh)
                ? (new RECT { right = sw, bottom = sh }, false) : (new RECT { right = DesignWidth, bottom = DesignHeight }, false);
        }
        var p = (Place ?? "").Split(',');
        if (p.Length >= 4 && int.TryParse(p[0], out var x) && int.TryParse(p[1], out var y) && int.TryParse(p[2], out var w) && int.TryParse(p[3], out var h) && w > 0 && h > 0)
        {
            var was = new RECT { left = x, top = y, right = x + w, bottom = y + h };
            var there = MonitorFromRect(ref was, 0);
            if (there != IntPtr.Zero || testScreen != null) return (Inside(was, ScreenOf(there)), p.Length > 4 && p[4] == "max");
        }
        var s = ScreenOf(MonitorFromPoint(default, 1));
        double fit = Fit(s.work);
        (w, h) = SizeAt(Math.Min(fit, Math.Max(s.scale, fit * .75)));
        x = (s.work.left + s.work.right - w) / 2; y = (s.work.top + s.work.bottom - h) / 2;
        return (new RECT { left = x, top = y, right = x + w, bottom = y + h }, false);
    }

    /// <summary>An edge or a corner is being pulled: the window keeps the page's shape.</summary>
    /// <param name="edge">WMSZ_*: 1 left, 2 right, 3 top, 4 and 5 top corners, 6 bottom, 7 and 8 bottom corners</param>
    void Sizing(int edge, ref RECT r)
    {
        var s = ScreenOf(MonitorFromWindow(hwnd, 2));
        double kw = (r.right - r.left) / (double)DesignWidth, kh = (r.bottom - r.top) / (double)DesignHeight;
        var (w, h) = SizeAt(Math.Clamp(edge is 1 or 2 ? kw : edge is 3 or 6 ? kh : Math.Max(kw, kh), Smallest(s), Fit(s.work)));
        if (edge is 1 or 4 or 7) r.left = r.right - w; else r.right = r.left + w;
        if (edge is 3 or 4 or 5) r.top = r.bottom - h; else r.bottom = r.top + h;
    }

    /// <summary>Carried to a screen with another scale: the size Windows suggests, or as much of it as fits there, around the
    /// mouse that drags it.</summary>
    static RECT Rescaled(RECT r)
    {
        var s = ScreenOf(MonitorFromRect(ref r, 2));
        double was = r.right - r.left, k = Math.Min(was / DesignWidth, Fit(s.work)), by = k * DesignWidth / was;
        if (by >= 1) return r;
        GetCursorPos(out var p);
        bool held = p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom;
        var (w, h) = SizeAt(k);
        int x = held ? p.x - (int)((p.x - r.left) * by) : r.left, y = held ? p.y - (int)((p.y - r.top) * by) : r.top;
        return new RECT { left = x, top = y, right = x + w, bottom = y + h };
    }

    void Move(RECT r) => SetWindowPos(hwnd, IntPtr.Zero, r.left, r.top, r.right - r.left, r.bottom - r.top, 0x0014);

    void Remember()
    {
        if (shotDir != null || IsIconic(hwnd)) return;
        var wp = new WINDOWPLACEMENT { length = Marshal.SizeOf<WINDOWPLACEMENT>() };
        if (!GetWindowPlacement(hwnd, ref wp)) return;
        // (its normal place, also while maximized; counted from the free part's corner, not the screen's)
        var mi = new MONITORINFO { cbSize = Marshal.SizeOf<MONITORINFO>() };
        GetMonitorInfo(MonitorFromWindow(hwnd, 2), ref mi);
        var r = wp.rcNormalPosition;
        var now = FormattableString.Invariant($"{r.left + mi.rcWork.left - mi.rcMonitor.left},{r.top + mi.rcWork.top - mi.rcMonitor.top},{r.right - r.left},{r.bottom - r.top}{(IsZoomed(hwnd) ? ",max" : "")}");
        if (now == Place) return;
        Place = now;
        Placed?.Invoke(now);
    }

    /// <summary>The page's button and edges follow the window: {event:'window', maximized}.</summary>
    void TellMaximized() => Post("{\"event\":\"window\",\"maximized\":" + (maximized ? "true" : "false") + "}");

    // ---------------- --shot ----------------
    /// <summary>The routes --shot visits: CALYPSO_SHOT_ROUTES ("home,graphics,...") or the four Design A pages.</summary>
    static string[] ShotRoutes()
    {
        var spec = Environment.GetEnvironmentVariable("CALYPSO_SHOT_ROUTES");
        var list = (string.IsNullOrWhiteSpace(spec) ? "home,graphics,evilhd,controls" : spec)
            .Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries)
            .Select(r => new string(r.TrimStart('#').Where(c => char.IsAsciiLetterOrDigit(c) || c == '-' || c == '_').ToArray()))
            .Where(r => r.Length > 0).ToArray();
        return list.Length > 0 ? list : new[] { "home" };
    }

    static int ShotSettle() =>
        int.TryParse(Environment.GetEnvironmentVariable("CALYPSO_SHOT_DELAY"), out var d) && d >= 0 ? d : 1500;

    /// <summary>Each route: location.hash = '#route', the settle time (CALYPSO_SHOT_DELAY ms, default 1500; the first page
    /// at least 3000 for the disc art), then the page as drawn -> shotDir\route.png. Then the window closes.
    /// Test hook: CALYPSO_SHOT_JS (a script) runs in the page first; whatever it leaves in window.__shotResult (a string)
    /// is written to shotDir\shot-result.txt after the last picture (for checks the page can make, e.g. fetch the music).</summary>
    async Task Shot()
    {
        try
        {
            var wv = web ?? throw new InvalidOperationException("no web view");
            var routes = ShotRoutes();
            var settle = ShotSettle();
            Directory.CreateDirectory(shotDir!);
            var js = Environment.GetEnvironmentVariable("CALYPSO_SHOT_JS");
            if (!string.IsNullOrWhiteSpace(js)) await wv.ExecuteScriptAsync(js);
            for (var i = 0; i < routes.Length; i++)
            {
                var t0 = Environment.TickCount64;
                await wv.ExecuteScriptAsync("location.hash = " + JsonSerializer.Serialize("#" + routes[i]) + ";");
                var t1 = Environment.TickCount64;
                await Task.Delay(i == 0 ? Math.Max(settle, 3000) : settle);
                var t2 = Environment.TickCount64;
                var file = Path.Combine(shotDir!, routes[i] + ".png");
                using (var f = File.Create(file)) await wv.CapturePreviewAsync(CoreWebView2CapturePreviewImageFormat.Png, f);
                Log.Write("shot " + file + " (script " + (t1 - t0) + " ms, settle " + (t2 - t1) + " ms, capture " + (Environment.TickCount64 - t2) + " ms)");
                Console.Out.WriteLine(file);
            }
            if (!string.IsNullOrWhiteSpace(js))
            {
                var r = await wv.ExecuteScriptAsync("typeof window.__shotResult === 'string' ? window.__shotResult : JSON.stringify(window.__shotResult)");
                string text;
                try { text = JsonSerializer.Deserialize<string>(r) ?? r; } catch { text = r; }
                File.WriteAllText(Path.Combine(shotDir!, "shot-result.txt"), text);
                Log.Write("shot result: " + (text.Length > 300 ? text[..300] + "..." : text));
            }
            exitCode = 0;
        }
        catch (Exception e)
        {
            Log.Write("shot: " + e);
            Console.Error.WriteLine("shot failed: " + e.Message);
            exitCode = 1;
        }
        Close();
    }

    async Task Watchdog()
    {
        var limit = 30_000 + ShotRoutes().Length * (Math.Max(ShotSettle(), 3000) + 10_000);
        await Task.Delay(limit);
        if (closing) return;
        Log.Write("shot: timed out after " + limit + " ms");
        Console.Error.WriteLine("shot timed out");
        exitCode = 2;
        Close();
    }

    static void OpenUrl(string url)
    {
        if (!url.StartsWith("ms-settings:", StringComparison.Ordinal) && !url.StartsWith("https://", StringComparison.OrdinalIgnoreCase) && !url.StartsWith("http://", StringComparison.OrdinalIgnoreCase)) return;
        if (url.StartsWith(UiOrigin, StringComparison.OrdinalIgnoreCase) || url.StartsWith(DiscOrigin, StringComparison.OrdinalIgnoreCase)) return;
        try { System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(url) { UseShellExecute = true }); } catch { }
    }

    // ---------------- the window ----------------
    const uint WM_RUN = 0x8001;
    IntPtr WindowProc(IntPtr h, uint msg, IntPtr wp, IntPtr lp)
    {
        try
        {
            switch (msg)
            {
                case WM_RUN:
                    while (queue.TryDequeue(out var a))
                    {
                        var t0 = Trace ? Environment.TickCount64 : 0;
                        try { a(); } catch (Exception ex) { Log.Write("ui: " + ex); }
                        if (Trace && Environment.TickCount64 - t0 > 50) Log.Write("ui: slow action " + (Environment.TickCount64 - t0) + " ms");
                    }
                    return IntPtr.Zero;
                case 0x0083: // WM_NCCALCSIZE: the whole window is client area (the page draws the bar)
                    if (wp != IntPtr.Zero)
                    {
                        if (IsZoomed(h))
                        {
                            // (maximized windows overhang the screen by the frame; keep the client inside the monitor)
                            var p = Marshal.PtrToStructure<NCCALCSIZE_PARAMS>(lp);
                            var mon = MonitorFromWindow(h, 2);
                            var mi = new MONITORINFO { cbSize = Marshal.SizeOf<MONITORINFO>() };
                            GetMonitorInfo(mon, ref mi);
                            p.rgrc0 = mi.rcWork;
                            // (a taskbar that hides itself comes up only where a window leaves it a line)
                            if (mi.rcWork.bottom == mi.rcMonitor.bottom && mi.rcWork.top == mi.rcMonitor.top) p.rgrc0.bottom -= 2;
                            Marshal.StructureToPtr(p, lp, false);
                        }
                        return IntPtr.Zero;
                    }
                    break;
                case 0x0005: // WM_SIZE
                    if (ctl != null) ctl.IsVisible = wp.ToInt64() != 1;   // minimized: the page draws nothing
                    Resize();
                    if (hwnd != IntPtr.Zero && wp.ToInt64() is 0 or 2 && maximized != (wp.ToInt64() == 2))
                    {
                        maximized = !maximized;
                        TellMaximized();
                        Remember();
                    }
                    return IntPtr.Zero;
                case 0x0024: // WM_GETMINMAXINFO
                {
                    var mm = Marshal.PtrToStructure<MINMAXINFO>(lp);
                    var s = ScreenOf(MonitorFromWindow(h, 2));
                    if (shotDir == null) (mm.minTrack.x, mm.minTrack.y) = SizeAt(Smallest(s));
                    mm.maxTrack.x = Math.Max(mm.maxTrack.x, Math.Max(DesignWidth, s.work.right - s.work.left));
                    mm.maxTrack.y = Math.Max(mm.maxTrack.y, Math.Max(DesignHeight, s.work.bottom - s.work.top));
                    Marshal.StructureToPtr(mm, lp, false);
                    return IntPtr.Zero;
                }
                case 0x0214: // WM_SIZING
                {
                    var r = Marshal.PtrToStructure<RECT>(lp);
                    Sizing((int)wp.ToInt64(), ref r);
                    Marshal.StructureToPtr(r, lp, false);
                    return new IntPtr(1);
                }
                case 0x0232: // WM_EXITSIZEMOVE
                    Remember();
                    return IntPtr.Zero;
                case 0x007E: // WM_DISPLAYCHANGE: a smaller screen, or one screen less
                    if (shotDir == null && !IsZoomed(h) && !IsIconic(h) && GetWindowRect(h, out var at)) Move(Inside(at, ScreenOf(MonitorFromWindow(h, 2))));
                    break;
                case 0x0003: // WM_MOVE
                    ctl?.NotifyParentWindowPositionChanged();
                    break;
                case 0x0006: // WM_ACTIVATE: give the page the keyboard back (and so the controller)
                    if ((wp.ToInt64() & 0xFFFF) != 0) ctl?.MoveFocus(CoreWebView2MoveFocusReason.Programmatic);
                    break;
                case 0x02E0: // WM_DPICHANGED
                    Move(IsZoomed(h) ? Marshal.PtrToStructure<RECT>(lp) : Rescaled(Marshal.PtrToStructure<RECT>(lp)));
                    return IntPtr.Zero;
                case 0x0010: // WM_CLOSE
                    if (Trace) Log.Write("WM_CLOSE" + (closeForced ? " (Calypso's own)" : ""));
                    if (!closeForced && shotDir == null && Environment.TickCount64 - lastHeldClose > 5000)
                    {
                        // Alt+F4 / the taskbar while the game or the bake this launcher started runs: the page asks first
                        // (a second one within 5 s closes: the way out should the page not answer)
                        string? why = null;
                        try { why = CloseGuard?.Invoke(); } catch (Exception ex) { Log.Write("close guard: " + ex.Message); }
                        if (why != null)
                        {
                            lastHeldClose = Environment.TickCount64;
                            if (IsIconic(h)) ShowWindow(h, 9);
                            SetForegroundWindow(h);
                            try { CloseAsked?.Invoke(why); } catch (Exception ex) { Log.Write("close asked: " + ex.Message); }
                            return IntPtr.Zero;
                        }
                    }
                    closing = true;
                    break;
                case 0x0002: // WM_DESTROY
                    if (Trace) Log.Write("WM_DESTROY");
                    PostQuitMessage(0);
                    return IntPtr.Zero;
            }
        }
        catch (Exception e) { Log.Write("window message 0x" + msg.ToString("x") + ": " + e.Message); }
        return DefWindowProc(h, msg, wp, lp);
    }

    /// <summary>Awaits in this class (and the bridge's window commands) come back on the window's thread.</summary>
    sealed class Ctx(WinHost host) : SynchronizationContext
    {
        public override void Post(SendOrPostCallback d, object? state) => host.Invoke(() => d(state));
        /// <summary>Synchronous, as Send promises: at once on the window's thread, else queued there and waited for.</summary>
        public override void Send(SendOrPostCallback d, object? state)
        {
            if (GetCurrentThreadId() == host.windowThread) { d(state); return; }
            using var done = new ManualResetEventSlim(false);
            Exception? error = null;
            host.Invoke(() =>
            {
                try { d(state); }
                catch (Exception e) { error = e; }
                finally { done.Set(); }
            });
            // (the window gone: its queue never runs; give up rather than hang)
            while (!done.Wait(250))
                if (host.closing && host.hwnd != IntPtr.Zero && !IsWindow(host.hwnd)) return;
            if (error != null) throw new System.Reflection.TargetInvocationException(error);
        }
        public override SynchronizationContext CreateCopy() => this;
    }

    // ---------------- Win32 ----------------
    delegate IntPtr WndProc(IntPtr h, uint m, IntPtr w, IntPtr l);
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct WNDCLASSEX
    {
        public int cbSize; public uint style; public WndProc lpfnWndProc; public int cbClsExtra, cbWndExtra; public IntPtr hInstance, hIcon, hCursor, hbrBackground;
        public string? lpszMenuName; public string lpszClassName; public IntPtr hIconSm;
    }
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int left, top, right, bottom; }
    [StructLayout(LayoutKind.Sequential)] struct POINT { public int x, y; }
    [StructLayout(LayoutKind.Sequential)] struct MSG { public IntPtr hwnd; public uint message; public IntPtr wParam, lParam; public uint time; public int x, y; }
    [StructLayout(LayoutKind.Sequential)] struct MARGINS { public int cxLeftWidth, cxRightWidth, cyTopHeight, cyBottomHeight; }
    [StructLayout(LayoutKind.Sequential)] struct NCCALCSIZE_PARAMS { public RECT rgrc0, rgrc1, rgrc2; public IntPtr lppos; }
    [StructLayout(LayoutKind.Sequential)] struct MONITORINFO { public int cbSize; public RECT rcMonitor, rcWork; public uint dwFlags; }
    [StructLayout(LayoutKind.Sequential)] struct MINMAXINFO { public POINT reserved, maxSize, maxPosition, minTrack, maxTrack; }
    [StructLayout(LayoutKind.Sequential)] struct WINDOWPLACEMENT { public int length, flags, showCmd; public POINT ptMinPosition, ptMaxPosition; public RECT rcNormalPosition; }
    [StructLayout(LayoutKind.Sequential, Pack = 1, CharSet = CharSet.Unicode)] struct TASKDIALOG_BUTTON { public int id; public string text; }
    [StructLayout(LayoutKind.Sequential, Pack = 1, CharSet = CharSet.Unicode)]
    struct TASKDIALOGCONFIG
    {
        public int cbSize; public IntPtr hwndParent, hInstance; public int dwFlags, dwCommonButtons; public string? pszWindowTitle; public IntPtr hMainIcon;
        public string? pszMainInstruction, pszContent; public int cButtons; public IntPtr pButtons; public int nDefaultButton, cRadioButtons; public IntPtr pRadioButtons;
        public int nDefaultRadioButton; public string? pszVerificationText, pszExpandedInformation, pszExpandedControlText, pszCollapsedControlText; public IntPtr hFooterIcon;
        public string? pszFooter; public IntPtr pfCallback, lpCallbackData; public int cxWidth;
    }

    [DllImport("user32", CharSet = CharSet.Unicode, SetLastError = true)] static extern ushort RegisterClassEx(ref WNDCLASSEX c);
    [DllImport("user32", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateWindowEx(uint ex, string cls, string name, uint style, int x, int y, int w, int h, IntPtr parent, IntPtr menu, IntPtr inst, IntPtr p);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr DefWindowProc(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetMessage(out MSG m, IntPtr h, uint a, uint b);
    [DllImport("user32")] static extern bool TranslateMessage(ref MSG m);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr DispatchMessage(ref MSG m);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32")] static extern void PostQuitMessage(int c);
    [DllImport("user32")] static extern bool ShowWindow(IntPtr h, int c);
    [DllImport("user32")] static extern bool UpdateWindow(IntPtr h);
    [DllImport("user32")] static extern bool IsZoomed(IntPtr h);
    [DllImport("user32")] static extern bool IsIconic(IntPtr h);
    [DllImport("user32")] static extern bool IsWindow(IntPtr h);
    [DllImport("user32")] static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32")] static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32")] static extern bool GetWindowPlacement(IntPtr h, ref WINDOWPLACEMENT p);
    [DllImport("user32")] static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int hh, uint f);
    [DllImport("user32")] static extern bool ReleaseCapture();
    [DllImport("user32")] static extern bool GetCursorPos(out POINT p);
    [DllImport("user32")] static extern short GetAsyncKeyState(int vk);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr FindWindow(string? cls, string? name);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr LoadCursor(IntPtr i, int id);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr LoadIcon(IntPtr i, IntPtr id);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr LoadImage(IntPtr i, IntPtr name, uint type, int cx, int cy, uint flags);
    [DllImport("user32")] static extern int GetSystemMetrics(int i);
    [DllImport("user32")] static extern bool SetProcessDpiAwarenessContext(IntPtr v);
    [DllImport("shcore")] static extern int GetDpiForMonitor(IntPtr m, int kind, out uint x, out uint y);
    [DllImport("user32")] static extern IntPtr MonitorFromWindow(IntPtr h, uint f);
    [DllImport("user32")] static extern IntPtr MonitorFromRect(ref RECT r, uint f);
    [DllImport("user32")] static extern IntPtr MonitorFromPoint(POINT p, uint f);
    [DllImport("user32")] static extern bool GetMonitorInfo(IntPtr m, ref MONITORINFO i);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int MessageBox(IntPtr h, string t, string c, uint f);
    [DllImport("comctl32", CharSet = CharSet.Unicode)] static extern int TaskDialogIndirect(ref TASKDIALOGCONFIG c, out int button, IntPtr radio, IntPtr check);
    [DllImport("gdi32")] static extern IntPtr CreateSolidBrush(uint c);
    [DllImport("kernel32", CharSet = CharSet.Unicode)] static extern IntPtr GetModuleHandle(string? n);
    [DllImport("kernel32")] static extern uint GetCurrentThreadId();
    [DllImport("dwmapi")] static extern int DwmExtendFrameIntoClientArea(IntPtr h, ref MARGINS m);
    [DllImport("dwmapi")] static extern int DwmSetWindowAttribute(IntPtr h, int a, ref int v, int s);
}
