use std::env;
use std::fs;
use std::path::PathBuf;

fn main() {
    // Keep link.x away from any other memory.x on the search path.
    let src = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("memory.x");
    let out = PathBuf::from(env::var("OUT_DIR").unwrap());
    fs::copy(&src, out.join("memory.x")).expect("copy memory.x");
    println!("cargo:rustc-link-search={}", out.display());
    println!("cargo:rerun-if-changed={}", src.display());
}
