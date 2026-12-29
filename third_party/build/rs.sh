set -e
. /home/claude/bld/env.sh
unset CC CXX AR RANLIB STRIP NM WINDRES
export PATH=/root/.cargo/bin:$PATH
T=x86_64-pc-windows-gnullvm
cd $SRC/resvg/crates/c-api
export RUSTC_BOOTSTRAP=1
export CARGO_TARGET_X86_64_PC_WINDOWS_GNULLVM_LINKER=$TC/bin/x86_64-w64-mingw32-clang
export CC_x86_64_pc_windows_gnullvm=$TC/bin/x86_64-w64-mingw32-clang AR_x86_64_pc_windows_gnullvm=$TC/bin/x86_64-w64-mingw32-ar
export RUSTFLAGS="-Cpanic=abort -Ccodegen-units=1"
export CARGO_PROFILE_RELEASE_OPT_LEVEL=2 CARGO_PROFILE_RELEASE_LTO=false CARGO_PROFILE_RELEASE_DEBUG=false
cargo rustc --release --target $T --target-dir $B/resvg -Zbuild-std=std,panic_abort --crate-type staticlib
cp $B/resvg/$T/release/libresvg.a $P/lib/; cp resvg.h $P/include/
