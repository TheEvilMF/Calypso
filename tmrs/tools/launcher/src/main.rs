// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The Twisted Metal (port) launcher. Lives in the project folder as TwistedMetal.exe.
//
//   TwistedMetal.exe                 the launcher window: the game's own artwork (read from the disc
//                                    dump under game\disc\PS3_GAME, nothing is shipped with the port),
//                                    the PC options and PLAY. The choices are kept in TwistedMetal.cfg.
//   TwistedMetal.exe play            starts the game at once with the saved choices
//   TwistedMetal.exe [ref | spu | mlaa] [vrr | vsync] [window] [1x | 2x | 3x | 4x]
//                                    starts the game at once with these (what play.bat passes on);
//                                    anything not named takes its default, not the saved choice
//
// Default: borderless fullscreen on the primary monitor, rendered at twice the game's own
// 1280x704 (2560x1408 scene, 2560x1440 picture). "window" = a 1280x720 window at 1x.
// Logs go to runs\play\out.txt and err.txt.
#![windows_subsystem = "windows"]

use std::fs::{self, File};
use std::os::windows::process::CommandExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

const CREATE_NO_WINDOW: u32 = 0x0800_0000;

/// What the game is started with. Every field is an index into the list the launcher shows.
#[derive(Clone, Copy, PartialEq)]
struct Opts {
    window: bool,   // false = borderless fullscreen
    scale: u32,     // 1..=4: the scene is rendered at this multiple of 1280x704
    sync: u32,      // 0 uncapped, 1 vsync, 2 variable refresh (presents may tear)
    aa: u32,        // 0 automatic (FXAA at 1x, nothing above), 1 the title's own SPU MLAA
    effects: u32,   // 0 GPU passes, 1 the title's own SPU post-processing programs
    reference: bool, // the C++ reference build instead of the Rust one
}

impl Opts {
    fn defaults() -> Opts {
        Opts { window: false, scale: 2, sync: 0, aa: 0, effects: 0, reference: false }
    }
    fn from_args(args: &[String]) -> Opts {
        let has = |s: &str| args.iter().any(|a| a == s);
        let window = has("window");
        let scale = ["1x", "2x", "3x", "4x"].iter().position(|s| has(s)).map(|i| i as u32 + 1).unwrap_or(if window { 1 } else { 2 });
        let mlaa = has("mlaa");
        Opts {
            window,
            scale,
            sync: if has("vsync") { 1 } else if has("vrr") { 2 } else { 0 },
            aa: if mlaa { 1 } else { 0 },
            effects: if has("spu") || mlaa { 1 } else { 0 },
            reference: has("ref"),
        }
    }
    fn load(path: &Path) -> Opts {
        let mut o = Opts::defaults();
        if let Ok(text) = fs::read_to_string(path) {
            for line in text.lines() {
                let mut kv = line.splitn(2, '=');
                let (k, v) = (kv.next().unwrap_or("").trim(), kv.next().unwrap_or("").trim());
                let n = v.parse::<u32>().unwrap_or(0);
                match k {
                    "window" => o.window = n != 0,
                    "scale" => o.scale = n.clamp(1, 4),
                    "sync" => o.sync = n.min(2),
                    "aa" => o.aa = n.min(1),
                    "effects" => o.effects = n.min(1),
                    _ => {}
                }
            }
        }
        if o.aa == 1 { o.effects = 1; }     // the MLAA program runs on the SPU post-processing path
        o
    }
    fn save(&self, path: &Path) {
        let text = format!(
            "window={}\nscale={}\nsync={}\naa={}\neffects={}\n",
            self.window as u32, self.scale, self.sync, self.aa, self.effects
        );
        let _ = fs::write(path, text);
    }
}

fn root_dir() -> PathBuf {
    std::env::current_exe()
        .ok()
        .and_then(|p| p.parent().map(|d| d.to_path_buf()))
        .unwrap_or_else(|| PathBuf::from("."))
}

fn game_exe(root: &Path, reference: bool) -> Option<PathBuf> {
    let rust_exe = root.join("twistedmetal").join("build-rust").join("twistedmetal.exe");
    let ref_exe = root.join("twistedmetal").join("build").join("twistedmetal.exe");
    let exe = if reference || !rust_exe.exists() { ref_exe } else { rust_exe };
    if exe.exists() { Some(exe) } else { None }
}

