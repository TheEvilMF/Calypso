// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The exe's icon: branding\calypso.ico (the project's logo), compiled with the Windows SDK's rc.exe (on the PATH
// after tools\env.bat) and linked in as resource 1. Without rc.exe the exe builds without an icon.
use std::{env, fs, path::PathBuf, process::Command};

fn main() {
    let root = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap()).join("..").join("..").join("..");
    let ico = root.join("branding").join("calypso.ico");
    println!("cargo:rerun-if-changed={}", ico.display());
    let out = PathBuf::from(env::var("OUT_DIR").unwrap());
    let rc = out.join("calypso.rc");
    let ico_s = fs::canonicalize(&ico).map(|p| p.to_string_lossy().replace("\\\\?\\", "")).unwrap_or_default();
    if ico_s.is_empty() { println!("cargo:warning=branding\\calypso.ico missing: no exe icon"); return; }
    fs::write(&rc, format!("1 ICON \"{}\"\n", ico_s.replace('\\', "\\\\"))).unwrap();
    let res = out.join("calypso.res");
    let ok = Command::new("rc.exe").arg("/nologo").arg("/fo").arg(&res).arg(&rc).status().map(|s| s.success()).unwrap_or(false);
    if ok { println!("cargo:rustc-link-arg-bins={}", res.display()); } else { println!("cargo:warning=rc.exe failed or not found: no exe icon"); }
}
