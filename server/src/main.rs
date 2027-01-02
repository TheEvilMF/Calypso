// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! calypso-server: shows the players of Calypso's online matches to each other and brings them together. No match goes through here.
//!
//! The title's LAN mode runs over a network of all players, 10.77.0.0/16 (the game's side: ps3recomp/libs/network/np_vlan.c). This server
//! * lets in who has the right version, and gives everybody an address in that network;
//! * keeps what every host says about his room, and gives the list of them to whoever looks for one;
//! * brings two players together who want to talk (LAN_MEET): each hears where the other can be reached (LAN_PEER) and a secret for the two of them. From then on they talk directly.
//! If it goes away, matches go on. After a restart everybody comes back and gets the address he had. In the folder `--keep` lies what is known of those who are banned and, once names are switched on, the
//! register of names: that one cannot be made again.
//!
//!   calypso-server [--port 36100] [--bind ADDRESS]... [--version V | --version-file FILE] [--banned-file FILE] [--names-file FILE] [--files-file FILE] [--reports-file FILE] [--showcase-file FILE] [--keep FOLDER]
//!   calypso-server --check HOST[:PORT] [--version V | --version-file FILE]      is one there, over TCP and UDP?
//!
//! showcase.rs, shelf.rs, looks.rs: the players' paint jobs for the page in the launcher, in threads of their own.
//! wire.rs: the frames. banned.rs: who is kept out. names.rs: one PC, one name. honors.rs: auras, and names in colors. files.rs: whose game is changed. reports.rs: who did what nobody can do. players.rs: what is decided. net.rs: the sockets. sys.rs, sha.rs: what the standard library
//! lacks.

mod banned;
mod check;
mod files;
mod honors;
mod log;
mod looks;
mod names;
mod net;
mod players;
mod reports;
mod sha;
mod shelf;
mod showcase;
mod sys;
#[cfg(test)]
mod tests;
mod wire;

fn main() {
    let (mut port, mut bind, mut version, mut host, mut banned, mut keep) = (36100, vec![], net::Version::default(), None, None, None);
    let (mut names, mut files, mut reports) = (None, None, None);
    let mut showcase = None;
    let stop = |code: i32, s: &str| -> ! { eprintln!("{s}"); std::process::exit(code) };
    let usage = "calypso-server [--port 36100] [--bind ADDRESS]... [--version V | --version-file FILE] [--banned-file FILE] [--names-file FILE] [--files-file FILE] [--reports-file FILE] [--showcase-file FILE] [--keep FOLDER]\ncalypso-server --check HOST[:PORT] [--version V | --version-file FILE]";
    let mut a = std::env::args().skip(1);
    while let Some(k) = a.next() {
        let v = a.next().filter(|v| !v.is_empty()).unwrap_or_else(|| stop(2, usage));
        match k.as_str() {
            "--port" => port = v.parse().unwrap_or_else(|_| stop(2, usage)),
            "--bind" => bind.push(v.parse().unwrap_or_else(|_| stop(2, usage))),
            "--version" => version.fixed = Some(v),
            "--version-file" => version.file = Some(v.into()),
            "--banned-file" => banned = Some(v.into()),
            "--names-file" => names = Some(v.into()),
            "--files-file" => files = Some(v.into()),
            "--reports-file" => reports = Some(v.into()),
            "--showcase-file" => showcase = Some(v.into()),
            "--keep" => keep = Some(v.into()),
            "--check" => host = Some(v),
            _ => stop(2, usage),
        }
    }
    let file = version.file.clone();
    let wanted = version.wanted(std::time::Instant::now()).map(str::to_string);
    if wanted.as_deref() == Some("") { stop(1, &format!("there is no version in {}", file.unwrap_or_default().display())); }
    if let Some(h) = host { match check::check(&h, port, wanted) { Ok(s) => return println!("{s}"), Err(s) => stop(1, &s) } }
    let mut n = net::Net::open(port, &bind, version).unwrap_or_else(|e| stop(1, &format!("port {port}: {e}")));
    log::start();
    log::log(&format!("calypso-server {} is listening on port {port}, for {}", env!("CARGO_PKG_VERSION"), wanted.map_or("every version of the game".into(), |v| format!("version {v} of the game"))));
    n.ban(banned, keep.clone());
    n.names(names, keep.clone());
    n.reports(reports, keep.clone());
    n.showcase(showcase, keep);
    n.files(files);
    n.run()
}
