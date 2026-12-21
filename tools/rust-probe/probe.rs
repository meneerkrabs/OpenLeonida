#![no_std]

#[panic_handler]
fn panic(_: &core::panic::PanicInfo<'_>) -> ! {
    // Link probe only: the wrapping arithmetic below has no panic path.
    loop {
        core::hint::spin_loop();
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn rust_probe(x: u32) -> u32 {
    x.wrapping_add(1)
}