/// Starts the game. false = it could not be started (no build, or the log files could not be made).
fn launch(root: &Path, o: &Opts) -> bool {
    let exe = match game_exe(root, o.reference) { Some(e) => e, None => return false };
    let run = root.join("runs").join("play");
    let _ = fs::create_dir_all(&run);
    let _ = fs::create_dir_all(root.join("cache").join("shaders"));
    // saves and trophies in one fixed folder next to the game (they used to land in runs\play\gamedata)
    let _ = fs::create_dir_all(root.join("saves"));
    let (out, err) = match (File::create(run.join("out.txt")), File::create(run.join("err.txt"))) {
        (Ok(o), Ok(e)) => (o, e),
        _ => return false,
    };
    let mlaa = o.aa == 1;
    let spu = o.effects == 1 || mlaa;
    let mut c = Command::new(&exe);
    c.arg(root.join("twistedmetal").join("input").join("EBOOT.ELF"))
        .current_dir(&run)
        .stdin(Stdio::null())
        .stdout(Stdio::from(out))
        .stderr(Stdio::from(err))
        .creation_flags(CREATE_NO_WINDOW)
        .env("PS3_VFS_ROOT", root.join("game").join("disc"))
        .env("PS3_GAMEDATA_ROOT", root.join("saves"))
        .env("RSX_LIVE_DRAW", "1")
        // one shader cache for every build of the game (it used to sit beside each exe)
        .env("RSX_SHADER_CACHE_DIR", root.join("cache").join("shaders"))
        .env("LD_SUBMIT_DRAWS", "128")
        .env("TM_JQ_WORKERS", "6")
        .env("TM_JQ_EXTRA", "10")
        .env("TM_JQ_KEEP_BASE_FREE", "0")
        .env("SPU_MFC_LOOKUP_CACHE", "1")
        .env("GCM_SEMA_ACQUIRE", "2")
        .env("GCM_SEMA_ACQUIRE_OFFS", "420")
        .env("GCM_SEMA_ACQUIRE_MS", "10000")
        .env("GCM_BLIT_WAIT_MS", "0")
        .env("GCM_PRESENT_EACH_FLIP", "1")
        .env("PS3_VERBOSE", "0");
    if !o.window {
        c.env("PS3_FULLSCREEN", "1");
    }
    c.env("LD_SCALE", o.scale.to_string());
    if !mlaa {
        c.env("TM_NO_MLAA", "1");
        // rendered above its own resolution the picture is already smooth; FXAA only softens the text
        if o.scale == 1 {
            c.env("LD_FXAA", "1");
        }
    }
    if !spu {
        c.env("LD_TM_GPUFX", "1");
        // the picture does not depend on the post-FX label then: one timeout, then no more waits
        c.env("GCM_SEMA_ACQUIRE_GIVEUP", "1");
        c.env("GCM_SEMA_ACQUIRE_MS", "500");
    }
    if o.sync == 2 {
        c.env("LD_ALLOW_TEARING", "1");
    }
    if o.sync == 1 {
        c.env("LD_PRESENT_INTERVAL", "1");
    }
    c.spawn().is_ok()
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).map(|a| a.to_lowercase()).collect();
    let root = root_dir();
    let cfg = root.join("TwistedMetal.cfg");
    if args.iter().any(|a| a == "play") {
        launch(&root, &Opts::load(&cfg));
        return;
    }
    if !args.is_empty() {
        launch(&root, &Opts::from_args(&args));
        return;
    }
    ui::run(root, cfg);
}

// ------------------------------------------------------------------------------------------------
// The window: plain Win32 and GDI+, called directly (no crates), so the launcher stays one small
// program with nothing to install.
// ------------------------------------------------------------------------------------------------
mod ui {
    use super::{game_exe, launch, Opts};
    use std::cell::RefCell;
    use std::path::{Path, PathBuf};
    use std::ptr::{null, null_mut};

    type Hwnd = isize;
    type Hdc = isize;
    type Handle = isize;

    #[repr(C)]
    #[derive(Clone, Copy, Default)]
    struct Rect { left: i32, top: i32, right: i32, bottom: i32 }
    #[repr(C)]
    struct Point { x: i32, y: i32 }
    #[repr(C)]
    struct Msg { hwnd: Hwnd, message: u32, wparam: usize, lparam: isize, time: u32, pt: Point, private: u32 }
    #[repr(C)]
    struct WndClassExW {
        size: u32, style: u32, wndproc: unsafe extern "system" fn(Hwnd, u32, usize, isize) -> isize,
        cls_extra: i32, wnd_extra: i32, instance: Handle, icon: Handle, cursor: Handle, background: Handle,
        menu_name: *const u16, class_name: *const u16, icon_small: Handle,
    }
    #[repr(C)]
    struct PaintStruct { hdc: Hdc, erase: i32, paint: Rect, restore: i32, inc_update: i32, reserved: [u8; 32] }
    #[repr(C)]
    struct DrawItemStruct {
        ctl_type: u32, ctl_id: u32, item_id: u32, item_action: u32, item_state: u32,
        hwnd_item: Hwnd, hdc: Hdc, rc: Rect, item_data: usize,
    }
    #[repr(C)]
    struct GdiplusStartupInput { version: u32, debug_callback: usize, no_background_thread: i32, no_external_codecs: i32 }

