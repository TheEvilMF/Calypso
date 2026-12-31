// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The few calls into Windows that the standard library does not have.

#[link(name = "bcrypt")]
extern "system" { fn BCryptHash(alg: usize, key: *const u8, nkey: u32, d: *const u8, n: u32, out: *mut u8, nout: u32) -> i32; }

fn hash<const N: usize>(alg: usize, d: &[u8]) -> [u8; N] {
    let mut o = [0u8; N];
    // (one call takes 32 bits of length: nothing here is that long)
    let r = unsafe { BCryptHash(alg, std::ptr::null(), 0, d.as_ptr(), d.len() as u32, o.as_mut_ptr(), N as u32) };
    if r != 0 || d.len() > u32::MAX as usize { crate::end(7, &format!("Windows cannot make a checksum ({r:x})")) }
    o
}
pub fn sha256(d: &[u8]) -> [u8; 32] { hash(0x41, d) }

pub fn hex(b: &[u8]) -> String { b.iter().map(|x| format!("{x:02x}")).collect() }

/// One checksum for a big block: over the checksums of its 4 MB pieces, made on several threads.
pub fn sha256_wide(d: &[u8]) -> [u8; 32] {
    let parts: Vec<&[u8]> = d.chunks(4 << 20).collect(); let mut sums = vec![[0u8; 32]; parts.len()];
    let next = std::sync::atomic::AtomicUsize::new(0); let out = std::sync::Mutex::new(&mut sums);
    let n = std::thread::available_parallelism().map_or(4, |n| n.get()).min(8).min(parts.len().max(1));
    std::thread::scope(|s| for _ in 0..n { s.spawn(|| loop {
        let i = next.fetch_add(1, std::sync::atomic::Ordering::Relaxed); if i >= parts.len() { break; }
        let h = sha256(parts[i]); out.lock().unwrap()[i] = h;
    }); });
    sha256(&sums.concat())
}
