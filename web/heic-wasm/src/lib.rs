// SPDX-License-Identifier: MIT
//! C-style WebAssembly exports around the `heifer` HEIC decoder. No imports, no network, no threads.
use std::cell::RefCell;

/// The largest iPhone photos have 48.8 million pixels. The page checks this before (web/src/sniff.js); a wrong header ends here.
const MAX_PIXELS: u64 = 50_000_000;

#[derive(Default)]
struct Out { w: u32, h: u32, rgba: Vec<u8>, err: Vec<u8> }

thread_local! {
    static INPUT: RefCell<Vec<u8>> = const { RefCell::new(Vec::new()) };
    static OUT: RefCell<Out> = RefCell::new(Out::default());
}

/// Reserve `len` bytes for the file and return where to copy it.
#[no_mangle]
pub extern "C" fn heic_input(len: usize) -> *mut u8 {
    INPUT.with(|i| {
        let mut i = i.borrow_mut();
        i.clear();
        i.resize(len, 0);
        i.as_mut_ptr()
    })
}

/// Decode the input to sRGB RGBA8. Returns 1 on success, 0 on failure (see `heic_err_*`).
#[no_mangle]
pub extern "C" fn heic_decode() -> u32 {
    let bytes = INPUT.with(|i| std::mem::take(&mut *i.borrow_mut()));
    let opts = heifer::Options { max_threads: 1, max_pixels: MAX_PIXELS };
    // Colour-managed first; fall back to raw code values for files heifer cannot colour-convert.
    let res = heifer::decode_srgb_rgba8(&bytes, &opts).or_else(|_| heifer::decode_rgba8(&bytes, &opts));
    OUT.with(|o| {
        let mut o = o.borrow_mut();
        *o = Out::default();
        match res {
            Ok(img) => {
                let (w, h) = (img.width as u32, img.height as u32);
                let n = w as usize * h as usize;
                if n == 0 || img.data.len() % n != 0 {
                    o.err = b"unexpected pixel layout".to_vec();
                    return 0;
                }
                o.rgba = match img.data.len() / n {
                    4 => img.data,
                    3 => img.data.chunks_exact(3).flat_map(|p| [p[0], p[1], p[2], 255]).collect(),
                    _ => { o.err = b"unexpected channel count".to_vec(); return 0; }
                };
                o.w = w;
                o.h = h;
                1
            }
            Err(e) => { o.err = e.to_string().into_bytes(); 0 }
        }
    })
}

#[no_mangle] pub extern "C" fn heic_width() -> u32 { OUT.with(|o| o.borrow().w) }
#[no_mangle] pub extern "C" fn heic_height() -> u32 { OUT.with(|o| o.borrow().h) }
#[no_mangle] pub extern "C" fn heic_rgba() -> *const u8 { OUT.with(|o| o.borrow().rgba.as_ptr()) }
#[no_mangle] pub extern "C" fn heic_err() -> *const u8 { OUT.with(|o| o.borrow().err.as_ptr()) }
#[no_mangle] pub extern "C" fn heic_err_len() -> usize { OUT.with(|o| o.borrow().err.len()) }
/// Free the decoded pixels.
#[no_mangle] pub extern "C" fn heic_free() { OUT.with(|o| *o.borrow_mut() = Out::default()) }
