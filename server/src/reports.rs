// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! What the games saw in a match (MATCH_REPORT). What our own server makes of it is not on this page: whoever wants to cheat would read it, too. With this file in its place the server
//! builds and does everything else; it asks no game for a report, and one that comes all the same is thrown away.
#![allow(dead_code)]
use crate::banned::Pc;
use crate::names::Names;
use std::net::IpAddr;
use std::path::PathBuf;
use std::time::Instant;

/// Whoever sends a report, as the server knows him.
#[derive(Clone, Default)]
pub struct Sender {
    pub name: String,
    pub solid: bool,
    pub pcs: Vec<Pc>,
    pub homes: Vec<IpAddr>,
    pub changed: bool,
}

#[derive(Default)]
pub struct Reports {
    pub file: Option<PathBuf>,
    pub keep: Option<PathBuf>,
}

impl Reports {
    pub fn on(&self) -> bool { false }
    pub fn meet(&mut self, _now: Instant, _a: &str, _b: &str) {}
    pub fn take(&mut self, _now: Instant, _wall: u64, _by: Sender, _from: IpAddr, _text: &[u8], _room: impl Fn(&str) -> Option<String>) {}
    pub fn tick(&mut self, _now: Instant, _wall: u64, _names: &Names) {}
}
