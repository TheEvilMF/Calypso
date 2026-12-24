//! The four things the standard library does not have: waiting for many sockets at once, the size of a socket's buffers, the system's random numbers, a limit that refills itself.

use std::io;
use std::time::Instant;

pub use os::PollFd;
use os::Socket;

#[cfg(unix)]
mod os {
    use std::ffi::{c_int, c_short, c_ulong, c_void};
    pub use std::os::fd::AsRawFd as Socket;
    #[repr(C)]
    pub struct PollFd { fd: c_int, events: c_short, pub revents: c_short }
    impl PollFd { pub fn new(s: &impl Socket, events: i16) -> Self { Self { fd: s.as_raw_fd(), events, revents: 0 } } }
    pub const IN: i16 = 0x001;
    pub const OUT: i16 = 0x004;
    pub const BUFFERS: (c_int, c_int, c_int) = (1, 7, 8);        // SOL_SOCKET, SO_SNDBUF, SO_RCVBUF
    extern "C" {
        fn poll(p: *mut PollFd, n: c_ulong, ms: c_int) -> c_int;
        fn setsockopt(s: c_int, level: c_int, name: c_int, v: *const c_void, n: u32) -> c_int;
    }
    pub fn wait(p: &mut [PollFd], ms: i32) -> i32 { unsafe { poll(p.as_mut_ptr(), p.len() as c_ulong, ms) } }
    pub fn set(s: &impl Socket, name: c_int, v: c_int) -> i32 { unsafe { setsockopt(s.as_raw_fd(), BUFFERS.0, name, (&v as *const c_int).cast(), 4) } }

    pub struct Source(std::fs::File);
    impl Source {
        pub fn open() -> std::io::Result<Self> { std::fs::File::open("/dev/urandom").map(Self) }
        pub fn fill(&mut self, b: &mut [u8]) -> std::io::Result<()> { std::io::Read::read_exact(&mut self.0, b) }
    }
}

#[cfg(windows)]
mod os {
    use std::ffi::{c_int, c_short, c_void};
    pub use std::os::windows::io::AsRawSocket as Socket;
    #[repr(C)]
    pub struct PollFd { fd: usize, events: c_short, pub revents: c_short }
    impl PollFd { pub fn new(s: &impl Socket, events: i16) -> Self { Self { fd: s.as_raw_socket() as usize, events, revents: 0 } } }
    pub const IN: i16 = 0x300;
    pub const OUT: i16 = 0x010;
    pub const BUFFERS: (c_int, c_int, c_int) = (0xFFFF, 0x1001, 0x1002);
    #[link(name = "ws2_32")]
    extern "system" {
        fn WSAPoll(p: *mut PollFd, n: u32, ms: c_int) -> c_int;
        fn setsockopt(s: usize, level: c_int, name: c_int, v: *const c_void, n: c_int) -> c_int;
    }
    #[link(name = "bcrypt")]
    extern "system" { fn BCryptGenRandom(alg: *mut c_void, b: *mut u8, n: u32, flags: u32) -> i32; }
    pub fn wait(p: &mut [PollFd], ms: i32) -> i32 { unsafe { WSAPoll(p.as_mut_ptr(), p.len() as u32, ms) } }
    pub fn set(s: &impl Socket, name: c_int, v: c_int) -> i32 { unsafe { setsockopt(s.as_raw_socket() as usize, BUFFERS.0, name, (&v as *const c_int).cast(), 4) } }

    pub struct Source;
    impl Source {
        pub fn open() -> std::io::Result<Self> { Ok(Self) }
        pub fn fill(&mut self, b: &mut [u8]) -> std::io::Result<()> {
            let r = unsafe { BCryptGenRandom(std::ptr::null_mut(), b.as_mut_ptr(), b.len() as u32, 2) };      // 2: the system's own generator
            if r == 0 { Ok(()) } else { Err(std::io::Error::other(format!("BCryptGenRandom {r:#x}"))) }
        }
    }
}

pub const IN: i16 = os::IN;
pub const OUT: i16 = os::OUT;

/// Waits until something can be done with one of the sockets, at most so many milliseconds; `revents` says what.
pub fn poll(p: &mut [PollFd], ms: i32) {
    if os::wait(p, ms) < 0 {
        // a signal came between, or too many sockets for the system: nothing is known now, and no loop that runs hot over it
        for f in p { f.revents = 0; }
        std::thread::sleep(std::time::Duration::from_millis(5));
    }
}

/// What the system keeps for a socket at most, each way. Connections take it over from the listening socket.
pub fn buffers(s: &impl Socket, send: i32, receive: i32) { os::set(s, os::BUFFERS.1, send); os::set(s, os::BUFFERS.2, receive); }

/// The system's random numbers, fetched a page at a time.
pub struct Random { from: os::Source, page: [u8; 1024], at: usize }
impl Random {
    pub fn open() -> io::Result<Self> {
        let mut r = Self { from: os::Source::open()?, page: [0; 1024], at: 0 };
        r.from.fill(&mut r.page)?;
        Ok(r)
    }
    pub fn bytes<const N: usize>(&mut self) -> [u8; N] {
        if self.page.len() - self.at < N {
            // cannot happen after open() worked; if it does, no secret is better than a bad one
            if let Err(e) = self.from.fill(&mut self.page) { eprintln!("no random numbers from the system: {e}"); std::process::exit(1); }
            self.at = 0;
        }
        let mut b = [0; N];
        let used = &mut self.page[self.at..self.at + N];
        b.copy_from_slice(used);
        used.fill(0);
        self.at += N;
        b
    }
    pub fn u32(&mut self) -> u32 { u32::from_be_bytes(self.bytes()) }
}

/// So many at once, then so many a second.
#[derive(Clone)]
pub struct Bucket { pub left: f64, most: f64, rate: f64, at: Instant }
impl Bucket {
    pub fn new(now: Instant, most: f64, rate: f64) -> Self { Self { left: most, most, rate, at: now } }
    pub fn fill(&mut self, now: Instant) {
        self.left = (self.left + now.saturating_duration_since(self.at).as_secs_f64() * self.rate).min(self.most);
        self.at = now;
    }
    pub fn take(&mut self, now: Instant, n: f64) -> bool {
        self.fill(now);
        let ok = self.left >= n;
        if ok { self.left -= n; }
        ok
    }
}
