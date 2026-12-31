// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The Showcase: what is let in, what is kept, and whole visits over sockets.

use super::sockets::{dial, ended, open, HOME};
use super::*;
use crate::check::read;
use crate::looks::{cdz, jpeg, tidy, BIG, SMALL};
use crate::net::Version;
use crate::sha::sha256;
use crate::shelf::*;
use std::io::Write;
use std::net::TcpStream;
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering::Relaxed};
use std::sync::Arc;
use std::thread::{sleep, spawn, JoinHandle};

/// A picture as far as anybody here looks into it: `n` bytes of rubbish between the marks of a JPEG.
pub fn picture((w, h): (u32, u32), n: usize, seed: u32) -> Vec<u8> {
    let mut o = vec![0xFF, 0xD8, 0xFF, 0xE0, 0, 4, 1, 2, 0xFF, 0xDB, 0, 3, 0, 0xFF, 0xC0, 0, 17, 8, (h >> 8) as u8, h as u8, (w >> 8) as u8, w as u8, 3, 1, 0x22, 0, 2, 0x11, 1, 3, 0x11, 1, 0xFF, 0xDA, 0, 12, 3, 1, 0, 2, 0x11, 3, 0x11, 0, 63, 0];
    let mut x = seed.wrapping_mul(2654435761) | 1;
    while o.len() + 4 < n { x ^= x << 13; x ^= x >> 17; x ^= x << 5; o.push(x as u8); if x as u8 == 0xFF { o.push(0); } }
    o.extend([0xFF, 0xD9]);
    o
}
fn bare(p: Vec<u8>) -> Vec<u8> { [&p[..2], &p[8..]].concat() }          // without the head of the program that made it
/// A paint file: colour for both sides, one plane without a picture, one with.
pub fn paint(car: u16, n: usize, seed: u32) -> Vec<u8> {
    let (a, b) = (bare(picture((1024, 2048), n, seed)), bare(picture((512, 1024), 300, seed)));
    let mut o = b"CDZ1".to_vec();
    o.extend(car.to_le_bytes());
    o.extend([2, 3, 128, 0, 175, 128, 1, 2, 3, 255, 46, 0, 0, 0, 0, 0, 0, 0]);
    for (what, value, log2, len) in [(1u8, 0u8, 10u8, a.len()), (2, 77, 0, 0), (6, 0, 9, b.len())] { o.extend([what, value, log2, 0]); o.extend((len as u32).to_le_bytes()); o.extend([0; 4]); }
    [o, a, b].concat()
}

#[test]
fn only_pictures_come_in() {
    let p = picture(BIG, 5000, 1);
    assert!(jpeg(&p, BIG, false) && !jpeg(&p, SMALL, false) && !jpeg(&p, BIG, true) && jpeg(&bare(p.clone()), BIG, true));
    for n in 0..p.len() { assert!(!jpeg(&p[..n], BIG, false), "cut off after {n}"); }
    assert!(!jpeg(&[&p[..], b"<script>"].concat(), BIG, false) && !jpeg(&[&p[..], &p[..]].concat(), BIG, false) && !jpeg(b"\x89PNG", BIG, false) && !jpeg(b"", BIG, false));
    // Exif and comments, which may say where somebody lives
    for m in [0xE1u8, 0xED, 0xFE] { let mut q = p.clone(); q[3] = m; assert!(!jpeg(&q, BIG, false)); }
    // whatever is changed in the front of it: never a crash
    for i in 0..60 { for v in 0..=255u8 { let mut q = p.clone(); q[i] = v; let _ = jpeg(&q, BIG, false); } }
}

#[test]
fn only_paint_files_come_in() {
    let p = paint(901, 9000, 1);
    assert!(cdz(&p, 901) && !cdz(&p, 902));
    for n in 0..p.len() { assert!(!cdz(&p[..n], 901), "cut off after {n}"); }
    assert!(!cdz(&[&p[..], &[0]].concat(), 901));
    let with = |i: usize, v: u8| { let mut q = p.clone(); q[i] = v; cdz(&q, 901) };
    assert!(with(8, 99) && !with(0, b'X') && !with(6, 3) && !with(6, 1) && !with(7, 0) && !with(7, 9) && !with(17, 3) && !with(17, 0x80) && !with(18, 1) && !with(24, 2) && !with(26, 11) && !with(27, 1) && !with(32, 1) && !with(28, 7));
    for i in 0..90 { for v in 0..=255u8 { let _ = with(i, v); } }
    // the ones the owner's PC has made (CALYPSO_CDZ: a folder with some)
    if let Ok(d) = std::env::var("CALYPSO_CDZ") {
        for f in std::fs::read_dir(d).unwrap().flatten() {
            let b = std::fs::read(f.path()).unwrap();
            match f.path().extension().and_then(|e| e.to_str()) {
                Some("cdz") => { let car = u16::from_le_bytes([b[4], b[5]]); println!("{:?} car {car} {} bytes: {}", f.file_name(), b.len(), cdz(&b, car)); }
                Some("jpg") => println!("{:?} {} bytes: big {}, small {}", f.file_name(), b.len(), jpeg(&b, BIG, false), jpeg(&b, SMALL, false)),
                _ => {}
            }
        }
    }
}

#[test]
fn words() {
    let t = |s: &str| tidy(s.as_bytes(), 24);
    assert_eq!(t("  Black \t\r\n Gold  ").as_deref(), Some("Black Gold"));
    assert_eq!(t("\u{202e}evil\u{200b}\u{7} \u{feff}name\u{e0041}").as_deref(), Some("evil name"));
    assert_eq!(t("Größe ❤️ 火").as_deref(), Some("Größe ❤️ 火"));
    assert_eq!(t(&format!("Z{}", "\u{301}".repeat(50))).as_deref(), Some("Z\u{301}\u{301}"));
    assert_eq!((t(""), t(" \u{200b} \u{301}"), t(&"x".repeat(25)), tidy(&[0xFF, 0xFE], 24)), (None, None, None, None));
    assert_eq!(t(&"x".repeat(24)).map(|s| s.len()), Some(24));
    assert_eq!(t("<b>&amp;</b> https://x.y").as_deref(), Some("<b>&amp;</b> https://x.y"));       // the page shows it as it is
}

// ---- the shelf -------------------------------------------------------------------------------------------------------

const T: u64 = 1_767_200_000;
fn put(s: &mut Shelf, dir: &Path, by: &str, car: u16, t: u64) -> u32 {
    let id = s.next_paint;
    let l = format!("paint {id} {t} {by} {car} open 0102030405060708090a 10 20 30 {} Paint {id}", crate::sha::hex(&sha256(&[&id.to_be_bytes()])));
    for f in files(dir, id) { std::fs::write(f, b"x").unwrap(); }
    write(s, dir, Book::Paints, &l);
    id
}
fn write(s: &mut Shelf, dir: &Path, b: Book, l: &str) { append(dir, b, &format!("{l}\n")).unwrap(); assert!(s.line(b, l), "{l}"); }
fn ids(s: &Shelf, order: u8, car: u16, me: Option<u32>) -> Vec<u32> { s.list(order, car, 0, 48, me).1.iter().map(|p| p.id).collect() }

