# Speculos SLIP-0028 developer preview 2

Run a Ledger app against an experimental derivation syscall. The included ARM app checks the ML-DSA-65 seed for Ethereum account 0 and a separate application secret against [ERC-8499 test vectors](https://github.com/ethereum/ERCs/blob/899c3000c277870836e9985f36102da250c09cb4/assets/erc-8499/vectors.json). It reports only success or failure.

This is an unofficial simulator build. Use public test phrases only. Never install the probe or the preview mode on a device. The preview derives key inputs. It does not generate post-quantum signatures, discover accounts or manage stateful signing keys.

## Quick start on Ubuntu 24.04

Run from the root of the extracted archive. Use a fresh virtual environment because the wheel provides the same Python package and command as upstream Speculos. Python 3.11 or later is required. The preview was tested on Linux x86-64 with Python 3.12. Pip downloads the Python dependencies.

```sh
sha256sum -c SHA256SUMS
sudo apt-get install -y python3-venv qemu-user-static
python3 -m venv .venv
. .venv/bin/activate
python -m pip install ./dist/speculos-*.whl
speculos-slip28-check
```

A successful run prints `PASS: stax API 27 matched the ERC-8499 ML-DSA-65 seed and account secret.` A mismatch returns a nonzero exit code for CI. Use `--model flex`, `--model apex_p`, `--model nanox` or `--model nanosp` to select another model. The probe runs headless with a fixed public test phrase and requires no compiler. This wheel omits the optional VNC server.

## Integrate a Ledger app

Preview 2 fixes a crash when the Ledger SDK relocates pointers in a table of label strings. Replace any copy of the Preview 1 header and rebuild your app. The simulator mode and encoding are unchanged. The [Ethereum integration test](../examples/ethereum/README.md) builds and checks the Ledger Ethereum app on Stax and Nano S+.

1. Copy `slip28-preview/slip28_preview.h` into the app's include directory. Configure an explicit simulator-only build. With an SDK using [Makefile.app_params](https://github.com/LedgerHQ/ledger-secure-sdk/blob/master/Makefile.app_params), add the following before the standard app makefile. Keep the existing BIP32 restrictions. The SDK supports one SLIP21 prefix, so check existing settings before replacing one.

```make
ifeq ($(SPECULOS_SLIP28_PREVIEW),1)
  DEFINES += SPECULOS_SLIP28_PREVIEW
  CURVE_APP_LOAD_PARAMS += slip21
  PATH_SLIP21_APP_LOAD_PARAMS = "SLIP-0028"
endif
```

2. In the simulator build, use the SDK's `sys_hdkey_derive` wrapper. This example uses a fixed public test path. Validate the account type, account, scheme and index in your app before accepting any variable path. Keep the derived secret inside the app, check the return value, and erase the buffer after use.

```c
#ifdef SPECULOS_SLIP28_PREVIEW
#include "os.h"
#include "os_hdkey.h"
#include "slip28_preview.h"

static bolos_err_t derive_test_input(uint8_t out[32])
{
    const slip28_label_t labels[] = {
        SLIP28_LITERAL("60"), SLIP28_LITERAL("0"),
        SLIP28_LITERAL("mldsa65-v1"), SLIP28_LITERAL("ML-DSA-65"),
        SLIP28_LITERAL("0"), SLIP28_LITERAL("seed")
    };
    uint32_t path[32];
    size_t n = slip28_encode(path, sizeof(path), SLIP28_ACCOUNT, labels, 6);
    if (!n) return 0x420e;
    return sys_hdkey_derive((HDKEY_derive_mode_t)SPECULOS_SLIP28_MODE,
                            CX_CURVE_NONE, path, n, out, 32, NULL, 0, NULL, 0);
}
#endif
```

3. Build your app with `SPECULOS_SLIP28_PREVIEW=1` and run `speculos --display headless path/to/app.elf` in the activated environment. Use an isolated development machine or container. Speculos can listen for network requests on all interfaces. The probe uses a minimal test harness, so it does not require the Ledger SDK. The sample Makefile and SDK integration are guidance for your own app.

## Compatibility and troubleshooting

- [Speculos base 7c7b4e1](https://github.com/LedgerHQ/speculos/tree/7c7b4e1ddba4cff1a0b80d53f3fd348c266b789c) plus `speculos-slip28.patch`. The wheel version `0.27.9.dev2+slip28.g7c7b4e1` identifies this local preview only.
- [SLIP-0028 revision 151c75c](https://github.com/satoshilabs/slips/blob/151c75c6389cad2ec5649fa6ff9a174ad7da7472/slip-0028.md). Mode `0x80` and byte framing are experimental. See `speculos/docs/user/usage.md` for the encoding. Each label is limited to 110 bytes, including when an ERC permits longer labels.
- [ERC-8499 revision 899c3000](https://github.com/ethereum/ERCs/blob/899c3000c277870836e9985f36102da250c09cb4/ERCS/erc-8499.md). Older HKDF drafts derive different keys. This preview covers stateless input derivation and account secrets only.
- Check `command -v qemu-arm-static` and `python -m pip show speculos` if setup fails. Probe exits 1, 2 and 3 indicate encoding failure, syscall error and output mismatch. Exits 11, 12 and 13 are the corresponding errors for the application secret. An app receiving `0x4215` should check its derivation permission and prefix.
- Pin this wheel by file and digest in CI. Keep it separate from production builds. To switch back, deactivate the virtual environment.

## Rebuild

The archive already contains patched source. Use `speculos-slip28.patch` only with a fresh checkout of the base. Follow `speculos/docs/installation/build.md` for the compiler and QEMU prerequisites. For wheel packaging, use a Python environment with setuptools and wheel installed. Run these commands from the archive root.

```sh
cmake -S speculos -B speculos/build -DCMAKE_TOOLCHAIN_FILE=gcc-arm.cmake
cmake --build speculos/build --target openssl cmocka blst
cmake --build speculos/build -j4
ctest --test-dir speculos/build --output-on-failure
./slip28-preview/build-probe.sh
python3 slip28-preview/build-wheel.py
```

The build pulls dependencies pinned by hash in `speculos/CMakeLists.txt`. The launcher includes software developed by the OpenSSL Project for use in the OpenSSL Toolkit (http://www.openssl.org/). See `speculos/COPYING`, `speculos/COPYING.LESSER`, `slip28-preview/LICENSE.openssl` and `slip28-preview/LICENSE.blst` for notices.
