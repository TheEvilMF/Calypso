// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! This program as the Rust compiler. rustc.exe is a few lines around one library, rustc_driver-*.dll; so are these. What they add is this program's manifest: the
//! newer Windows heap. The compiler asks for memory all the time, on many threads, and with the old heap half of its time goes into that (build.md: 13 -> 7 minutes).
//!
//! CALYPSO_MAKER=rustc turns this program into the compiler, an environment variable because every argument belongs to rustc. CALYPSO_RUSTC is the folder with
//! bin\rustc_driver-*.dll in it; rustc finds its own library by the place of that file. tools/build_rust.bat hands it to cargo as RUSTC the same way.
use std::{ffi::{c_void, CStr, OsStr}, os::windows::ffi::OsStrExt, path::Path};

#[link(name = "kernel32")]
extern "system" {
    fn LoadLibraryExW(name: *const u16, file: *mut c_void, flags: u32) -> *const u8;
}

pub fn wanted() -> bool { std::env::var_os("CALYPSO_MAKER").is_some_and(|v| v == "rustc") }

pub fn run() -> ! {
    let home = std::env::var_os("CALYPSO_RUSTC").unwrap_or_else(|| crate::end(7, "CALYPSO_RUSTC is not set"));
    let bin = Path::new(&home).join("bin");
    let dll = std::fs::read_dir(&bin).ok().into_iter().flatten().flatten().find(|e| { let n = e.file_name(); let n = n.to_string_lossy(); n.starts_with("rustc_driver-") && n.ends_with(".dll") }).map(|e| e.path());
    let Some(dll) = dll else { crate::end(6, &format!("no rustc_driver in {}", bin.display())) };
    let w: Vec<u16> = OsStr::new(&dll).encode_wide().chain([0]).collect();
    let m = unsafe { LoadLibraryExW(w.as_ptr(), std::ptr::null_mut(), 8) };        // LOAD_WITH_ALTERED_SEARCH_PATH
    if m.is_null() { crate::end(6, &format!("{} cannot be loaded: {}", dll.display(), std::io::Error::last_os_error())) }
    // its entry point has a name with the compiler's own numbers in it: found by its end
    let main = unsafe {
        let u32at = |o: usize| (m.add(o) as *const u32).read_unaligned() as usize;
        let e = u32at(u32at(60) + 136); let (n, funcs, names, ords) = (u32at(e + 24), u32at(e + 28), u32at(e + 32), u32at(e + 36));
        (0..n).find(|i| CStr::from_ptr(m.add(u32at(names + 4 * i)) as *const _).to_bytes().ends_with(b"rustc_driver_impl4main")).map(|i| m.add(u32at(funcs + 4 * (m.add(ords + 2 * i) as *const u16).read_unaligned() as usize)))
    };
    let Some(main) = main else { crate::end(7, &format!("{} has no entry point", dll.display())) };
    std::process::exit(unsafe { std::mem::transmute::<*const u8, extern "C" fn() -> i32>(main)() })
}