#[test]
fn what_is_kept() {
    let b = Bans::new("shelf");
    let d = b.0.join("showcase");
    let mut s = Shelf::open(&d).unwrap();
    let (a, c, e) = (put(&mut s, &d, "Axel", 901, T), put(&mut s, &d, "Axel", 902, T + 1), put(&mut s, &d, "Mortimer", 901, T + 2));
    let (axel, mort, third) = (s.player("Axel"), s.player("mortimer"), s.player("Third"));
    assert_eq!((a, c, e, s.name(mort), ids(&s, 0, 0, None), ids(&s, 0, 901, None), ids(&s, 3, 0, Some(axel))), (1, 2, 3, "Mortimer", vec![3, 2, 1], vec![3, 1], vec![2, 1]));
    // one vote of 5 stars leads nobody who has two of 4; without votes last
    write(&mut s, &d, Book::Votes, "vote 3 Axel 5 1");
    assert_eq!(ids(&s, 1, 0, None), [3, 2, 1]);
    write(&mut s, &d, Book::Votes, "vote 1 Mortimer 1 1");
    write(&mut s, &d, Book::Votes, "vote 1 mortimer 4 1");            // his last one counts
    write(&mut s, &d, Book::Votes, "vote 1 Third 4 1");
    assert_eq!((ids(&s, 1, 0, None), s.vote(mort, 1), s.vote(third, 3)), (vec![1, 3, 2], Some(4), None));
    write(&mut s, &d, Book::Loads, "load 2 Mortimer 5");
    write(&mut s, &d, Book::Loads, "load 2 Mortimer 6");
    assert_eq!((ids(&s, 2, 0, None), s.counted(mort, 2), s.counted(axel, 2), s.counted(third, 2)), (vec![2, 3, 1], true, true, false));
    // comments: who may take them out
    write(&mut s, &d, Book::Notes, "note 1 1 100 Mortimer nice  one gone 5");
    write(&mut s, &d, Book::Notes, "note 2 1 130 Third x");
    assert_eq!((s.may_unsay(mort, 1), s.may_unsay(axel, 1), s.may_unsay(third, 1), s.may_unsay(mort, 9)), (Ok("maker"), Ok("creator"), Err((NOT_HIS, 0)), Err((GONE, 0))));
    write(&mut s, &d, Book::Notes, "gone 2 140 creator");
    // reports: once a player, also after we have looked at it
    assert_eq!((s.may_report(axel, 1, 0), s.may_report(mort, 1, 0), s.may_report(axel, 1, 1), s.may_report(axel, 3, 1)), (Err((OWN, 0)), Ok(()), Ok(()), Err((GONE, 0))));
    write(&mut s, &d, Book::Reports, "report 1 0 7 Mortimer");
    write(&mut s, &d, Book::Reports, "kept 1 0 8");
    write(&mut s, &d, Book::Reports, "report 1 0 9 Third");
    write(&mut s, &d, Book::Reports, "report 1 1 9 Axel");
    write(&mut s, &d, Book::Reports, "done 77");
    assert_eq!(s.may_report(mort, 1, 0), Err((ALREADY, 0)));
    let hex = |t: &str| crate::sha::hex(t.as_bytes());
    let review = format!("showcase on 3 2 77\npaint 1 901 {T} 400 2 0 1 1 1 Axel {} pics/1.jpg\nnote 1 1 100 1 Mortimer {}\npaint 3 901 {} 500 1 0 1 0 0 Mortimer {} pics/3.jpg\npaint 2 902 {} 0 0 1 1 0 0 Axel {} pics/2.jpg\nend 4\n", hex("Paint 1"), hex("nice  one gone 5"), T + 2, hex("Paint 3"), T + 1, hex("Paint 2"));
    assert_eq!(s.review(true), review);
    // a restart knows all of it, and once more when every file was written anew
    let again = Shelf::open(&d).unwrap();
    assert_eq!((again.review(true), again.next_paint, again.next_note, again.bytes, ids(&again, 1, 0, None)), (review.clone(), 4, 3, 180, vec![1, 3, 2]));
    let spam: String = (0..5000).map(|i| format!("vote 1 Mortimer {} 1\n", 1 + i % 5)).collect();
    append(&d, Book::Votes, &(spam + "vote 1 Mortimer 4 1\n")).unwrap();
    assert_eq!(Shelf::open(&d).unwrap().review(true), review);
    assert!(b.text("showcase/votes").lines().count() == 4 && b.text("showcase/votes.1").lines().count() > 5000);
    // taken out by us: it never comes in again; by himself: he may bring it again, nobody else
    let sha = |id: u32| sha256(&[&id.to_be_bytes()]);
    assert_eq!((s.may_share(mort, &sha(1), 1, T), s.may_share(axel, &sha(2), 1, T)), (Err((SAME, 0)), Err((SAME, 0))));
    write(&mut s, &d, Book::Paints, "gone 1 5 us");
    write(&mut s, &d, Book::Paints, "gone 2 5 maker");
    for s in [&mut s, &mut Shelf::open(&d).unwrap()] {
        let (axel, mort) = (s.player("Axel"), s.player("Mortimer"));
        assert_eq!((s.may_share(axel, &sha(1), 1, T), s.may_share(mort, &sha(2), 1, T), s.may_share(axel, &sha(2), 1, T)), (Err((TAKEN_OUT, 0)), Err((SAME, 0)), Ok(())));
        assert_eq!((s.count(), s.bytes, s.note(1).is_none(), s.review(false)), (1, 60, true, format!("showcase off 1 0 77\npaint 3 901 {} 500 1 0 1 0 0 Mortimer {} pics/3.jpg\nend 1\n", T + 2, hex("Paint 3"))));
    }
    assert!(!files(&d, 1)[0].exists() && !files(&d, 2)[2].exists() && files(&d, 3)[1].exists());      // the start has swept
}

#[test]
fn free_room() { let n = crate::sys::free(&std::env::temp_dir()).unwrap(); println!("{} GB free", n >> 30); assert!(n > 1 << 20 && n < 1 << 50 && crate::sys::free(Path::new("no such folder/x")).is_none()); }

#[test]
fn how_much_one_may() {
    let b = Bans::new("much");
    let d = b.0.join("showcase");
    let mut s = Shelf::open(&d).unwrap();
    let axel = s.player("Axel");
    let new = [9; 32];
    for i in 0..10 { assert_eq!(s.may_share(axel, &new, 1, T + i), Ok(())); put(&mut s, &d, "Axel", 901, T + i); }
    assert_eq!((s.may_share(axel, &new, 1, T + 10), s.has(Some(axel), T + 10), s.has(None, T)), (Err((TODAY, 86390)), (10, 0), (0, 10)));
    // one that is gone again was one of today all the same
    write(&mut s, &d, Book::Paints, "gone 5 1 maker");
    assert_eq!(s.may_share(axel, &new, 1, T + 10), Err((TODAY, 86390)));
    for i in 0..21 { put(&mut s, &d, "Axel", 901, T + 100_000 * (1 + i / 10)); }
    assert_eq!((s.may_share(axel, &new, 1, T + 900_000), s.has(Some(axel), T + 900_000)), (Err((ENOUGH, 0)), (30, 0)));
    write(&mut s, &d, Book::Paints, "gone 6 1 maker");
    assert_eq!((s.may_share(axel, &new, ROOM, T + 900_000), s.may_share(axel, &new, 1, T + 900_000)), (Err((NO_ROOM, 0)), Ok(())));
    // a comment every 20 s, 60 a day; deleting them helps nobody
    let mut t = T;
    for i in 0..60 {
        assert_eq!(s.may_say(axel, t), Ok(()), "{i}");
        let c = s.next_note;
        write(&mut s, &d, Book::Notes, &format!("note {c} 1 {t} Axel hey"));
        assert_eq!((s.may_say(axel, t), s.may_say(axel, t + 19)), (Err((WAIT, 20)), Err((WAIT, 1))));
        write(&mut s, &d, Book::Notes, &format!("gone {c} {t} maker"));
        t += 20;
    }
    assert_eq!((s.may_say(axel, t), s.may_say(axel, T + 86399), s.may_say(axel, T + 86400)), (Err((NOTES_TODAY, 85200)), Err((NOTES_TODAY, 1)), Ok(())));
    let s = Shelf::open(&d).unwrap();
    assert_eq!((s.may_say(axel, t), s.next_note), (Err((NOTES_TODAY, 85200)), 61));
}

