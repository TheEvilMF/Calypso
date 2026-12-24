//! The manifest: UTF-8 and long names everywhere, and Windows' newer heap, with which the compiler needs half its time (src/rustc.rs).
fn main() {
    let d = std::env::var("CARGO_MANIFEST_DIR").unwrap();
    println!("cargo:rerun-if-changed=maker.manifest");
    println!("cargo:rustc-link-arg-bins=/MANIFEST:EMBED");
    println!("cargo:rustc-link-arg-bins=/MANIFESTINPUT:{d}\\maker.manifest");
}