    #[link(name = "user32")]
    extern "system" {
        fn RegisterClassExW(c: *const WndClassExW) -> u16;
        fn CreateWindowExW(ex: u32, class: *const u16, name: *const u16, style: u32, x: i32, y: i32, w: i32, h: i32,
                           parent: Hwnd, menu: Handle, instance: Handle, param: *mut u8) -> Hwnd;
        fn DefWindowProcW(h: Hwnd, m: u32, w: usize, l: isize) -> isize;
        fn GetMessageW(m: *mut Msg, h: Hwnd, lo: u32, hi: u32) -> i32;
        fn TranslateMessage(m: *const Msg) -> i32;
        fn DispatchMessageW(m: *const Msg) -> isize;
        fn IsDialogMessageW(h: Hwnd, m: *mut Msg) -> i32;
        fn PostQuitMessage(code: i32);
        fn DestroyWindow(h: Hwnd) -> i32;
        fn ShowWindow(h: Hwnd, cmd: i32) -> i32;
        fn UpdateWindow(h: Hwnd) -> i32;
        fn BeginPaint(h: Hwnd, ps: *mut PaintStruct) -> Hdc;
        fn EndPaint(h: Hwnd, ps: *const PaintStruct) -> i32;
        fn LoadImageW(instance: Handle, name: *const u16, kind: u32, cx: i32, cy: i32, flags: u32) -> Handle;
        fn SendMessageW(h: Hwnd, m: u32, w: usize, l: isize) -> isize;
        fn LoadCursorW(instance: Handle, name: *const u16) -> Handle;
        fn GetSystemMetrics(index: i32) -> i32;
        fn AdjustWindowRectEx(r: *mut Rect, style: u32, menu: i32, ex: u32) -> i32;
        fn SetFocus(h: Hwnd) -> Hwnd;
        fn FillRect(dc: Hdc, r: *const Rect, brush: Handle) -> i32;
        fn FrameRect(dc: Hdc, r: *const Rect, brush: Handle) -> i32;
        fn DrawTextW(dc: Hdc, text: *const u16, len: i32, r: *mut Rect, format: u32) -> i32;
        fn GetDC(h: Hwnd) -> Hdc;
        fn ReleaseDC(h: Hwnd, dc: Hdc) -> i32;
        fn EnableWindow(h: Hwnd, enable: i32) -> i32;
        fn SetProcessDPIAware() -> i32;
        fn GetCursorPos(p: *mut Point) -> i32;
        fn ScreenToClient(h: Hwnd, p: *mut Point) -> i32;
        fn GetClientRect(h: Hwnd, r: *mut Rect) -> i32;
        fn InvalidateRect(h: Hwnd, r: *const Rect, erase: i32) -> i32;
        fn SetTimer(h: Hwnd, id: usize, ms: u32, func: usize) -> usize;
        fn GetFocus() -> Hwnd;
        fn GetForegroundWindow() -> Hwnd;
        fn MessageBoxW(h: Hwnd, text: *const u16, caption: *const u16, kind: u32) -> i32;
    }
    #[link(name = "gdi32")]
    extern "system" {
        fn CreateCompatibleDC(dc: Hdc) -> Hdc;
        fn CreateCompatibleBitmap(dc: Hdc, w: i32, h: i32) -> Handle;
        fn SelectObject(dc: Hdc, obj: Handle) -> Handle;
        fn DeleteObject(obj: Handle) -> i32;
        fn BitBlt(dst: Hdc, x: i32, y: i32, w: i32, h: i32, src: Hdc, sx: i32, sy: i32, rop: u32) -> i32;
        fn CreateFontW(height: i32, width: i32, esc: i32, orient: i32, weight: i32, italic: u32, underline: u32, strike: u32,
                       charset: u32, out_prec: u32, clip_prec: u32, quality: u32, pitch: u32, face: *const u16) -> Handle;
        fn SetBkMode(dc: Hdc, mode: i32) -> i32;
        fn SetTextColor(dc: Hdc, color: u32) -> u32;
        fn CreateSolidBrush(color: u32) -> Handle;
        fn GetDeviceCaps(dc: Hdc, index: i32) -> i32;
    }
    #[link(name = "kernel32")]
    extern "system" {
        fn GetModuleHandleW(name: *const u16) -> Handle;
    }
    #[link(name = "gdiplus")]
    extern "system" {
        fn GdiplusStartup(token: *mut usize, input: *const GdiplusStartupInput, output: *mut u8) -> i32;
        fn GdipLoadImageFromFile(path: *const u16, image: *mut *mut u8) -> i32;
        fn GdipCreateFromHDC(dc: Hdc, graphics: *mut *mut u8) -> i32;
        fn GdipDrawImageRectI(graphics: *mut u8, image: *mut u8, x: i32, y: i32, w: i32, h: i32) -> i32;
        fn GdipSetInterpolationMode(graphics: *mut u8, mode: i32) -> i32;
        fn GdipDeleteGraphics(graphics: *mut u8) -> i32;
        fn GdipDisposeImage(image: *mut u8) -> i32;
        fn GdipCreateBitmapFromFile(path: *const u16, bitmap: *mut *mut u8) -> i32;
        fn GdipCreateHICONFromBitmap(bitmap: *mut u8, icon: *mut Handle) -> i32;
    }
    #[repr(C)]
    #[derive(Default)]
    struct XInputGamepad { buttons: u16, left_trigger: u8, right_trigger: u8, lx: i16, ly: i16, rx: i16, ry: i16 }
    #[repr(C)]
    #[derive(Default)]
    struct XInputState { packet: u32, pad: XInputGamepad }
    #[link(name = "xinput")]
    extern "system" {
        fn XInputGetState(user: u32, state: *mut XInputState) -> u32;
    }