#[test]
fn a_power_cut_and_a_bad_hand() {
    let b = Bans::new("cut");
    let d = b.0.join("showcase");
    let mut s = Shelf::open(&d).unwrap();
    for _ in 0..3 { put(&mut s, &d, "Axel", 901, T); }
    let whole = s.review(true);
    let paints = std::fs::read(d.join("paints")).unwrap();
    // it can go out at any byte of the last line: the two before it are there, the third is not, and its files go
    let last = paints[..paints.len() - 1].iter().rposition(|c| *c == b'\n').unwrap() + 1;
    for n in [last, last + 1, last + 30, paints.len() - 1] {
        std::fs::write(d.join("paints"), &paints[..n]).unwrap();
        for f in files(&d, 3) { std::fs::write(f, b"x").unwrap(); }
        std::fs::write(pics(&d).join("4.jpg.new"), b"half").unwrap();
        let mut s = Shelf::open(&d).unwrap();
        assert_eq!((s.count(), s.next_paint, files(&d, 3)[0].exists(), files(&d, 2)[0].exists(), pics(&d).join("4.jpg.new").exists()), (2, 3, false, true, false), "{n}");
        // and what is written next is a line of its own
        put(&mut s, &d, "Axel", 901, T);
        assert_eq!(Shelf::open(&d).unwrap().review(true), whole);
    }
    // somebody has edited it: his own words stay, Windows' line ends, a line of rubbish; a picture that is not there
    let t = String::from_utf8(paints).unwrap().replace('\n', "\r\n") + "# looked at this today\r\nrubbish\r\npaint 1 2 3\r\n";
    std::fs::write(d.join("paints"), &t).unwrap();
    std::fs::remove_file(files(&d, 2)[2].clone()).unwrap();
    let s = Shelf::open(&d).unwrap();
    assert_eq!((s.count(), s.get(1).map(|p| &*p.title), s.get(2).is_none(), b.text("showcase/paints") == t), (2, Some("Paint 1"), true, true));
    // the list is gone and the pictures are not: nothing is touched before somebody has looked
    std::fs::remove_file(d.join("paints")).unwrap();
    assert!(Shelf::open(&d).is_err() && files(&d, 1)[0].exists() && !d.join("paints").exists());
    std::fs::write(d.join("paints"), "").unwrap();
    assert!(Shelf::open(&d).is_err() && files(&d, 3)[0].exists());
}

/// Changing one's stars for ever: at a human pace, and not more often than some hundred times a day, whatever connection it comes from.
#[test]
fn a_pace() {
    use crate::showcase::{Pace, CHANGES_A_DAY};
    let t = Instant::now();
    let at = |s: u64| t + Duration::from_secs(s);
    let mut p = Pace::new(t);
    for i in 0..30 { assert_eq!(p.take(at(0)), Ok(()), "{i}"); }
    assert_eq!((p.take(at(0)), p.take(at(4)), p.take(at(5)), p.take(at(5))), (Err((TOO_FAST, 5)), Err((TOO_FAST, 5)), Ok(()), Err((TOO_FAST, 5))));
    // ten times a second, a whole day long
    let n = 31 + (60..864_000).filter(|i| p.take(t + Duration::from_millis(i * 100)).is_ok()).count();
    assert_eq!((n as u32, p.take(at(86_000)), p.take(at(86_400))), (CHANGES_A_DAY, Err((TOO_FAST, 401)), Ok(())));
}

/// A text file is written anew while lines keep coming; the power may go at any moment of it.
#[test]
fn written_anew() {
    let b = Bans::new("anew");
    let d = b.0.join("showcase");
    let mut s = Shelf::open(&d).unwrap();
    for _ in 0..3 { put(&mut s, &d, "Axel", 901, T); }
    write(&mut s, &d, Book::Votes, "vote 2 Third 5 1");
    let many = |s: &mut Shelf, n: usize| { let t: Vec<String> = (0..n).map(|i| format!("vote 1 Mortimer {} 1", 1 + i % 5)).collect(); append(&d, Book::Votes, &(t.join("\n") + "\n")).unwrap(); for l in &t { assert!(s.line(Book::Votes, l)); } };
    many(&mut s, 1000);
    assert!(!s.due(Book::Votes));
    many(&mut s, 4000);
    assert!(s.due(Book::Votes) && !s.due(Book::Paints) && !s.due(Book::Notes));
    let (review, old) = (s.review(true), b.text("showcase/votes"));
    let same = |what: &str| assert_eq!(Shelf::open(&d).unwrap().review(true), review, "{what}");
    let back = || { let _ = std::fs::remove_file(d.join("votes.1")); std::fs::write(d.join("votes"), &old).unwrap(); };
    // gone while the draft was written, half and whole; between the second name for the old one and the new one's; after it
    let n = s.draft(&d, Book::Votes).unwrap();
    let new = b.text("showcase/votes.new");
    assert_eq!((n, new.lines().count()), ((5002, 3), 3));
    std::fs::write(d.join("votes.new"), &new[..new.len() / 2]).unwrap();
    same("half a draft");
    back();
    std::fs::write(d.join("votes.new"), &new).unwrap();
    same("a whole draft");
    back();
    std::fs::write(d.join("votes.new"), &new).unwrap();
    std::fs::hard_link(d.join("votes"), d.join("votes.1")).unwrap();
    same("two names");
    back();
    s.draft(&d, Book::Votes).unwrap();
    swap(&d, Book::Votes).unwrap();
    assert!(b.text("showcase/votes") == new && b.text("showcase/votes.1") == old && !d.join("votes.new").exists());
    same("done");
    // what comes behind it counts, and the next time is as good as the first
    s.swapped(Book::Votes, n);
    assert!(!s.due(Book::Votes));
    write(&mut s, &d, Book::Votes, "vote 3 Third 1 1");
    many(&mut s, 1500);
    assert!(s.due(Book::Votes));
    let n = s.draft(&d, Book::Votes).unwrap();
    assert_eq!(n, (1504, 4));
    swap(&d, Book::Votes).unwrap();
    s.swapped(Book::Votes, n);
    assert_eq!(Shelf::open(&d).unwrap().review(true), s.review(true));
}

/// Large and strange files: a line without an end of megabytes, more than the memory allows, and one over which the server has died already.
#[test]
fn what_cannot_be_opened() {
    let b = Bans::new("large");
    let d = b.0.join("showcase");
    let mut s = Shelf::open(&d).unwrap();
    for _ in 0..2 { put(&mut s, &d, "Axel", 901, T); }
    write(&mut s, &d, Book::Votes, "vote 1 Third 5 1");
    let review = s.review(true);
    let good = b.text("showcase/votes");
    // zeros behind it (that is what a power cut leaves): they are put aside whole, and the good lines are there
    std::fs::write(d.join("votes"), [good.as_bytes(), &vec![0; 3 << 20]].concat()).unwrap();
    assert_eq!(Shelf::open(&d).unwrap().review(true), review);
    assert!(b.text("showcase/votes") == good && std::fs::metadata(d.join("votes.cut")).unwrap().len() == 3 << 20);
    // in the middle: one line that is none of ours, and what comes after it counts
    std::fs::write(d.join("votes"), [&vec![b'x'; 1 << 20][..], b"\n", good.as_bytes()].concat()).unwrap();
    assert_eq!(Shelf::open(&d).unwrap().review(true), review);
    std::fs::write(d.join("votes"), &good).unwrap();
    // more comments than fit
    let (notes, long) = (b.text("showcase/notes"), "\u{1F525}".repeat(200));
    let t: String = (1..=140_000).map(|i| format!("note {i} 1 {T} Third {long}\n")).collect();
    std::fs::write(d.join("notes"), &t).unwrap();
    let e = Shelf::open(&d).err().unwrap();
    assert!(e.contains("memory") && std::fs::metadata(d.join("notes")).unwrap().len() == t.len() as u64 && !d.join("opening").exists(), "{e}");
    // somewhat fewer: it opens, and takes nothing more
    std::fs::write(d.join("notes"), &t.as_bytes()[..t.len() * 5 / 6]).unwrap();
    let s = Shelf::open(&d).unwrap();
    assert!(s.may_add() == Err((NO_ROOM, 0)), "{}", s.held());
    std::fs::write(d.join("notes"), notes).unwrap();
    assert_eq!(Shelf::open(&d).unwrap().may_add(), Ok(()));
    // twice the server did not live to see the end of it
    std::fs::write(d.join("opening"), "1\n").unwrap();
    assert!(Shelf::open(&d).is_ok() && !d.join("opening").exists());
    std::fs::write(d.join("opening"), "2\n").unwrap();
    assert!(Shelf::open(&d).err().unwrap().contains("opening") && d.join("opening").exists());
}

