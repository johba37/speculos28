#!/bin/sh
# Run from the Ethereum app checkout after building the preview ELF.
set -eu
python -m pytest --device "${1:?Specify stax or nanosp}" -q \
    tests/functional/test_configuration_cmd.py::test_check_version \
    tests/functional/test_get_address.py::test_get_pk_checksum_follows_chain_id \
    tests/functional/test_get_address.py::test_get_pk_rejected \
    tests/functional/test_sign.py::test_1559 \
    tests/functional/test_sign.py::test_sign_reject \
    tests/functional/test_eip191.py::test_personal_sign_metamask
