#!/bin/sh
# Simulator only. Produce one Ethereum ELF in the ignored dist directory.
set -eu
example=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
root=$(CDPATH= cd -- "$example/../.." && pwd)
TARGET=${TARGET:-nanox}
case "$TARGET" in
    nanox|nanos2|stax) ;;
    *) echo "Use TARGET=nanox, nanos2 or stax" >&2; exit 2 ;;
esac
export TARGET
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
checkout() {
    git init -q "$work/$1"
    git -C "$work/$1" fetch -q --depth=1 "https://github.com/LedgerHQ/$1.git" "$2"
    git -C "$work/$1" checkout -q --detach "$2"
}
checkout app-ethereum 692cf0f760171281234b75ae353ad1aa9e03cded
checkout ledger-secure-sdk 6748542c2e1e611f8cf49d5305a945209dc50b3f
export BOLOS_SDK="$work/ledger-secure-sdk"
cd "$work/app-ethereum"
git submodule update --init --depth=1 ethereum-plugin-sdk
git apply "$example/app-ethereum.patch"
cp "$example"/lean_*.c "$example"/lean_*.h "$root/slip28-preview/slip28_preview.h" src/
make -j"${JOBS:-4}" SPECULOS_LEANSPHINCS=1 "build/$TARGET/bin/app.elf"
mkdir -p "$root/dist/lean-sphincs"
elf="$root/dist/lean-sphincs/$TARGET.elf"
cp "build/$TARGET/bin/app.elf" "$elf"
python "$example/check.py" "$elf" "$@"
