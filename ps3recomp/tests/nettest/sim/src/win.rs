// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The few calls of Windows the standard library has no name for.
use std::net::{Ipv4Addr, TcpStream};
use std::os::windows::io::{AsRawSocket, FromRawSocket};

#[repr(C)]
struct In { family: u16, port: u16, ip: [u8; 4], zero: [u8; 8] }
#[link(name = "ws2_32")]
extern "system" {
    fn socket(af: i32, kind: i32, proto: i32) -> usize;
    fn bind(s: usize, a: *const In, n: i32) -> i32;
    fn connect(s: usize, a: *const In, n: i32) -> i32;
    fn setsockopt(s: usize, level: i32, name: i32, v: *const i32, n: i32) -> i32;
    fn WSAIoctl(s: usize, code: u32, i: *const u32, il: u32, o: *mut u32, ol: u32, got: *mut u32, ov: usize, done: usize) -> i32;
}
#[link(name = "kernel32")]
extern "system" {
    fn QueryPerformanceCounter(t: *mut i64) -> i32;
    fn QueryPerformanceFrequency(t: *mut i64) -> i32;
    fn GetCurrentThread() -> isize;
    fn SetThreadPriority(h: isize, p: i32) -> i32;
    fn GetCurrentProcess() -> isize;
    fn SetPriorityClass(h: isize, c: u32) -> i32;
    fn CreateWaitableTimerExW(a: usize, name: usize, flags: u32, access: u32) -> isize;
    fn SetWaitableTimer(h: isize, due: *const i64, every: i32, f: usize, arg: usize, resume: i32) -> i32;
    fn WaitForSingleObject(h: isize, ms: u32) -> u32;
}
#[link(name = "winmm")]
extern "system" { fn timeBeginPeriod(ms: u32) -> u32; }

/// The clock all programs on this PC share (the players stamp their packets with it).
pub fn ticks() -> i64 { let mut t = 0; unsafe { QueryPerformanceCounter(&mut t) }; t }
pub fn ticks_a_second() -> i64 { let mut t = 0; unsafe { QueryPerformanceFrequency(&mut t) }; t }

pub fn setup() { unsafe { timeBeginPeriod(1); SetPriorityClass(GetCurrentProcess(), 0x80); } }     // HIGH_PRIORITY_CLASS: what we add to a delay must stay small on a busy PC too
/// 2: before most others, 15: before everything.
pub fn thread_priority(p: i32) { unsafe { SetThreadPriority(GetCurrentThread(), p); } }

/// Waits, to about half a millisecond, without using the processor.
pub struct Nap(isize);
impl Nap {
    pub fn new() -> Self { Self(unsafe { CreateWaitableTimerExW(0, 0, 2, 0x1F_0003) }) }           // 2: high resolution, Windows 10 1803
    pub fn nap(&self, ms: f64) {
        let due = -(ms * 1e4) as i64;
        if unsafe { SetWaitableTimer(self.0, &due, 0, 0, 0, 0) } != 0 { unsafe { WaitForSingleObject(self.0, 50) }; } else { std::thread::sleep(std::time::Duration::from_millis(1)); }
    }
}

/// Room for bursts, and no error on this socket because a player it sent to has gone.
pub fn tune(s: &impl AsRawSocket) {
    let (s, big, off, mut n) = (s.as_raw_socket() as usize, 4 << 20, 0u32, 0u32);
    unsafe {
        for name in [0x1001, 0x1002] { setsockopt(s, 0xFFFF, name, &big, 4); }                     // SO_SNDBUF, SO_RCVBUF
        WSAIoctl(s, 0x9800_000C, &off, 4, std::ptr::null_mut(), 0, &mut n, 0, 0);                   // SIO_UDP_CONNRESET
    }
}

/// A connection that leaves from an address of our choice.
pub fn connect_from(from: Ipv4Addr, to: (Ipv4Addr, u16)) -> std::io::Result<TcpStream> {
    let at = |ip: Ipv4Addr, port: u16| In { family: 2, port: port.to_be(), ip: ip.octets(), zero: [0; 8] };
    unsafe {
        let s = socket(2, 1, 0);
        if s == usize::MAX { return Err(std::io::Error::last_os_error()); }
        let t = TcpStream::from_raw_socket(s as _);
        if bind(s, &at(from, 0), 16) != 0 || connect(s, &at(to.0, to.1), 16) != 0 { return Err(std::io::Error::last_os_error()); }
        Ok(t)
    }
}