    const WS_OVERLAPPED: u32 = 0;
    const WS_CAPTION: u32 = 0x00C0_0000;
    const WS_SYSMENU: u32 = 0x0008_0000;
    const WS_MINIMIZEBOX: u32 = 0x0002_0000;
    const WS_CHILD: u32 = 0x4000_0000;
    const WS_VISIBLE: u32 = 0x1000_0000;
    const WS_TABSTOP: u32 = 0x0001_0000;
    const WS_CLIPCHILDREN: u32 = 0x0200_0000;
    const BS_OWNERDRAW: u32 = 0xB;
    const WM_DESTROY: u32 = 2;
    const WM_PAINT: u32 = 0xF;
    const WM_CLOSE: u32 = 0x10;
    const WM_ERASEBKGND: u32 = 0x14;
    const WM_DRAWITEM: u32 = 0x2B;
    const WM_COMMAND: u32 = 0x111;
    const WM_KEYDOWN: u32 = 0x100;
    const WM_TIMER: u32 = 0x113;
    const WM_SETICON: u32 = 0x80;
    const PAD_UP: u16 = 0x0001;
    const PAD_DOWN: u16 = 0x0002;
    const PAD_LEFT: u16 = 0x0004;
    const PAD_RIGHT: u16 = 0x0008;
    const PAD_START: u16 = 0x0010;
    const PAD_A: u16 = 0x1000;
    const PAD_B: u16 = 0x2000;
    const VK_LEFT: usize = 0x25;
    const VK_RIGHT: usize = 0x27;
    const SRCCOPY: u32 = 0x00CC_0020;
    const DT_CENTER: u32 = 1;
    const DT_VCENTER: u32 = 4;
    const DT_SINGLELINE: u32 = 0x20;
    const DT_NOPREFIX: u32 = 0x800;
    const ODS_SELECTED: u32 = 1;
    const ODS_DISABLED: u32 = 4;
    const ODS_FOCUS: u32 = 0x10;
    const ID_PLAY: usize = 100;
    const ID_FIRST_ROW: usize = 200;
    const IDCANCEL: usize = 2;
    const IDOK: usize = 1;

    fn wide(s: &str) -> Vec<u16> { s.encode_utf16().chain(std::iter::once(0)).collect() }
    fn rgb(r: u32, g: u32, b: u32) -> u32 { r | (g << 8) | (b << 16) }

    struct Row { label: &'static str, items: &'static [&'static str], hint: &'static str }
    const ROWS: [Row; 5] = [
        Row { label: "Display", items: &["Borderless fullscreen", "Window (1280x720)"],
              hint: "Fullscreen fills the primary monitor." },
        Row { label: "Resolution", items: &["1x  -  1280 x 720", "2x  -  2560 x 1440", "3x  -  3840 x 2160", "4x  -  5120 x 2880"],
              hint: "The scene is drawn at this multiple of the game's own 720p, then shown at the display's size." },
        Row { label: "Frame sync", items: &["Off (fastest)", "VSync", "VRR  (G-Sync / FreeSync)"],
              hint: "VRR shows each frame the moment it is ready; without a variable-refresh display it tears." },
        Row { label: "Anti-aliasing", items: &["Automatic", "MLAA  (the original, slow)"],
              hint: "Automatic: FXAA at 1x, none above (a 2x picture is already smooth)." },
        Row { label: "Effects", items: &["GPU  (fast)", "Original SPU programs  (slow)"],
              hint: "Bloom, motion blur, ambient occlusion, tone mapping: as GPU passes, or the game's own code." },
    ];

