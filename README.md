# Speculos28

Test [SLIP-0028](https://github.com/satoshilabs/slips/pull/2136) derivation in a Ledger app using a modified Speculos simulator. The included ARM app checks two [ERC-8499 test vectors](https://github.com/ethereum/ERCs/blob/899c3000c277870836e9985f36102da250c09cb4/assets/erc-8499/vectors.json) for Ethereum account 0, an ML-DSA-65 seed and an application secret. It reports pass or fail without printing the derived bytes.

**[Download the developer kit](https://github.com/johba37/speculos28/releases/download/slip28-preview2/speculos-slip28-preview2.tar.gz)** · [Checksum](https://github.com/johba37/speculos28/releases/download/slip28-preview2/speculos-slip28-preview2.sha256) · [Integration guide](slip28-preview/README.md) · [Release notes](https://github.com/johba37/speculos28/releases/tag/slip28-preview2)

This unofficial preview is for simulator builds and public test phrases only. Mode `0x80` is experimental. Keep it out of hardware builds. The simulator derives key inputs. Your app handles key generation, signing and user approval.

## Try it on Ubuntu 24.04

Use Python 3.11 or later and a fresh virtual environment. The wheel provides the same package and command as upstream Speculos. The developer kit includes the compiled launcher, so you can run the probe without a compiler or Ledger SDK.

```sh
set -e
sudo apt-get install -y curl python3-venv qemu-user-static
base=https://github.com/johba37/speculos28/releases/download/slip28-preview2
curl -fLO "$base/speculos-slip28-preview2.tar.gz"
curl -fLO "$base/speculos-slip28-preview2.sha256"
sha256sum -c speculos-slip28-preview2.sha256
tar -xzf speculos-slip28-preview2.tar.gz
cd speculos-slip28-preview2
python3 -m venv .venv
. .venv/bin/activate
python -m pip install ./dist/speculos-*.whl
speculos-slip28-check
```

The check exits with status 0 on success and prints the following line.

```text
PASS: stax API 27 matched the ERC-8499 ML-DSA-65 seed and account secret.
```

Use `--model flex`, `--model apex_p`, `--model nanox` or `--model nanosp` to change the simulated device. The preview has been tested on Linux x86-64 with Python 3.12. VNC is omitted.

## Develop an app

**Preview 2 fixes a crash in SDK builds.** If you copied the Preview 1 header into an app, replace it with [slip28_preview.h](slip28-preview/slip28_preview.h) and rebuild. The corrected encoder resolves relocated strings in flash. The simulator ABI is unchanged.

[Run the Ethereum integration tests](examples/ethereum/README.md) to check the actual Ledger Ethereum app on simulated Stax and Nano S+. The tests build stock, permission-denied and preview variants and exercise existing Ethereum signing and rejection flows.

- [Integrate the C path encoder](slip28-preview/README.md#integrate-a-ledger-app) and declare the SLIP-0021 permission and prefix.
- [Inspect the ARM probe](slip28-preview/probe.c) or the [derivation code](speculos/src/bolos/hdkey/src/hdkey_slip28.c). Each call returns a 32-byte secret. Labels are limited to 110 bytes.
- [Review the byte encoding](speculos/docs/user/usage.md#experimental-slip-0028-derivation) for account, UTXO and application paths. The preview does not manage stateful signatures.

## leanSPHINCS experiment

[Generate a leanSPHINCS key and sign a test transfer in the simulated Ethereum app](examples/lean-sphincs/README.md). This separate source example uses the Preview 2 wheel on Nano X, Nano S+ and Stax. It supports the upstream wallet path and experimental SLIP-0028 labels. The test checks signatures against the upstream Python signer and EVM verifier offline. Use public fixtures only.

## Source and build

The [speculos](speculos/) directory contains [LedgerHQ/speculos at 7c7b4e1](https://github.com/LedgerHQ/speculos/tree/7c7b4e1ddba4cff1a0b80d53f3fd348c266b789c) with [the patch](speculos-slip28.patch) already applied. Follow the [build instructions](slip28-preview/README.md#rebuild) to build from a checkout. Only the developer kit release asset includes the wheel. GitHub's automatic source archives contain the source tree.

See [COPYING](speculos/COPYING), [COPYING.LESSER](speculos/COPYING.LESSER), [OpenSSL notices](slip28-preview/LICENSE.openssl) and [blst notices](slip28-preview/LICENSE.blst). This product includes software developed by the OpenSSL Project for use in the OpenSSL Toolkit (http://www.openssl.org/).
