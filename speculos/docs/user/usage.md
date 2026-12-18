---
sort: 1
---

# Usage

> New to Speculos? Start with the [Quickstart](quickstart.md), which covers
> installation and running an app on every platform.

After having [installed the requirements and built](../installation/build.md) speculos
(or `pip install speculos`), run an app. With applications built by recent SDKs,
Speculos **automatically detects** the targeted device:

```shell
./speculos.py path/to/app.elf
```

> A demo app, `apps/boil.elf`, is bundled in the source tree if you just want to
> try Speculos without building or fetching an app:
> `./speculos.py apps/boil.elf`.

The docker image can also be used directly, as detailed in the specific [docker documentation page](docker.md).

For all options, pass the `-h` or `--help` flag.

## Keyboard control

- The keyboard left and right arrow keys are used instead of the Nano buttons.
  The down arrow can also be used as a more convenient shortcut.
- The `Q` key exits the application.

## Display

Several display options are available through the `--display` parameter:

- `qt`: default, requires a X server
- `headless`: nothing is displayed
- `text`: the UI is displayed in the console (handy on Windows)

These options can be used along `--vnc-port` which spawns a VNC server on the
specified port. macOS users should also add `--vnc-password <password>` if using
the built-in VNC client because unauthenticated sessions doesn't seem to be
supported (issue #34).

A recording of the screen can be saved as a GIF file thanks to the
`tools/gif-recorder.py` script.

## App name and version

On a real device, some parameters specific to the app to be installed (name and
version, icon, allowed derivation paths, etc.) are given during the
installation. This information isn't embedded in the .elf file itself and thus
cannot be retrieved by speculos.

The default app name and version are respectively `app` `1.33.7`, but these
values can be set through the `SPECULOS_APPNAME` environment variable. For
instance:

```shell
$ SPECULOS_APPNAME=blah:1.2.3.4 ./speculos.py ./apps/boil.elf &
$ echo 'b0 01 00 00 00' \
  | LEDGER_PROXY_ADDRESS=127.0.0.1 LEDGER_PROXY_PORT=9999 ledgerctl send - \
  | xxd -r -ps \
  | hd
00000000  01 04 62 6c 61 68 07 31  2e 32 2e 33 2e 34 01 00  |..blah.1.2.3.4..|
00000010  90 00                                             |..|
00000012
```

## Experimental SLIP-0028 derivation

This build implements the [SLIP-0028 draft at 151c75c](https://github.com/satoshilabs/slips/blob/151c75c6389cad2ec5649fa6ff9a174ad7da7472/slip-0028.md).
Mode `0x80` and the byte encoding below are local to Speculos. Keep calls behind
a simulator-only build flag. The [Ledger SDK](https://github.com/LedgerHQ/ledger-secure-sdk/blob/master/include/os_hdkey.h)
does not assign this mode to SLIP-0028.

The simulator derives one 32-byte [SLIP-0021](https://github.com/satoshilabs/slips/blob/master/slip-0021.md)
secret from its configured seed. For key generation, call once per input label
and take the leading bytes required by the [SLIP-0027 registry](https://github.com/satoshilabs/slips/blob/master/slip-0027.md#scheme-registry).
For example, ML-DSA-44 uses all 32 bytes of `seed`. SLH-DSA-SHAKE-128s uses
the first 16 bytes each of `SK.seed`, `SK.prf` and `PK.seed`. The app chooses
valid labels for the coin and scheme and performs key generation.

Start the path with the ten bytes `\0SLIP-0028`, then one byte for the kind and
one byte for the number of following labels. Encode each label as a one-byte
length and 1–110 bytes of data. Only the purpose and the individual labels enter
the derivation. Use distinct application and script labels to avoid collisions.

| Kind | Labels after the purpose |
| --- | --- |
| 0 (account) | coin, account, script, scheme, key index, input |
| 1 (UTXO) | coin, account, script, scheme, change, address index, input |
| 2 (application) | coin, account, application, then any application-defined labels up to 255 labels total |

Encode integers as decimal ASCII without leading zeros. Use the unhardened
SLIP-0044 coin number and change `0` or `1`. Apps with derivation restrictions
need SLIP-0021 permission and a matching byte prefix such as `\0SLIP-0028`.

This example derives the ML-DSA-44 seed for coin 60, account 2 and key 0.
The path length counts bytes. Pass no chain code or seed override.

```c
static bolos_err_t derive_example(uint8_t out[32])
{
    _Alignas(uint32_t) static const uint8_t path[] = {
        0, 'S', 'L', 'I', 'P', '-', '0', '0', '2', '8',
        0, 6,
        2, '6', '0',
        1, '2',
        7, 'd', 'e', 'f', 'a', 'u', 'l', 't',
        9, 'M', 'L', '-', 'D', 'S', 'A', '-', '4', '4',
        1, '0',
        4, 's', 'e', 'e', 'd'
    };
    return sys_hdkey_derive((HDKEY_derive_mode_t)0x80, CX_CURVE_NONE,
                            (const uint32_t *)path, sizeof(path),
                            out, 32, NULL, 0, NULL, 0);
}
```

Check for a zero return value before using the output. The older
`os_perso_derive_node_with_seed_key` syscall accepts the same mode and path,
requires a 32-byte output buffer, and throws on failure. Existing
`HDW_SLIP21` calls continue to treat the whole buffer as one label.

## Loading a library app (example: Bitcoin Testnet)

Some apps call into another app at runtime (`os_lib_call`). Pass the dependency
with `-l name:path` (the name is optional if present in the ELF metadata). For
example, the Bitcoin Testnet app depends on the Bitcoin app:

```shell
./speculos.py ./apps/btc-test.elf -l Bitcoin:./apps/btc.elf
```

> `btc-test.elf` and `btc.elf` are **not bundled** with Speculos; build them from
> [`app-bitcoin-new`](https://github.com/LedgerHQ/app-bitcoin-new) (see
> [Get an app to run](getting_an_app.md)). The `-l` mechanism itself works with
> any app and its library dependency.

## OCR

OCR is available for Nano X, Nano S+, Flex, Stax and Apex+ with built-in character recognition.