    struct State {
        root: PathBuf,
        cfg: PathBuf,
        opts: Opts,
        scale: f32,             // layout units to pixels (the monitor's DPI / 96)
        back: Hdc,              // the painted background, client-sized
        rows: [Hwnd; 5],        // one selector per option: "<  value  >"
        sel: [usize; 5],
        play: Hwnd,
        font: Handle,
        font_value: Handle,
        font_small: Handle,
        font_big: Handle,
        can_play: bool,
        status: String,
        pad_was: u16,           // the controller's buttons at the last look (stick folded into the d-pad bits)
    }
    thread_local! { static STATE: RefCell<Option<State>> = const { RefCell::new(None) }; }

    fn px(s: f32, v: i32) -> i32 { (v as f32 * s).round() as i32 }

    unsafe fn draw_image(graphics: *mut u8, path: &Path, x: i32, y: i32, w: i32, h: i32) -> bool {
        let mut image: *mut u8 = null_mut();
        let p = wide(&path.to_string_lossy());
        if GdipLoadImageFromFile(p.as_ptr(), &mut image) != 0 || image.is_null() { return false; }
        let ok = GdipDrawImageRectI(graphics, image, x, y, w, h) == 0;
        GdipDisposeImage(image);
        ok
    }

    unsafe fn text(dc: Hdc, font: Handle, color: u32, s: &str, x: i32, y: i32, w: i32, h: i32, format: u32) {
        let old = SelectObject(dc, font);
        let t = wide(s);
        // a dark copy one pixel down and right: readable on the rust as well as on the steel
        let mut shadow = Rect { left: x + 1, top: y + 1, right: x + w + 1, bottom: y + h + 1 };
        SetTextColor(dc, rgb(0, 0, 0));
        DrawTextW(dc, t.as_ptr(), -1, &mut shadow, format | DT_NOPREFIX);
        let mut r = Rect { left: x, top: y, right: x + w, bottom: y + h };
        SetTextColor(dc, color);
        DrawTextW(dc, t.as_ptr(), -1, &mut r, format | DT_NOPREFIX);
        SelectObject(dc, old);
    }

    /// The background, once: the disc's own plate, logo and emblem, then the labels.
    unsafe fn paint_background(st: &State, window: Hwnd, w: i32, h: i32) -> Hdc {
        let wdc = GetDC(window);
        let dc = CreateCompatibleDC(wdc);
        let bmp = CreateCompatibleBitmap(wdc, w, h);
        ReleaseDC(window, wdc);
        SelectObject(dc, bmp);
        let dark = CreateSolidBrush(rgb(24, 22, 20));
        let all = Rect { left: 0, top: 0, right: w, bottom: h };
        FillRect(dc, &all, dark);
        DeleteObject(dark);
        let art = st.root.join("game").join("disc").join("PS3_GAME");
        let mut graphics: *mut u8 = null_mut();
        if GdipCreateFromHDC(dc, &mut graphics) == 0 && !graphics.is_null() {
            GdipSetInterpolationMode(graphics, 7);      // high-quality bicubic
            let s = st.scale;
            draw_image(graphics, &art.join("PIC1.PNG"), 0, 0, w, h);
            draw_image(graphics, &art.join("PIC2.PNG"), px(s, 612), px(s, 150), px(s, 310), px(s, 250));
            draw_image(graphics, &art.join("ICON0.PNG"), px(s, 36), px(s, 14), px(s, 320), px(s, 176));
            GdipDeleteGraphics(graphics);
        }
        SetBkMode(dc, 1);                               // transparent
        let s = st.scale;
        for (i, row) in ROWS.iter().enumerate() {
            let y = px(s, 206 + 58 * i as i32);
            text(dc, st.font, rgb(236, 228, 208), row.label, px(s, 48), y, px(s, 150), px(s, 28), DT_SINGLELINE | DT_VCENTER);
            text(dc, st.font_small, rgb(176, 168, 150), row.hint, px(s, 48), y + px(s, 29), px(s, 540), px(s, 20), DT_SINGLELINE | DT_VCENTER);
        }
        text(dc, st.font_small, if st.can_play { rgb(176, 168, 150) } else { rgb(255, 120, 96) }, &st.status,
             px(s, 48), px(s, 508), px(s, 540), px(s, 22), DT_SINGLELINE | DT_VCENTER);
        dc
    }

    fn read_rows(st: &mut State) {
        if st.sel[3] == 1 && st.sel[4] == 0 {           // the MLAA program belongs to the SPU path
            st.sel[4] = 1;
            unsafe { InvalidateRect(st.rows[4], null(), 0); }
        }
        st.opts.window = st.sel[0] == 1;
        st.opts.scale = st.sel[1] as u32 + 1;
        st.opts.sync = st.sel[2] as u32;
        st.opts.aa = st.sel[3] as u32;
        st.opts.effects = st.sel[4] as u32;
    }

