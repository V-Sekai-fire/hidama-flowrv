#!/bin/sh
# Build the SolidCraft FlowRV guest with the input file compiled in.
#   build.sh <input.json> <out.elf>
# Run it in the RISC-V devshell (clang 21 + lld, unwrapped), with rustup's
# 1.99.1 toolchain and its riscv64gc-unknown-linux-gnu target installed:
#   nix develop github:V-Sekai-fire/interactor-motion-matching-guest --command sh build.sh in.json out.elf
# RV_SYSROOT is the manifest's 5-repository/riscv64-sysroot checkout
# (V-Sekai-fire/repository-riscv64-sysroot).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
RV_SYSROOT=${RV_SYSROOT:-$here/../../../../5-repository/riscv64-sysroot}
SYS=$(cd "$RV_SYSROOT/sysroot" && pwd)
GCCLIB="$SYS/lib/gcc-cross/14"
FLAGS="--target=riscv64-unknown-linux-gnu --sysroot=$SYS"
cc_wrap="$here/target/rv-cc"
mkdir -p "$here/target"
printf '#!/bin/sh\nexec clang %s -fuse-ld=lld -B%s -L%s "$@"\n' "$FLAGS" "$GCCLIB" "$GCCLIB" > "$cc_wrap"
chmod +x "$cc_wrap"
export CARGO_TARGET_RISCV64GC_UNKNOWN_LINUX_GNU_LINKER="$cc_wrap"
export CC_riscv64gc_unknown_linux_gnu=clang
export CFLAGS_riscv64gc_unknown_linux_gnu="$FLAGS"
export AR_riscv64gc_unknown_linux_gnu=llvm-ar
export SC_INPUT=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
cd "$here"
cargo +1.99.1 build --release
cp target/riscv64gc-unknown-linux-gnu/release/solidcraft-flowrv-guest "$2"