// ---- visits ----------------------------------------------------------------------------------------------------------

/// A server with names and a Showcase, that can be stopped and started again on the same folder.
pub struct House { pub b: Bans, pub port: u16, stop: Arc<AtomicBool>, thread: Option<JoinHandle<()>> }
impl House {
    pub fn new(what: &str, players: &[&str]) -> Self {
        let b = Bans::new(what);
        b.names("on 1000");
        b.list("# nobody\n");
        let mut t = b.table();
        t.p.tick(t.now);
        for (i, n) in players.iter().enumerate() { t.p.names.ask_for(i as u32 + 1, n, &pc_of(n), ip(&format!("20.1.{}.{}", i / 250, i % 250))); }
        assert!(t.p.names.tick(t.now, T).iter().all(|o| o.1 == 1));
        std::fs::write(b.0.join("show"), "on\n").unwrap();
        let mut h = Self { b, port: 0, stop: Arc::default(), thread: None };
        h.start();
        h
    }
    pub fn start(&mut self) {
        let mut v = Version::default();
        v.fixed = Some("1.1.8".into());
        let (mut n, p) = open(HOME.into(), v);
        let k = Some(self.b.0.clone());
        n.ban(Some(self.b.0.join("banned")), k.clone());
        n.names(Some(self.b.0.join("etc_names")), k.clone());
        n.showcase(Some(self.b.0.join("show")), k);
        (self.port, self.stop) = (p, Arc::default());
        let s = self.stop.clone();
        self.thread = Some(spawn(move || while !s.load(Relaxed) { n.step(); }));
    }
    pub fn stop(&mut self) { self.stop.store(true, Relaxed); if let Some(t) = self.thread.take() { t.join().unwrap(); } sleep(Duration::from_millis(700)); }
    fn order(&self, l: &str) { let f = self.b.0.join("showcase_orders"); let had = std::fs::read_to_string(&f).unwrap_or_default(); std::fs::write(&f, had + l + "\n").unwrap(); }
    /// Until the owner's file says so.
    fn sees(&self, what: impl Fn(&str) -> bool) -> String { let t = Instant::now(); loop { let s = self.b.text("showcase/review"); if what(&s) { return s; } assert!(t.elapsed().as_secs() < 20, "{s}"); sleep(Duration::from_millis(50)); } }
}
impl Drop for House { fn drop(&mut self) { self.stop(); } }
pub fn pc_of(name: &str) -> Vec<(u8, [u8; 16])> { let h = sha256(&[name.as_bytes()]); [1, 2].map(|k| (k, std::array::from_fn(|i| h[i] ^ k))).to_vec() }

/// The page in the launcher.
pub struct Visit { pub s: TcpStream, req: u32 }
#[derive(Debug, PartialEq, Clone)]
pub struct Card { id: u32, car: u16, stars: u16, votes: u32, loads: u32, notes: u32, flags: u8, mine: u8, by: String, title: String }
fn card(b: &mut In) -> Card {
    let (id, _, car, stars, votes, loads, notes, flags, mine) = (b.u32().unwrap(), b.u32().unwrap(), b.u16().unwrap(), b.u16().unwrap(), b.u32().unwrap(), b.u32().unwrap(), b.u32().unwrap(), b.u8().unwrap(), b.u8().unwrap());
    let by = text(b.take(16).unwrap());
    assert_eq!(b.take(10).unwrap(), BENEATH);
    Card { id, car, stars, votes, loads, notes, flags, mine, by, title: String::from_utf8(b.blob().unwrap().to_vec()).unwrap() }
}
const BENEATH: [u8; 10] = [1, 2, 3, 11, 5, 6, 7, 8, 9, 255];
impl Visit {
    /// Hello and through the door: may he write, his name, how many he has, how many more today.
    pub fn new(name: &str, port: u16, from: Ipv4Addr) -> Result<(Self, (u8, String, u16, u8)), (u32, Vec<u8>)> {
        let s = dial(from, port).unwrap();
        s.set_read_timeout(Some(Duration::from_secs(30))).unwrap();
        s.set_nodelay(true).unwrap();
        let mut v = Self { s, req: 0 };
        let (k, b) = v.call(HELLO, &names::hello_of("Player", "1.1.8", &pc_of(name)));
        if k == REFUSED { return Err((In(&b).u32().unwrap(), b[4..].to_vec())); }
        let (k, b) = v.call(SHOW_OPEN, &[1]);
        if k == REFUSED { return Err((In(&b).u32().unwrap(), b[4..].to_vec())); }
        let mut b = In(&b);
        assert_eq!((k, b.u8()), (SHOW_WELCOME, Some(1)));
        let r = (b.u8().unwrap(), text(b.take(16).unwrap()), b.u16().unwrap(), (b.u16(), b.u8()).1.unwrap());
        Ok((v, r))
    }
    fn say(&mut self, kind: u8, body: &[u8]) -> u32 { self.req += 1; self.s.write_all(&reply(kind, self.req, &Out(body.to_vec()))).unwrap(); self.req }
    fn call(&mut self, kind: u8, body: &[u8]) -> (u8, Vec<u8>) { let r = self.say(kind, body); self.hear(r) }
    fn hear(&mut self, req: u32) -> (u8, Vec<u8>) { let (k, b) = read(&mut self.s).unwrap(); assert_eq!(In(&b).u32(), Some(req)); (k, b[4..].to_vec()) }
    fn no(&mut self, kind: u8, body: Out) -> Not { let (k, b) = self.call(kind, &body.0); assert_eq!((k, b.len()), (REFUSED, 8)); let mut b = In(&b); (b.u32().unwrap(), b.u32().unwrap()) }
    pub fn list(&mut self, order: u8, car: u16, skip: u32, many: u8) -> (u32, Vec<Card>) {
        let (k, b) = self.call(0x50, &Out::default().u8(order).u16(car).u32(skip).u8(many).0);
        let mut b = In(&b);
        assert_eq!(k, 0xB0);
        let (all, n) = (b.u32().unwrap(), b.u8().unwrap());
        let l = (0..n).map(|_| card(&mut b)).collect();
        assert!(b.0.is_empty());
        (all, l)
    }
    fn one(&mut self, kind: u8, body: Out) -> Card { let (k, b) = self.call(kind, &body.0); assert_eq!(k, 0xB1, "{b:?}"); let mut b = In(&b); let c = card(&mut b); assert!(b.0.is_empty()); c }
    pub fn get(&mut self, id: u32, what: u8) -> Result<Vec<u8>, u32> {
        let req = self.say(0x52, &Out::default().u32(id).u8(what).0);
        let mut all = vec![];
        loop {
            let (k, b) = self.hear(req);
            let mut b = In(&b);
            if k == REFUSED { return Err(b.u32().unwrap()); }
            assert_eq!((k, b.u32(), b.u8()), (0xB2, Some(id), Some(what)));
            let (whole, at) = (b.u32().unwrap(), b.u32().unwrap());
            assert_eq!(at as usize, all.len());
            all.extend(b.0);
            if all.len() == whole as usize { return Ok(all); }
        }
    }
    fn offer(&mut self, title: &str, car: u16, files: [&[u8]; 3], sha: [u8; 32]) -> Result<u32, Not> {
        let o = files.iter().fold(Out::default().u8(1).u16(car).raw(&BENEATH), |o, f| o.u32(f.len() as u32)).raw(&sha).blob(title.as_bytes());
        let (k, b) = self.call(0x53, &o.0);
        if k == REFUSED { let mut b = In(&b); return Err((b.u32().unwrap(), b.u32().unwrap())); }
        assert_eq!((k, b), (0xB3, vec![]));
        Ok(self.req)
    }
    fn share(&mut self, title: &str, car: u16, files: [&[u8]; 3]) -> Result<Card, Not> {
        let req = self.offer(title, car, files, sha256(&[files[2]]))?;
        let all = files.concat();
        for (n, d) in all.chunks(32768).enumerate() { self.s.write_all(&reply(0x54, req, &Out::default().u32(n as u32 * 32768).raw(d))).unwrap(); }
        let (k, b) = self.hear(req);
        let mut b = In(&b);
        if k == REFUSED { return Err((b.u32().unwrap(), b.u32().unwrap())); }
        assert_eq!(k, 0xB4);
        Ok(card(&mut b))
    }
    /// How many there are, and number, flags, by whom, text of each.
    fn notes(&mut self, kind: u8, body: Out) -> (u32, Vec<(u32, u8, String, String)>) {
        let (k, b) = self.call(kind, &body.0);
        assert_eq!(k, 0xB6, "{b:?}");
        let mut b = In(&b);
        let (all, n) = (b.u32().unwrap(), b.u8().unwrap());
        (all, (0..n).map(|_| { let c = b.u32().unwrap(); b.u32(); (c, b.u8().unwrap(), text(b.take(16).unwrap()), String::from_utf8(b.blob().unwrap().to_vec()).unwrap()) }).collect())
    }
}
fn home(n: u8) -> Ipv4Addr { Ipv4Addr::new(127, 0, 2, n) }
fn o() -> Out { Out::default() }
fn come(h: &House, name: &str, n: u8) -> Visit { Visit::new(name, h.port, home(n)).map_err(|e| e.0).unwrap().0 }
/// It opens within a second after the server has started.
fn first(h: &House, name: &str, n: u8) -> (Visit, (u8, String, u16, u8)) { for _ in 0..200 { match Visit::new(name, h.port, home(n)) { Ok(v) => return v, Err(e) => assert_eq!(e.0, CLOSED) } sleep(Duration::from_millis(50)); } panic!("it stays closed") }