    /// One step left (-1) or right (+1) in a row's list, wrapping round; the choice is saved at once.
    fn step_row(row: usize, by: i32) {
        STATE.with(|s| {
            if let Some(st) = s.borrow_mut().as_mut() {
                let n = ROWS[row].items.len() as i32;
                st.sel[row] = ((st.sel[row] as i32 + by + n) % n) as usize;
                unsafe { InvalidateRect(st.rows[row], null(), 0); }
                read_rows(st);
                st.opts.save(&st.cfg);
            }
        });
    }

    unsafe extern "system" fn wndproc(h: Hwnd, m: u32, w: usize, l: isize) -> isize {
        match m {
            WM_ERASEBKGND => 1,
            WM_PAINT => {
                let mut ps: PaintStruct = std::mem::zeroed();
                let dc = BeginPaint(h, &mut ps);
                STATE.with(|s| {
                    if let Some(st) = s.borrow().as_ref() {
                        let r = ps.paint;
                        BitBlt(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, st.back, r.left, r.top, SRCCOPY);
                    }
                });
                EndPaint(h, &ps);
                0
            }
            WM_DRAWITEM => {
                let d = &*(l as *const DrawItemStruct);
                let id = d.ctl_id as usize;
                if (ID_FIRST_ROW..ID_FIRST_ROW + 5).contains(&id) {
                    STATE.with(|s| {
                        if let Some(st) = s.borrow().as_ref() {
                            let row = id - ID_FIRST_ROW;
                            let focus = d.item_state & ODS_FOCUS != 0;
                            let fill = CreateSolidBrush(if focus { rgb(52, 44, 38) } else { rgb(30, 27, 25) });
                            FillRect(d.hdc, &d.rc, fill);
                            DeleteObject(fill);
                            let edge = CreateSolidBrush(if focus { rgb(255, 214, 150) } else { rgb(104, 92, 78) });
                            FrameRect(d.hdc, &d.rc, edge);
                            DeleteObject(edge);
                            SetBkMode(d.hdc, 1);
                            let (w, h) = (d.rc.right - d.rc.left, d.rc.bottom - d.rc.top);
                            let arrow = rgb(214, 150, 96);
                            text(d.hdc, st.font, arrow, "\u{2039}", d.rc.left, d.rc.top - h / 12, h, h, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                            text(d.hdc, st.font, arrow, "\u{203A}", d.rc.right - h, d.rc.top - h / 12, h, h, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                            text(d.hdc, st.font_value, rgb(240, 232, 214), ROWS[row].items[st.sel[row]],
                                 d.rc.left + h, d.rc.top, w - 2 * h, h, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                        }
                    });
                    return 1;
                }
                if id == ID_PLAY {
                    STATE.with(|s| {
                        if let Some(st) = s.borrow().as_ref() {
                            let down = d.item_state & ODS_SELECTED != 0;
                            let off = d.item_state & ODS_DISABLED != 0;
                            let fill = CreateSolidBrush(if off { rgb(60, 56, 52) } else if down { rgb(120, 14, 10) } else { rgb(168, 24, 16) });
                            FillRect(d.hdc, &d.rc, fill);
                            DeleteObject(fill);
                            let edge = CreateSolidBrush(if d.item_state & ODS_FOCUS != 0 { rgb(255, 214, 150) } else { rgb(30, 10, 8) });
                            FrameRect(d.hdc, &d.rc, edge);
                            let inner = Rect { left: d.rc.left + 1, top: d.rc.top + 1, right: d.rc.right - 1, bottom: d.rc.bottom - 1 };
                            FrameRect(d.hdc, &inner, edge);
                            DeleteObject(edge);
                            SetBkMode(d.hdc, 1);
                            let nudge = if down { 1 } else { 0 };
                            text(d.hdc, st.font_big, if off { rgb(140, 134, 126) } else { rgb(250, 240, 220) }, "PLAY",
                                 d.rc.left + nudge, d.rc.top + nudge, d.rc.right - d.rc.left, d.rc.bottom - d.rc.top,
                                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                        }
                    });
                    return 1;
                }
                0
            }
            WM_COMMAND => {
                let id = w & 0xFFFF;
                let code = (w >> 16) & 0xFFFF;
                if id == ID_PLAY || id == IDOK {
                    let started = STATE.with(|s| {
                        let mut b = s.borrow_mut();
                        match b.as_mut() {
                            Some(st) if st.can_play => {
                                read_rows(st);
                                st.opts.save(&st.cfg);
                                launch(&st.root, &st.opts)
                            }
                            _ => false,
                        }
                    });
                    if started {
                        DestroyWindow(h);
                    } else {
                        let t = wide("The game could not be started. Is twistedmetal\\build-rust\\twistedmetal.exe there?");
                        let c = wide("Twisted Metal");
                        MessageBoxW(h, t.as_ptr(), c.as_ptr(), 0x30);
                    }
                } else if id == IDCANCEL {
                    DestroyWindow(h);
                } else if (ID_FIRST_ROW..ID_FIRST_ROW + 5).contains(&id) && code == 0 {
                    // a click on the left third steps back, anywhere else (and the space bar) forward
                    let button = l as Hwnd;
                    let mut p = Point { x: 0, y: 0 };
                    let mut r = Rect::default();
                    GetCursorPos(&mut p);
                    ScreenToClient(button, &mut p);
                    GetClientRect(button, &mut r);
                    let inside = p.x >= 0 && p.y >= 0 && p.x < r.right && p.y < r.bottom;
                    step_row(id - ID_FIRST_ROW, if inside && p.x < r.right / 3 { -1 } else { 1 });
                }
                0
            }
            WM_TIMER => {
                // A controller works the launcher too: up/down pick, left/right change, A (or Start) plays, B closes.
                if GetForegroundWindow() != h { return 0; }
                let mut xs = XInputState::default();
                let mut now = 0u16;
                for user in 0..4 {
                    if XInputGetState(user, &mut xs) == 0 {
                        now = xs.pad.buttons;
                        if xs.pad.ly > 16000 { now |= PAD_UP; }
                        if xs.pad.ly < -16000 { now |= PAD_DOWN; }
                        if xs.pad.lx < -16000 { now |= PAD_LEFT; }
                        if xs.pad.lx > 16000 { now |= PAD_RIGHT; }
                        break;
                    }
                }
                let (pressed, order) = STATE.with(|s| {
                    let mut b = s.borrow_mut();
                    match b.as_mut() {
                        Some(st) => {
                            let p = now & !st.pad_was;
                            st.pad_was = now;
                            (p, [st.rows[0], st.rows[1], st.rows[2], st.rows[3], st.rows[4], st.play])
                        }
                        None => (0, [0; 6]),
                    }
                });
                if pressed == 0 { return 0; }
                let at = order.iter().position(|&c| c == GetFocus()).unwrap_or(5);
                if pressed & PAD_UP != 0 { SetFocus(order[(at + 5) % 6]); }
                if pressed & PAD_DOWN != 0 { SetFocus(order[(at + 1) % 6]); }
                if at < 5 {
                    if pressed & PAD_LEFT != 0 { step_row(at, -1); }
                    if pressed & (PAD_RIGHT | PAD_A) != 0 { step_row(at, 1); }
                } else if pressed & PAD_A != 0 {
                    SendMessageW(h, WM_COMMAND, ID_PLAY, 0);
                    return 0;
                }
                if pressed & PAD_START != 0 { SendMessageW(h, WM_COMMAND, ID_PLAY, 0); return 0; }
                if pressed & PAD_B != 0 { DestroyWindow(h); }
                0
            }
            WM_KEYDOWN if w == 0x1B => { DestroyWindow(h); 0 }
            WM_CLOSE => { DestroyWindow(h); 0 }
            WM_DESTROY => { PostQuitMessage(0); 0 }
            _ => DefWindowProcW(h, m, w, l),
        }
    }

    pub fn run(root: PathBuf, cfg: PathBuf) {
        unsafe {
            SetProcessDPIAware();
            let mut token = 0usize;
            let input = GdiplusStartupInput { version: 1, debug_callback: 0, no_background_thread: 0, no_external_codecs: 0 };
            GdiplusStartup(&mut token, &input, null_mut());

            let instance = GetModuleHandleW(null());
            let class = wide("TwistedMetalLauncher");
            let wc = WndClassExW {
                size: std::mem::size_of::<WndClassExW>() as u32, style: 0, wndproc,
                cls_extra: 0, wnd_extra: 0, instance, icon: 0,
                cursor: LoadCursorW(0, 32512 as *const u16), background: 0,
                menu_name: null(), class_name: class.as_ptr(), icon_small: 0,
            };
            RegisterClassExW(&wc);

            let screen_dc = GetDC(0);
            let dpi = GetDeviceCaps(screen_dc, 88).max(96);     // LOGPIXELSX
            ReleaseDC(0, screen_dc);
            let scale = dpi as f32 / 96.0;
            let (cw, ch) = (px(scale, 960), px(scale, 540));
            let style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
            let mut r = Rect { left: 0, top: 0, right: cw, bottom: ch };
            AdjustWindowRectEx(&mut r, style, 0, 0);
            let (ww, wh) = (r.right - r.left, r.bottom - r.top);
            let (sx, sy) = (GetSystemMetrics(0), GetSystemMetrics(1));
            let title = wide("Twisted Metal");
            let window = CreateWindowExW(0, class.as_ptr(), title.as_ptr(), style, (sx - ww) / 2, (sy - wh) / 2, ww, wh,
                                         0, 0, instance, null_mut());
            if window == 0 { return; }

            let face = wide("Segoe UI");
            let impact = wide("Impact");
            let font = CreateFontW(-px(scale, 19), 0, 0, 0, 600, 0, 0, 0, 1, 0, 0, 5, 0, face.as_ptr());
            let font_small = CreateFontW(-px(scale, 13), 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, face.as_ptr());
            let font_value = CreateFontW(-px(scale, 16), 0, 0, 0, 600, 0, 0, 0, 1, 0, 0, 5, 0, face.as_ptr());
            let font_big = CreateFontW(-px(scale, 44), 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, impact.as_ptr());

            let opts = Opts::load(&cfg);
            let have_game = game_exe(&root, false).is_some();
            let have_disc = root.join("game").join("disc").join("PS3_GAME").join("USRDIR").exists();
            let status = if !have_game {
                "The game is not built yet (twistedmetal\\build-rust\\twistedmetal.exe is missing).".to_string()
            } else if !have_disc {
                "The disc dump is missing (game\\disc\\PS3_GAME).".to_string()
            } else {
                "Keyboard, mouse or controller.  Left and right change an option.  Enter / A plays.".to_string()
            };

            let button_class = wide("BUTTON");
            let mut rows = [0isize; 5];
            let mut sel = [opts.window as usize, (opts.scale - 1) as usize, opts.sync as usize, opts.aa as usize, opts.effects as usize];
            for (i, row) in ROWS.iter().enumerate() {
                sel[i] = sel[i].min(row.items.len() - 1);
                rows[i] = CreateWindowExW(0, button_class.as_ptr(), null(),
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                          px(scale, 210), px(scale, 204 + 58 * i as i32), px(scale, 330), px(scale, 30),
                                          window, (ID_FIRST_ROW + i) as isize, instance, null_mut());
            }
            let play_text = wide("PLAY");
            let play = CreateWindowExW(0, button_class.as_ptr(), play_text.as_ptr(),
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                       px(scale, 612), px(scale, 424), px(scale, 310), px(scale, 80),
                                       window, ID_PLAY as isize, instance, null_mut());
            let can_play = have_game && have_disc;
            if !can_play { EnableWindow(play, 0); }

            // the window's icon: Calypso's (resource 1, branding\calypso.ico, linked in by build.rs); the
            // emblem from the disc when the exe was built without it
            let big = LoadImageW(instance, 1 as *const u16, 1, 32, 32, 0);
            let small = LoadImageW(instance, 1 as *const u16, 1, 16, 16, 0);
            if big != 0 { SendMessageW(window, WM_SETICON, 1, big); }
            if small != 0 { SendMessageW(window, WM_SETICON, 0, small); }
            if big == 0 {
                let emblem = wide(&root.join("game").join("disc").join("PS3_GAME").join("PIC2.PNG").to_string_lossy());
                let mut bitmap: *mut u8 = null_mut();
                let mut icon: Handle = 0;
                if GdipCreateBitmapFromFile(emblem.as_ptr(), &mut bitmap) == 0 && !bitmap.is_null() {
                    if GdipCreateHICONFromBitmap(bitmap, &mut icon) == 0 && icon != 0 {
                        SendMessageW(window, WM_SETICON, 1, icon);
                        SendMessageW(window, WM_SETICON, 0, icon);
                    }
                    GdipDisposeImage(bitmap);
                }
            }
            let mut st = State { root, cfg, opts, scale, back: 0, rows, sel, play, font, font_value, font_small, font_big, can_play, status, pad_was: 0xFFFF };
            st.back = paint_background(&st, window, cw, ch);
            let play_button = st.play;
            STATE.with(|s| *s.borrow_mut() = Some(st));

            ShowWindow(window, 5);
            UpdateWindow(window);
            SetTimer(window, 1, 33, 0);
            SetFocus(play_button);
            let mut msg: Msg = std::mem::zeroed();
            while GetMessageW(&mut msg, 0, 0, 0) > 0 {
                // left and right change the option that has the focus
                if msg.message == WM_KEYDOWN && (msg.wparam == VK_LEFT || msg.wparam == VK_RIGHT) {
                    if let Some(row) = rows.iter().position(|&h| h == msg.hwnd) {
                        step_row(row, if msg.wparam == VK_LEFT { -1 } else { 1 });
                        continue;
                    }
                }
                // Enter is PLAY wherever the focus is (a focused selector would take it as a click)
                if msg.message == WM_KEYDOWN && msg.wparam == 0x0D {
                    SendMessageW(window, WM_COMMAND, ID_PLAY, 0);
                    continue;
                }
                if IsDialogMessageW(window, &mut msg) == 0 {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
            }
        }
    }
}
