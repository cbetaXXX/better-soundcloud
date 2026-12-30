//! # `soundcore` — the Better SoundCloud core.
//!
//! The single Rust owner of everything the native clients are forbidden to do
//! themselves (constitution I): networking, `oauth_token` lifecycle, SQLite and the
//! audio cache, decoding, DSP and player state. The only public boundary is the
//! versioned C ABI in [`ffi`]; `apps/windows`, `apps/android` and `apps/linux` link
//! the `cdylib`/`staticlib` artifact through `core/include/soundcore.h` and never
//! import these modules.
//!
//! Dependencies inside the crate point strictly top-down (plan.md "Hard Layer
//! Boundaries"): `ffi -> {api, auth, cache, decode, dsp}` and `api -> auth`; `dsp`
//! knows nothing about the other modules.

pub mod api;
pub mod auth;
pub mod cache;
pub mod decode;
pub mod dsp;
pub mod ffi;

#[cfg(test)]
mod tests {
    //! Compile-and-link smoke tests for the core skeleton (T001).
    //!
    //! This test target is linked against `soundcore` built as an `rlib`. If a `mod`
    //! declaration in `lib.rs` points at a missing or unparsable `mod.rs`, the target
    //! fails to build before a single test runs. The assertions below pin the
    //! properties that the native clients and the following tasks rely on.

    /// Domain modules in the order declared in `lib.rs` (plan.md "Project Structure").
    const DOMAIN_MODULES: [&str; 6] = ["api", "auth", "cache", "decode", "dsp", "ffi"];

    /// `contracts/core-c-api.h` and every client task address the artifact as
    /// `soundcore.dll` / `libsoundcore.so` / `libsoundcore.a`; cargo derives those
    /// file names from the crate name.
    #[test]
    fn crate_name_matches_c_abi_contract() {
        assert_eq!(env!("CARGO_PKG_NAME"), "soundcore");
    }

    /// Each planned domain module lives in its own directory with a `mod.rs`, exactly
    /// as laid out in plan.md (no flat `api.rs` files, no nested crates).
    #[test]
    fn domain_modules_follow_plan_layout() {
        let src = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("src");
        for module in DOMAIN_MODULES {
            let mod_rs = src.join(module).join("mod.rs");
            assert!(mod_rs.is_file(), "missing {}", mod_rs.display());
        }
    }
}