#[test]
fn a_visit() {
    let mut h = House::new("visit", &["Axel", "Mortimer", "Third"]);
    let (mut a, hello) = first(&h, "Axel", 1);
    assert_eq!(hello, (1, "Axel".into(), 0, 10));
    let (big, small, file) = (picture(BIG, 200_000, 1), picture(SMALL, 30_000, 2), paint(901, 700_000, 3));
    let c = a.share("  Black\tGold ", 901, [&big, &small, &file]).unwrap();
    assert_eq!(c, Card { id: 1, car: 901, stars: 0, votes: 0, loads: 0, notes: 0, flags: 3, mine: 0, by: "Axel".into(), title: "Black Gold".into() });
    // somebody without a name looks at everything and leaves nothing
    let (mut n, hello) = Visit::new("Nobody", h.port, home(2)).map_err(|e| e.0).unwrap();
    assert_eq!(hello, (0, String::new(), 0, 0));
    assert_eq!(n.list(0, 0, 0, 24), (1, vec![Card { flags: 1, ..c.clone() }]));
    assert_eq!((n.list(0, 902, 0, 24), n.list(3, 0, 0, 24), n.list(1, 901, 1, 24)), ((0, vec![]), (0, vec![]), (1, vec![])));
    assert!(n.get(1, 1).unwrap() == big && n.get(1, 2).unwrap() == small && n.get(1, 3) == Err(NO_NAME) && n.get(2, 1) == Err(GONE));
    assert_eq!(n.offer("x", 901, [&big, &small, &file], [0; 32]), Err((NO_NAME, 0)));
    for (k, b) in [(0x55, o().u32(1).u8(5)), (0x56, o().u32(1).u8(0)), (0x57, o().u32(1)), (0x59, o().u32(1).blob(b"hey")), (0x5A, o().u32(1)), (0x5B, o().u32(1).u32(0))] { assert_eq!(n.no(k, b), (NO_NAME, 0)); }
    // stars: not for his own, one vote a player, changed at will
    let mut m = come(&h, "Mortimer", 3);
    assert_eq!((a.no(0x55, o().u32(1).u8(5)), m.no(0x55, o().u32(1).u8(6)), m.no(0x55, o().u32(1).u8(0)), m.no(0x55, o().u32(7).u8(1))), ((OWN, 0), (1, 0), (1, 0), (GONE, 0)));
    assert_eq!(m.one(0x55, o().u32(1).u8(5)).stars, 500);
    let c = m.one(0x55, o().u32(1).u8(2));
    assert_eq!((c.stars, c.votes, c.mine, c.flags), (200, 1, 2, 1));
    // downloads: once a player, not the creator's own; and only if he lets them
    for v in [&mut m, &mut a] { for _ in 0..2 { assert!(v.get(1, 3).unwrap() == file); } }
    assert_eq!(m.one(0x51, o().u32(1)).loads, 1);
    assert_eq!(m.no(0x56, o().u32(1).u8(0)), (NOT_HIS, 0));
    assert_eq!(a.one(0x56, o().u32(1).u8(0)).flags, 2);
    assert!(m.get(1, 3) == Err(NOT_OPEN) && a.get(1, 3).unwrap() == file && m.get(1, 1).unwrap() == big);
    // the same paint a second time, from him or from whoever has fetched it
    for v in [&mut a, &mut m] { assert_eq!(v.share("Mine", 901, [&big, &small, &file]), Err((SAME, 0))); }
    // comments
    let said = m.notes(0x59, o().u32(1).blob("  nice\n\u{202e}one <b> ".as_bytes()));
    assert_eq!(said, (1, vec![(1, 3, "Mortimer".into(), "nice one <b>".into())]));
    let again = m.no(0x59, o().u32(1).blob(b"more"));
    assert!(again.0 == WAIT && (15..=20).contains(&again.1), "{again:?}");
    assert_eq!((a.no(0x59, o().u32(1).blob(&[b'x'; 201])), a.no(0x59, o().u32(1).blob(b" \n")), a.no(0x59, o().u32(9).blob(b"x"))), ((WORDS, 0), (WORDS, 0), (GONE, 0)));
    assert_eq!(a.notes(0x59, o().u32(1).blob("ä".repeat(200).as_bytes())).1[0].3.chars().count(), 200);
    assert_eq!(a.notes(0x58, o().u32(1).u32(0).u8(50)).1.iter().map(|n| (n.0, n.1)).collect::<Vec<_>>(), [(2, 3), (1, 2)]);
    assert_eq!((n.notes(0x58, o().u32(1).u32(2).u8(50)).1.iter().map(|n| (n.0, n.1)).collect::<Vec<_>>(), n.notes(0x58, o().u32(1).u32(0).u8(1)).1.len()), (vec![(1, 0)], 1));
    assert_eq!(m.no(0x5A, o().u32(2)), (NOT_HIS, 0));
    // reports
    assert_eq!((m.call(0x5B, &o().u32(1).u32(0).0), m.no(0x5B, o().u32(1).u32(0)), m.no(0x5B, o().u32(1).u32(1)), m.no(0x5B, o().u32(1).u32(5))), ((0xB5, vec![]), (ALREADY, 0), (OWN, 0), (GONE, 0)));
    let mut t = come(&h, "Third", 4);
    assert_eq!(t.call(0x5B, &o().u32(1).u32(1).0), (0xB5, vec![]));
    assert_eq!((m.one(0x51, o().u32(1)).flags, t.notes(0x58, o().u32(1).u32(0).u8(9)).1[1].1), (4, 4));
    let s = h.sees(|s| s.starts_with("showcase on 1 2 0\n") && s.contains(" 1 1 2 Axel ") | s.contains(" 0 1 2 Axel "));
    assert!(s.contains("\nnote 1 1 ") && s.ends_with("end 2\n"), "{s}");
    // a restart: everything is there again, to the last bit
    let (cards, all) = (m.list(0, 0, 0, 24), m.notes(0x58, o().u32(1).u32(0).u8(50)));
    h.stop();
    h.start();
    let (mut m, hello) = first(&h, "Mortimer", 3);
    assert_eq!(hello, (1, "Mortimer".into(), 0, 10));
    assert_eq!((m.list(0, 0, 0, 24), m.notes(0x58, o().u32(1).u32(0).u8(50))), (cards, all));
    assert!(m.get(1, 1).unwrap() == big);
    // the creator takes out a comment under his own, then the whole
    let mut a = come(&h, "Axel", 1);
    assert_eq!((a.call(0x5A, &o().u32(1).0), a.no(0x5A, o().u32(1)), a.one(0x51, o().u32(1)).notes), ((0xB5, vec![]), (GONE, 0), 1));
    assert_eq!((m.no(0x57, o().u32(1)), a.call(0x57, &o().u32(1).0), a.no(0x51, o().u32(1)), m.list(0, 0, 0, 24)), ((NOT_HIS, 0), (0xB5, vec![]), (GONE, 0), (0, vec![])));
    assert_eq!(m.share("Stolen", 901, [&big, &small, &file]), Err((SAME, 0)));
    // it never gets its old number back
    assert_eq!(a.share("Back again", 901, [&big, &small, &file]).unwrap().id, 2);
    h.sees(|s| s.starts_with("showcase on 1 0 0\n"));
    assert!(!files(&h.b.0.join("showcase"), 1)[0].exists());
}

