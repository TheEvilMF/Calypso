// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The C side of `cdz`: five functions, the only unsafe lines. Header: calypso_designs.h.
use std::panic::catch_unwind;

#[repr(C)]
pub struct Pics { vehicle: u16, sheets: u8, look: [u8; 16], w: u32, fw: u32, colour: *mut u8, colour_len: u32, finish: *mut u8, finish_len: u32 }

unsafe fn bytes<'a>(d: *const u8, n: u32) -> &'a [u8] { if d.is_null() { &[] } else { std::slice::from_raw_parts(d, n as usize) } }
/// A mistake in the reader must not take the game with it, and has nothing to say on the console.
fn calm<T>(f: impl FnOnce() -> Option<T> + std::panic::UnwindSafe) -> Option<T> {
    static ONCE: std::sync::Once = std::sync::Once::new();
    ONCE.call_once(|| std::panic::set_hook(Box::new(|_| {})));
    catch_unwind(f).ok().flatten()
}
fn hand_out(v: Vec<u8>) -> (*mut u8, u32) { let b = v.into_boxed_slice(); let n = b.len() as u32; (Box::into_raw(b) as *mut u8, n) }
/// Without the first level of every sheet: half the size on the card.
fn half(v: Vec<u8>, w: usize, sheets: usize) -> Vec<u8> { let one = v.len() / sheets; v.chunks_exact(one).flat_map(|s| s[w * w..].iter().copied()).collect() }

/// 1 = the head and the lengths are right; the car it is for and its name (16 bytes). A few ms.
#[no_mangle]
pub unsafe extern "C" fn cdz_check(d: *const u8, n: u32, vehicle: *mut u16, name: *mut u8) -> i32 {
    let d = bytes(d, n);
    match calm(|| cdz::open(d).ok().map(|g| (g.vehicle, cdz::id(d)))) {
        Some((v, id)) => { *vehicle = v; std::ptr::copy_nonoverlapping(id.as_ptr(), name, 16); 1 }
        None => 0,
    }
}
/// 1 = the two pictures for the graphics card (BC7, all mips, sheet after sheet). half: 1024 instead of 2048. About half a second.
#[no_mangle]
pub unsafe extern "C" fn cdz_pictures(d: *const u8, n: u32, small: i32, out: *mut Pics) -> i32 {
    let d = bytes(d, n);
    let r = calm(|| {
        let g = cdz::open(d).ok()?;
        let mut t = cdz::textures(&g).ok()?;
        if small != 0 { t.colour = half(t.colour, t.w, t.sheets); t.w /= 2; t.finish = if t.fw > 4 { t.fw /= 2; half(t.finish, t.fw * 2, t.fsheets) } else { t.finish }; }
        Some((g.vehicle, g.look, t))
    });
    let Some((vehicle, look, t)) = r else { return 0 };
    let (sheets, w, fw) = (t.sheets as u8, t.w as u32, t.fw as u32);
    let (colour, colour_len) = hand_out(t.colour); let (finish, finish_len) = hand_out(t.finish);
    out.write(Pics { vehicle, sheets, look, w, fw, colour, colour_len, finish, finish_len });
    1
}
/// 1 = a ready coat of pearl or colour shift for this car as a design file, made from its two paint files (coat.rs). colours: 3 x r, g, b. A third of a second.
#[no_mangle]
pub unsafe extern "C" fn cdz_coat(colr: *const u8, nc: u32, prot: *const u8, np: u32, vehicle: u16, pearl: i32, colours: *const u8, file: *mut *mut u8, len: *mut u32) -> i32 {
    let (c, p) = (bytes(colr, nc), bytes(prot, np)); let k: [u8; 9] = std::array::from_fn(|i| *colours.add(i));
    let paint = cdz::coat::Paint { pearl: pearl != 0, colour: [[k[0], k[1], k[2]], [k[3], k[4], k[5]], [k[6], k[7], k[8]]] };
    match calm(|| cdz::coat::coat(c, p, vehicle, &paint)) { Some(f) => { let (d, n) = hand_out(f); *file = d; *len = n; 1 } None => 0 }
}
#[no_mangle]
pub unsafe extern "C" fn cdz_free_file(d: *mut u8, n: u32) { if !d.is_null() { drop(Box::from_raw(std::ptr::slice_from_raw_parts_mut(d, n as usize))); } }
#[no_mangle]
pub unsafe extern "C" fn cdz_free(p: *mut Pics) {
    let p = &mut *p;
    for (b, n) in [(&mut p.colour, p.colour_len), (&mut p.finish, p.finish_len)] { if !b.is_null() { drop(Box::from_raw(std::ptr::slice_from_raw_parts_mut(*b, n as usize))); *b = std::ptr::null_mut(); } }
}
