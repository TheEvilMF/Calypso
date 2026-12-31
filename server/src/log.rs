// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Lines for whoever looks after the server. A thread of its own writes them: a full disk or a log reader that hangs must not hold up the players.

use crate::sys::Bucket;
use std::io::Write;
use std::sync::mpsc::{sync_channel, SyncSender};
use std::sync::OnceLock;
use std::time::{Instant, SystemTime, UNIX_EPOCH};

static TO: OnceLock<SyncSender<String>> = OnceLock::new();

/// Whoever comes and goes all the time writes a line each time, and what is kept of the log is not much (deploy/compose.yml): nobody may wash the last days out of it. So many lines at once (everybody comes
/// back after a restart, and leaves), then so many a second; what is left out is counted.
const LINES: (f64, f64) = (4000.0, 1.0);
pub struct Few { has: Bucket, less: u32 }
impl Few {
    pub fn new(now: Instant) -> Self { Self { has: Bucket::new(now, LINES.0, LINES.1), less: 0 } }
    /// What is written of this line.
    pub fn of(&mut self, now: Instant, l: &str) -> Option<String> {
        if !self.has.take(now, 1.0) { self.less += 1; return None; }
        let less = std::mem::take(&mut self.less);
        Some(if less > 0 { format!("({less} lines left out)\n{l}\n") } else { format!("{l}\n") })
    }
}

pub fn start() {
    let (tx, rx) = sync_channel::<String>(1000);
    if TO.set(tx).is_ok() { std::thread::spawn(move || { let mut few = Few::new(Instant::now()); for l in rx { if let Some(s) = few.of(Instant::now(), &l) { let _ = std::io::stdout().write_all(s.as_bytes()); } } }); }
}

/// What was said, for the tests.
#[cfg(test)]
pub static SAID: std::sync::Mutex<Vec<String>> = std::sync::Mutex::new(Vec::new());

pub fn log(s: &str) {
    #[cfg(test)]
    SAID.lock().unwrap().push(s.into());
    let t = SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs()) % 86400;
    if let Some(to) = TO.get() { let _ = to.try_send(format!("{:02}:{:02}:{:02} {s}", t / 3600, t / 60 % 60, t % 60)); }
}