#[test]
fn the_owner() {
    let mut h = House::new("owner", &["Axel", "Mortimer"]);
    let (mut a, _) = first(&h, "Axel", 1);
    let mut m = come(&h, "Mortimer", 2);
    let (big, small) = (picture(BIG, 9000, 1), picture(SMALL, 3000, 2));
    let f = |n: u32| paint(905, 5000, n);
    for n in 1..=3 { assert_eq!(a.share("One", 905, [&big, &small, &f(n)]).unwrap().id, n); }
    m.notes(0x59, o().u32(2).blob(b"rude"));
    for (id, c) in [(1, 0), (2, 0)] { m.call(0x5B, &o().u32(id).u32(c).0); }
    a.call(0x5B, &o().u32(2).u32(1).0);
    h.sees(|s| s.starts_with("showcase on 3 3 0\n"));
    h.order("5 remove 1");
    h.order("6 keep 2\n7 removenote 2 1\n8 remove 99\n9 what is this");
    let s = h.sees(|s| s.starts_with("showcase on 2 0 9\n"));
    assert!(!s.contains("\nnote") && !files(&h.b.0.join("showcase"), 1)[0].exists() && files(&h.b.0.join("showcase"), 2)[0].exists());
    assert_eq!((a.no(0x51, o().u32(1)), a.one(0x51, o().u32(2)).notes, a.share("Again", 905, [&big, &small, &f(1)]), m.no(0x5B, o().u32(2).u32(0))), ((GONE, 0), 0, Err((TAKEN_OUT, 0)), (ALREADY, 0)));
    // closed: those in it hear it; orders are carried out all the same
    std::fs::write(h.b.0.join("show"), "off\n").unwrap();
    let (k, b) = read(&mut a.s).unwrap();
    assert_eq!((k, &b[..8]), (REFUSED, &[0, 0, 0, 0, 0, 0, 0, 100][..]));
    assert!(ended(&mut a.s) && Visit::new("Axel", h.port, home(1)).err().unwrap() == (CLOSED, vec![0; 4]));
    h.order("10 remove 3");
    h.sees(|s| s.starts_with("showcase off 1 0 10\n"));
    // after a restart nothing is done twice: number 2, reported anew, stays reported
    std::fs::write(h.b.0.join("show"), "on\n").unwrap();
    h.stop();
    h.start();
    let (mut a, _) = first(&h, "Axel", 1);
    assert_eq!((a.list(0, 0, 0, 9).0, a.share("Again", 905, [&big, &small, &f(3)])), (1, Err((TAKEN_OUT, 0))));
    // banned during his visit: he hears why
    let mut m = come(&h, "Mortimer", 2);
    h.b.list("Mortimer forever rude words\n");
    let (k, b) = read(&mut m.s).unwrap();
    assert_eq!((k, b), (REFUSED, o().u32(0).u32(E_BANNED).u32(0).blob(b"rude words").0));
    assert!(ended(&mut m.s) && Visit::new("Mortimer", h.port, home(2)).err().unwrap().0 == E_BANNED);
    assert_eq!(a.list(0, 0, 0, 9).0, 1);
}

/// What the attacker did on 12-30: one player who changes his stars again and again, over every connection a house may have, and comes in anew when he is told to wait. And a text file that grows all the same,
/// here by the owner's orders: it is written anew under the visitors' feet.
#[test]
fn one_who_never_stops() {
    let mut h = House::new("never", &["Axel", "Mortimer", "Third"]);
    let (mut a, _) = first(&h, "Axel", 1);
    let (big, small) = (picture(BIG, 9000, 1), picture(SMALL, 3000, 2));
    for n in 1..=2 { a.share("One", 905, [&big, &small, &paint(905, 5000, n)]).unwrap(); }
    let port = h.port;
    let t = Instant::now();
    let l: Vec<_> = (0..12u8).map(|k| spawn(move || {
        let (mut done, mut no) = (0, 0);
        for _ in 0..4 {
            let mut m = Visit::new("Mortimer", port, home(3)).map_err(|e| e.0).unwrap().0;
            for i in 0..100u8 {
                let (kind, b) = m.call(0x55, &o().u32(1).u8(1 + (i + k) % 5).0);
                if kind == 0xB1 { done += 1; } else { assert_eq!((kind, b), (REFUSED, o().u32(TOO_FAST).u32(5).0)); no += 1; }
            }
            drop(m);
            sleep(Duration::from_millis(300));
        }
        (done, no)
    })).collect();
    let (done, no) = l.into_iter().map(|t| t.join().unwrap()).fold((0, 0), |a, b| (a.0 + b.0, a.1 + b.1));
    let lines = h.b.text("showcase/votes").lines().count() - 1;
    println!("4800 times other stars in {:.1} s: {lines} lines, {no} times no", t.elapsed().as_secs_f64());
    assert!(lines >= 30 && lines <= 31 + t.elapsed().as_secs() as usize / 5 && done >= lines && no > 1000, "{lines} {done} {no}");
    // the same stars again: yes, and not a byte
    let mut m = come(&h, "Mortimer", 3);
    let (stars, was) = (m.one(0x51, o().u32(1)).mine, h.b.text("showcase/votes"));
    for _ in 0..100 { assert_eq!(m.one(0x55, o().u32(1).u8(stars)).mine, stars); }
    assert_eq!(h.b.text("showcase/votes"), was);
    // the other one may all the same
    let mut x = come(&h, "Third", 4);
    assert_eq!(x.one(0x55, o().u32(1).u8(3)).votes, 2);
    // 1500 orders are 3000 lines about nothing; two visitors go on all the while
    std::fs::write(h.b.0.join("showcase_orders"), (1..=1500).map(|i| format!("{i} keep 1\n")).collect::<String>()).unwrap();
    let t = Instant::now();
    let mut said = 0;
    while !(h.b.0.join("showcase/reports.1").exists() && h.b.text("showcase/reports").lines().count() < 20) {
        assert!(t.elapsed().as_secs() < 30);
        if said < 25 { said += 1; assert_eq!(x.one(0x55, o().u32(2).u8(1 + said % 5)).votes, 1); }
        if said == 10 { assert_eq!(x.call(0x5B, &o().u32(2).u32(0).0), (0xB5, vec![])); }
        assert_eq!(a.list(0, 0, 0, 9).0, 2);
        sleep(Duration::from_millis(20));
    }
    assert!(h.b.text("showcase/reports.1").lines().count() > 3000);
    h.order("1501 remove 1");
    let s = h.sees(|s| s.starts_with("showcase on 1 1 1501\n"));
    let card = x.one(0x51, o().u32(2));
    h.stop();
    h.start();
    let (mut x, _) = first(&h, "Third", 4);
    assert_eq!((x.one(0x51, o().u32(2)), x.no(0x5B, o().u32(2).u32(0)), h.sees(|s| s.contains(" 1501\n"))), (card, (ALREADY, 0), s));
}

