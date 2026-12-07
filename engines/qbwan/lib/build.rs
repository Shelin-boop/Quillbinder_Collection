// The link settings of libqbwan per system: Linux finds nothing outside the base system and its own folder (RUNPATH
// $ORIGIN, as the engine packages' libraries); Android's library is aligned for 16 KB pages (Android 15 and later).
fn main() {
    let target = std::env::var("TARGET").unwrap_or_default();
    if target.contains("linux-gnu") {
        println!("cargo:rustc-cdylib-link-arg=-Wl,-soname,libqbwan.so");
        println!("cargo:rustc-cdylib-link-arg=-Wl,--enable-new-dtags");
        println!("cargo:rustc-cdylib-link-arg=-Wl,-rpath,$ORIGIN");
    }
    if target.contains("android") {
        println!("cargo:rustc-cdylib-link-arg=-Wl,-soname,libqbwan.so");
        println!("cargo:rustc-cdylib-link-arg=-Wl,-z,max-page-size=16384");
    }
}
