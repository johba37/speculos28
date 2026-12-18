#!/bin/sh
# Use a fresh checkout for every run. Only build ELFs for Speculos.
set -eu
example=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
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
git apply --check "$example/app-ethereum.patch"

build_app() {
    make -j"${JOBS:-4}" "$@" "build/$TARGET/bin/app.elf"
}

# Build both stock apps before touching the checkout. Clean between variants
# because the SDK does not track all permission and compiler flag changes.
for TARGET in stax nanos2; do
    export TARGET
    build_app
    cp "build/$TARGET/bin/app.elf" "$work/$TARGET-stock.elf"
    make clean
done
git apply "$example/app-ethereum.patch"
cp "$example/../../slip28-preview/slip28_preview.h" src/
for TARGET in stax nanos2; do
    export TARGET
    elf="build/$TARGET/bin/app.elf"
    build_app SPECULOS_SLIP28_PREVIEW=1 PATH_SLIP21_APP_LOAD_PARAMS=SLIP-0027
    cp "$elf" "$work/$TARGET-denied.elf"
    make clean
    build_app SPECULOS_SLIP28_PREVIEW=1
    python "$example/check_ethereum.py" "$elf" \
        --stock "$work/$TARGET-stock.elf" --denied "$work/$TARGET-denied.elf"
    device=$TARGET
    if [ "$TARGET" = nanos2 ]; then device=nanosp; fi
    sh "$example/regress.sh" "$device"
    make clean
done