/// The folder cannot be opened: closed is only the Showcase.
#[test]
fn the_matches_go_on() {
    let mut h = House::new("matches", &["Axel"]);
    first(&h, "Axel", 1);
    h.stop();
    std::fs::write(h.b.0.join("showcase/opening"), "2\n").unwrap();
    h.start();
    sleep(Duration::from_millis(1500));
    assert_eq!(Visit::new("Axel", h.port, home(1)).err().unwrap(), (CLOSED, vec![0; 4]));
    let (mut g, had) = super::sockets::Guest::with_pc(&pc_of("Axel"), home(1), h.port);
    assert_eq!(had, "Axel");
    g.say(LOBBY_LIST, &[]);
    assert_eq!(read(&mut g.s).unwrap().0, LOBBIES);
    // looked at, and the mark deleted: open again at the next start
    h.stop();
    std::fs::remove_file(h.b.0.join("showcase/opening")).unwrap();
    h.start();
    first(&h, "Axel", 1);
}

#[test]
fn guests_with_bad_manners() {
    let h = House::new("manners", &["Axel", "Mortimer"]);
    let (mut a, _) = first(&h, "Axel", 1);
    let mut m = come(&h, "Mortimer", 2);
    let (big, small, f) = (picture(BIG, 90_000, 1), picture(SMALL, 3000, 2), paint(905, 5000, 1));
    // pictures and files that are none
    assert_eq!(a.share("x", 905, [&small, &small, &f]), Err((PICTURE, 0)));
    assert_eq!(a.share("x", 905, [&big, &big[..60000], &f]), Err((PICTURE, 0)));
    assert_eq!(a.share("x", 906, [&big, &small, &f]), Err((PAINT, 0)));
    assert_eq!((a.offer("", 905, [&big, &small, &f], [0; 32]), a.offer(&"x".repeat(25), 905, [&big, &small, &f], [0; 32]), a.offer("x", 899, [&big, &small, &f], [0; 32])), (Err((WORDS, 0)), Err((WORDS, 0)), Err((1, 0))));
    assert_eq!((a.offer("x", 905, [&vec![0; 307_201], &small, &f], [0; 32]), a.offer("x", 905, [&big, &small, &vec![0; 1_048_577]], [0; 32])), (Err((PICTURE, 0)), Err((PAINT, 0))));
    // another file than he said
    let req = a.offer("x", 905, [&big, &small, &f], [1; 32]).unwrap();
    a.s.write_all(&reply(0x54, req, &o().u32(0).raw(&[&big[..], &small, &f].concat()[..32768]))).unwrap();
    // somebody else with the same file at the same time; himself with another one
    assert_eq!(m.offer("x", 905, [&big, &small, &f], [1; 32]), Err((SAME, 0)));
    // a piece from somewhere else: that was it, and he can begin anew
    a.s.write_all(&reply(0x54, req, &o().u32(7).raw(b"abc"))).unwrap();
    assert_eq!(a.hear(req), (REFUSED, o().u32(1).u32(0).0));
    a.s.write_all(&reply(0x54, req, &o().u32(32768).raw(b"abc"))).unwrap();          // was on its way
    assert_eq!(a.share("Good", 905, [&big, &small, &f]).unwrap().id, 4);            // three numbers went to what was no picture
    // half a paint job, and gone: whoever comes next can have that file
    let g = paint(905, 5000, 2);
    { let mut x = come(&h, "Axel", 3); x.offer("x", 905, [&big, &small, &g], sha256(&[&g])).unwrap(); assert_eq!(x.no(0x50, o()), (1, 0)); }
    sleep(Duration::from_millis(200));
    assert_eq!(m.share("Good", 905, [&big, &small, &g]).unwrap().by, "Mortimer");
    // rubbish, half questions, unknown ones, a request without a number, one that breaks the server's loop, one that is too long: the others do not notice
    for (k, b) in [(0x50, o().u8(9).u16(0).u32(0).u8(1)), (0x50, o().u8(0).u16(0).u32(0).u8(49)), (0x52, o().u32(1).u8(4)), (0x58, o().u32(4)), (0x42, o()), (0x01, o()), (0x53, o().u8(1))] { assert_eq!(m.no(k, b), (1, 0), "{k:#x}"); }
    m.s.write_all(&reply(0x50, 0, &o().u8(0).u16(0).u32(0).u8(1))).unwrap();
    assert_eq!(m.hear(0).0, REFUSED);
    for bad in [frame(0x5F, &[0, 0, 0, 1]), frame(0x50, &[0; 1025]), frame(0x54, &[0; 40_000]), frame(0x50, &[]), b"GET / HTTP/1.1\r\n\r\n".repeat(4000)] {
        let mut x = come(&h, "Mortimer", 4);
        let _ = x.s.write_all(&bad);
        assert!(ended(&mut x.s));
        assert_eq!(a.list(0, 0, 0, 24).0, 2);
    }
    // one who asks and does not read: nothing piles up, and he does not stand in anybody's way
    let mut lazy = come(&h, "Mortimer", 5);
    lazy.s.set_nonblocking(true).unwrap();
    for _ in 0..3000 { if lazy.s.write_all(&reply(0x52, 9, &o().u32(4).u8(1))).is_err() { break; } }
    let t = Instant::now();
    assert!(a.get(4, 1).unwrap() == big && t.elapsed().as_secs() < 5);
    // a house may have twelve at once
    let l: Vec<_> = (0..14).map(|_| Visit::new("Mortimer", h.port, home(6)).map(|v| v.0)).collect();
    assert_eq!((l.iter().filter(|v| v.is_ok()).count(), l[13].as_ref().err().map(|e| e.0)), (12, Some(FULL)));
    drop(l);
    sleep(Duration::from_millis(100));
    assert!(Visit::new("Mortimer", h.port, home(6)).is_ok());
    // and the matches: a player who is in the game all the while
    let (mut g, had) = super::sockets::Guest::with_pc(&pc_of("Axel"), home(1), h.port);
    assert_eq!(had, "Axel");
    g.say(SHOW_OPEN, &[1]);
    let (k, b) = read(&mut g.s).unwrap();
    assert_eq!((k, &b[4..]), (REFUSED, &[0, 0, 0, 1][..]));
}

/// As it is on the box today, and after a way back: a server without the option, and one whose folder the Showcase has written in.
#[test]
fn without_it() {
    let port = super::sockets::serve();
    let mut v = Visit { s: dial(home(1), port).unwrap(), req: 0 };
    assert_eq!(v.call(HELLO, &hello(super::TITLE, "Player", "")).0, HELLO_ACK);
    assert_eq!(v.call(SHOW_OPEN, &[1]), (REFUSED, o().u32(CLOSED).u32(0).0));
    assert_eq!(v.call(SHOW_OPEN, &[]), (REFUSED, o().u32(1).0));
}

// ---- many (only on request, like load.rs) ----------------------------------------------------------------------------

/// 7000 paint jobs with 100,000 comments, 200,000 votes and as many downloads. The newest 240 have pictures as large as real ones.
fn a_full_shelf(d: &Path) {
    use std::fmt::Write as _;
    std::fs::create_dir_all(pics(d)).unwrap();
    let mut t = [(); 5].map(|_| String::new());
    for i in 1..=7000u32 {
        let (a, b, c) = if i > 6760 { (picture(BIG, 200_000, i), picture(SMALL, 25_000, i), paint(901, 60_000, i)) } else { (vec![0; 50], vec![0; 40], vec![0; 60]) };
        for (f, d) in files(d, i).iter().zip([&a, &b, &c]) { std::fs::write(f, d).unwrap(); }
        writeln!(t[0], "paint {i} {} Player{} {} open 0102030b05060708090a {} {} {} {} Paint job number {i}", T + i as u64, i % 900, 900 + i % 34, a.len(), b.len(), c.len(), crate::sha::hex(&sha256(&[&i.to_be_bytes()]))).unwrap();
    }
    for i in 0..200_000u32 { let (p, w) = (1 + i % 7000, 1000 + i % 6997); writeln!(t[1], "vote {p} Player{w} {} {}", 1 + i % 5, T + i as u64).unwrap(); writeln!(t[2], "load {p} Player{w} {}", T + i as u64).unwrap(); }
    for i in 1..=100_000u32 { writeln!(t[3], "note {i} {} {} Player{} {}", if i % 10 == 0 { 7000 - i % 240 } else { 1 + i % 7000 }, T + i as u64, i % 5000, "This one is really good, I wear it every evening. ".repeat(1 + i as usize % 4)).unwrap(); if i % 50 == 0 { writeln!(t[4], "report {} 0 {} Player{}", 1 + i % 7000, T, i % 5000).unwrap(); } }
    for (b, t) in BOOKS.iter().zip(t) { std::fs::write(d.join(b.1), t).unwrap(); }
}
#[test]
#[ignore = "writes 70 MB into $CALYPSO_SHOW_DIR"]
fn fill_a_shelf() { a_full_shelf(Path::new(&std::env::var("CALYPSO_SHOW_DIR").unwrap())); }

