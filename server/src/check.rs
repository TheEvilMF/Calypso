// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! `--check`: is a server there, and does it answer? Goes the way of a player up to the point where he would get an address, so nobody sees it.

use crate::wire::*;
use std::io::{Read, Write};
use std::net::{Ipv4Addr, Ipv6Addr, SocketAddr, TcpStream, ToSocketAddrs, UdpSocket};
use std::time::{Duration, Instant};

pub fn check(host: &str, port: u16, version: Option<String>) -> Result<String, String> {
    let host = host.trim();
    let at = if host.contains(':') && host.parse::<std::net::Ipv6Addr>().is_err() { host.to_socket_addrs() } else { (host, port).to_socket_addrs() };
    let at = at.map_err(|e| format!("{host}: {e}"))?.next().ok_or("no such address")?;
    let mut version = version.unwrap_or_default();
    for again in [true, false] {
        let t = Instant::now();
        let mut s = TcpStream::connect_timeout(&at, Duration::from_secs(5)).map_err(|e| format!("{at}, TCP: {e}"))?;
        let ms = t.elapsed().as_millis();
        let _ = s.set_read_timeout(Some(Duration::from_secs(5)));
        let mut name = [0; 16];
        let n = format!("check-{}", std::process::id() % 1_000_000);
        name[..n.len()].copy_from_slice(n.as_bytes());
        let hello = Out::default().raw(b"CHECK\0\0\0\0\0\0\0").raw(&name).u16(0).blob(version.as_bytes()).u8(0).u8(2);      // a PC that says nothing about itself, in the way of the games since 1.1.8
        let (kind, body) = s.write_all(&reply(HELLO, 1, &hello)).and_then(|_| read(&mut s)).map_err(|e| format!("{at}, TCP: connected, but no answer: {e}"))?;
        let mut b = In(&body);
        b.u32();
        if kind == REFUSED {
            let code = b.u32().unwrap_or(0);
            if code == E_VERSION && again { version = String::from_utf8_lossy(b.blob().unwrap_or_default()).into_owned(); continue; }
            return Err(format!("{at}, TCP: refused with code {code}"));
        }
        let (Some(id), Some(_), Some(token)) = (b.u32(), b.u32(), b.u32()) else { return Err(format!("{at}, TCP: a strange answer ({kind:#x})")) };
        let any = if at.ip().is_loopback() { SocketAddr::new(at.ip(), 0) } else if at.is_ipv4() { (Ipv4Addr::UNSPECIFIED, 0).into() } else { (Ipv6Addr::UNSPECIFIED, 0).into() };
        let u = UdpSocket::bind(any).and_then(|u| { u.connect(at)?; u.set_read_timeout(Some(Duration::from_millis(500)))?; Ok(u) }).map_err(|e| format!("UDP: {e}"))?;
        for _ in 0..8 {
            let _ = u.send(&Out::default().raw(MAGIC).u8(PROBE).u32(id).u32(token).raw(&[0; 4]).0);
            let mut b = [0; 64];
            let Ok(n) = u.recv(&mut b) else { continue };
            let mut b = In(&b[..n]);
            if b.take(4) != Some(&MAGIC[..]) || b.u8() != Some(PROBE_ACK) { continue; }
            let ip = if n >= 23 { b.ip6().map(|a| format!("[{a}]")) } else { b.ip4().map(|a| a.to_string()) };
            let wants = if version.is_empty() { "any version".into() } else { format!("version {version}") };
            return Ok(format!("{at} answers: TCP {ms} ms, UDP too (you are {}:{} there), {wants}", ip.unwrap_or_default(), b.u16().unwrap_or(0)));
        }
        return Err(format!("{at}: TCP answers after {ms} ms, UDP does not. Is the port open for UDP too?"));
    }
    Err(format!("{at} refuses the version it asks for"))
}

pub fn read(s: &mut TcpStream) -> std::io::Result<(u8, Vec<u8>)> {
    let mut h = [0u8; 3];
    s.read_exact(&mut h)?;
    let mut b = vec![0u8; u16::from_be_bytes([h[1], h[2]]) as usize];
    s.read_exact(&mut b)?;
    Ok((h[0], b))
}