fn times(what: &str, l: &mut [f64]) -> f64 {
    l.sort_by(f64::total_cmp);
    let at = |q: f64| l.get((l.len() as f64 * q) as usize).copied().unwrap_or(f64::NAN);
    println!("  {what}: {} times, {:.2} ms in the middle, {:.2} for 99 of 100, {:.2} for 999 of 1000, {:.2} at worst", l.len(), at(0.5), at(0.99), at(0.999), l.last().unwrap_or(&f64::NAN));
    at(0.99)
}
/// 500 players in matches, and then 200 people who look at pictures as fast as they can: how long does a player wait for the answer to his datagram and to his search for rooms, without them and with them?
#[test]
#[ignore = "takes a minute and most of the processor"]
fn players_do_not_wait() {
    use super::sockets::{Guest, Watch};
    use crate::sys::{poll, PollFd, IN as READ};
    let b = Bans::new("many");
    let mut port = std::env::var("CALYPSO_SERVER_PORT").ok().and_then(|p| p.parse().ok()).unwrap_or(0);
    if port == 0 {
        let d = b.0.join("showcase");
        a_full_shelf(&d);
        let t = Instant::now();
        let s = Shelf::open(&d).unwrap();
        println!("a full shelf is open after {:.0} ms", t.elapsed().as_secs_f64() * 1e3);
        let t = Instant::now();
        for i in 0..100 { s.list(i % 3, 0, 0, 24, None); }
        println!("a list of it takes {:.2} ms, the owner's file {:.1} ms", t.elapsed().as_secs_f64() * 10.0, { let t = Instant::now(); s.review(true); t.elapsed().as_secs_f64() * 1e3 });
        drop(s);
        std::fs::write(b.0.join("show"), "on").unwrap();
        let (mut n, p) = open(HOME.into(), Version::default());
        n.showcase(Some(b.0.join("show")), Some(b.0.clone()));
        port = p;
        spawn(move || n.run());
    }
    let play = move |k: usize, secs: f64| {
        let mut all: Vec<Guest> = (0..100).map(|j| Guest::new(&format!("p{k}x{j}"), Ipv4Addr::new(127, 60 + k as u8, 1 + j as u8, 1), port)).collect();
        for g in &all { g.s.set_nonblocking(true).unwrap(); g.u.set_nonblocking(true).unwrap(); }
        let (zero, mut udp, mut tcp, mut sent, mut looked, mut next) = (Instant::now(), vec![], vec![], vec![0.0; 100], vec![0.0; 100], 0usize);
        let ms = |z: Instant| z.elapsed().as_secs_f64() * 1e3;
        let mut buf = [0u8; 4096];
        while ms(zero) < secs * 1e3 {
            while next as f64 * 10.0 < ms(zero) { let j = next % 100; all[j].say(HEARTBEAT, &[]); sent[j] = ms(zero); all[j].send(PROBE, &[0; 4]); if next % 4 == 0 { looked[j] = ms(zero); all[j].say(LOBBY_LIST, &[]); } next += 1; }
            let mut fds: Vec<PollFd> = all.iter().flat_map(|g| [PollFd::new(&g.s, READ), PollFd::new(&g.u, READ)]).collect();
            poll(&mut fds, 1);
            for (j, g) in all.iter_mut().enumerate() {
                if fds[2 * j + 1].revents != 0 && g.hear().is_some() && sent[j] > 0.0 { udp.push(ms(zero) - sent[j]); sent[j] = 0.0; }
                if fds[2 * j].revents != 0 && std::io::Read::read(&mut g.s, &mut buf).is_ok_and(|n| n > 0) && looked[j] > 0.0 { tcp.push(ms(zero) - looked[j]); looked[j] = 0.0; }
            }
        }
        (udp, tcp, sent.iter().filter(|s| **s > 0.0 && **s < secs * 1e3 - 1000.0).count())
    };
    let both = |what: &str, secs: f64| {
        let (w, l) = (Watch::new(), (0..5).map(|k| spawn(move || play(k, secs))).collect::<Vec<_>>());
        let (mut udp, mut tcp, mut lost) = (vec![], vec![], 0);
        for t in l { let (u, t, n) = t.join().unwrap(); udp.extend(u); tcp.extend(t); lost += n; }
        println!("{what} ({lost} without an answer; a thread of this PC waited up to {} ms for its turn)", w.late());
        (times("datagram", &mut udp), times("search for rooms", &mut tcp), lost)
    };
    let alone = both("500 players alone", 10.0);
    let stop = Arc::new(AtomicBool::new(false));
    let lookers: Vec<_> = (0..200u32).map(|k| { let stop = stop.clone(); spawn(move || {
        let from = Ipv4Addr::new(127, 50, (k / 10) as u8, 1);
        let s = loop { let s = dial(from, port).unwrap(); s.set_read_timeout(Some(Duration::from_secs(60))).unwrap(); let mut v = Visit { s, req: 0 }; assert_eq!(v.call(HELLO, &hello(super::TITLE, &format!("look{k}"), "")).0, HELLO_ACK); if v.call(SHOW_OPEN, &[1]).0 == SHOW_WELCOME { break v.s; } sleep(Duration::from_millis(200)); };
        let (mut v, mut lists, mut pages, mut bigs, mut bytes) = (Visit { s, req: 0 }, vec![], vec![], vec![], 0);
        while !stop.load(Relaxed) {
            let t = Instant::now();
            let l: Vec<u32> = { let (kind, b) = v.call(0x50, &o().u8(0).u16(0).u32(k * 7 % 200).u8(24).0); assert_eq!((kind, b[4]), (0xB0, 24)); let mut b = In(&b[5..]); (0..24).map(|_| { let id = b.u32().unwrap(); b.take(4 + 2 + 2 + 12 + 2 + 26); b.blob(); id }).collect() };
            lists.push(t.elapsed().as_secs_f64() * 1e3);
            let first = v.req + 1;
            for id in &l { v.say(0x52, &o().u32(*id).u8(2).0); }
            let mut left = 24;
            while left > 0 { let (kind, b) = read(&mut v.s).unwrap(); assert_eq!(kind, 0xB2); let mut b = In(&b); assert!(b.u32().unwrap() >= first); b.take(5); let (whole, at) = (b.u32().unwrap(), b.u32().unwrap()); bytes += b.0.len(); if at as usize + b.0.len() == whole as usize { left -= 1; } }
            pages.push(t.elapsed().as_secs_f64() * 1e3);
            let t = Instant::now();
            bytes += v.get(l[k as usize % 24], 1).unwrap().len();
            bigs.push(t.elapsed().as_secs_f64() * 1e3);
            v.notes(0x58, o().u32(l[0]).u32(0).u8(50));
        }
        (lists, pages, bigs, bytes)
    }) }).collect();
    sleep(Duration::from_secs(2));
    let t = Instant::now();
    let busy = both("500 players and 200 who look at pictures", 15.0);
    stop.store(true, Relaxed);
    let (mut lists, mut pages, mut bigs, mut bytes) = (vec![], vec![], vec![], 0);
    for l in lookers { let (a, b, c, n) = l.join().unwrap(); lists.extend(a); pages.extend(b); bigs.extend(c); bytes += n; }
    println!("the 200 got {} MB in {:.0} s", bytes >> 20, t.elapsed().as_secs_f64() + 2.0);
    times("a list", &mut lists);
    times("a page of 24 small pictures", &mut pages);
    times("a big picture", &mut bigs);
    assert!(alone.2 == 0 && busy.2 == 0 && busy.0 < 60.0 && busy.1 < 60.0);
}
