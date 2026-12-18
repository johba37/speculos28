#define _SDK_2_0_

#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <cmocka.h>

#include "../utils.h"
#include "appflags.h"
#include "bolos/os_bip32.h"
#include "bolos/os_hdkey.h"
#include "emulate.h"
#include "environment.h"

extern uint8_t *mock_derivation_path;
extern size_t mock_derivation_path_len;

enum { ACCOUNT, UTXO, APPLICATION };

typedef struct {
  uint8_t kind;
  const char *labels[8];
} test_path_t;

static const test_path_t account = {
  ACCOUNT, { "60", "2", "default", "ML-DSA-44", "0", "seed" }
};

typedef struct {
  _Alignas(uint32_t) uint8_t bytes[256];
  size_t len;
} encoded_path_t;

static encoded_path_t encode(test_path_t path)
{
  encoded_path_t encoded = { .bytes = "\0SLIP-0028", .len = 10 };
  encoded.bytes[encoded.len++] = path.kind;
  size_t count_offset = encoded.len++;
  for (size_t i = 0; i < ARRAY_SIZE(path.labels) && path.labels[i]; i++) {
    size_t len = strlen(path.labels[i]);
    assert_true(encoded.len + 1 + len <= sizeof(encoded.bytes));
    encoded.bytes[count_offset]++;
    encoded.bytes[encoded.len++] = len;
    memcpy(encoded.bytes + encoded.len, path.labels[i], len);
    encoded.len += len;
  }
  return encoded;
}

static int setup(void **state)
{
  (void)state;
  // BIP39 "all" twelve times, as in the SLIP21 and SLIP27 test vectors.
  assert_int_equal(
      setenv("SPECULOS_SEED",
             "c76c4ac4f4e4a00d6b274d5c39c700bb4a7ddc04fbc6f78e85ca75007b5b495f"
             "74a9043eeb77bdd53aa6fc3a0e31462270316fa04b8c19114c8798706cd02ac8",
             1),
      0);
  init_environment();
  app_flags = 0;
  return 0;
}

static bolos_err_t derive(const uint32_t *path, size_t len, uint8_t *out,
                          size_t out_len)
{
  return sys_hdkey_derive(HDKEY_DERIVE_MODE_SLIP28, CX_CURVE_NONE, path, len,
                          out, out_len, NULL, 0, NULL, 0);
}

static void test_vectors(void **state)
{
  (void)state;
  // Generated with key(node_at([...])) from satoshilabs/slips
  // slip-0027/testvectors.py, substituting SLIP28 paths (draft 151c75c).
  // Compare the entire leaf, including the bytes after short SLIP27 inputs.
  static const struct {
    test_path_t path;
    const char *expected;
  } vectors[] = {
    { { ACCOUNT, { "60", "2", "default", "ML-DSA-44", "0", "seed" } },
      "cd21ef7d2532f9c4124b0b9f1ef9fae046167726d9dbb31e5280f2909b509bd4" },
    { { UTXO,
        { "0", "2", "p2mr", "SLH-DSA-SHAKE-128s", "1", "14", "SK.seed" } },
      "ee2d9b79e554b1e63e4a25a12f9bc8e841c8381bffbe742661067df7fe85e9f0" },
    { { UTXO,
        { "0", "2", "p2mr", "SLH-DSA-SHAKE-128s", "0", "14", "SK.seed" } },
      "5443f8b67cf84ff8c40ee9795131711ef1c8b0cec9ef21628db18934c316ac41" },
    { { ACCOUNT, { "1815", "0", "default", "ML-KEM-768", "2147483648", "d" } },
      "22119731d47200ebf6e4412efe78f96eea46d2fa308bce63973547dde1c344f8" },
    { { ACCOUNT, { "1815", "0", "default", "ML-KEM-768", "2147483648", "z" } },
      "a224b13fb219607bf23d918530b4ad815d1dc235a939795f46bc99967c12c922" },
    { { APPLICATION, { "60", "2", "ExampleApp", "view", "0" } },
      "fe7682c519fdc08241b9c803a397745c723b67c1e7eaaae037f5045a17a358b0" },
  };

  for (size_t i = 0; i < ARRAY_SIZE(vectors); ++i) {
    encoded_path_t encoded = encode(vectors[i].path);
    const uint32_t *path = (const uint32_t *)encoded.bytes;
    uint8_t key[33];
    uint8_t expected[32];
    assert_int_equal(
        hexstr2bin(vectors[i].expected, expected, sizeof(expected)), 32);
    memset(key, 0xa5, sizeof(key));
    assert_int_equal(derive(path, encoded.len, key, sizeof(key)), 0);
    assert_memory_equal(key, expected, 32);
    assert_int_equal(key[32], 0xa5);

    memset(key, 0, sizeof(key));
    assert_int_equal(
        sys_os_perso_derive_node_with_seed_key(HDW_SLIP28, CX_CURVE_NONE, path,
                                               encoded.len, key, NULL, NULL, 0),
        0);
    assert_memory_equal(key, expected, 32);
    assert_int_equal(key[32], 0);
  }
}

static void test_invalid_paths(void **state)
{
  (void)state;
  const uint8_t untouched[32] = { 0 };
  uint8_t key[32] = { 0 };
  static const test_path_t invalid[] = {
    { ACCOUNT, { "2147483648", "0", "s", "m", "0", "seed" } },
    { ACCOUNT, { "0", "01", "s", "m", "0", "seed" } },
    { ACCOUNT, { "0", "1", "s", "m", "00", "seed" } },
    { ACCOUNT, { "0", "1", "s", "m", "-", "seed" } },
    { ACCOUNT, { "0", "1", "s", "m", "0", "" } },
    { ACCOUNT, { "0", "1", "s", "m", "0" } },
    { UTXO, { "0", "1", "s", "m", "2", "14", "seed" } },
    { UTXO, { "0", "1", "s", "m", "0", "14" } },
    { APPLICATION, { "60", "0" } },
    { 3, { "0", "1", "s", "m", "0", "seed" } },
  };
  for (size_t i = 0; i < ARRAY_SIZE(invalid); ++i) {
    encoded_path_t bad = encode(invalid[i]);
    assert_int_equal(derive((const uint32_t *)bad.bytes, bad.len, key, 32),
                     0x4210);
    assert_memory_equal(key, untouched, 32);
  }

  encoded_path_t valid = encode(account);
  const uint32_t *path = (const uint32_t *)valid.bytes;
  for (size_t len = 1; len < valid.len; ++len) {
    assert_int_equal(derive(path, len, key, 32), 0x4210);
  }
  assert_int_equal(derive(NULL, 0, key, 32), 0x420e);
  assert_int_equal(derive(path, 0, key, 32), 0x420e);
  assert_int_equal(derive(path, valid.len, key, 31), 0x4212);
  assert_int_equal(derive(path, valid.len + 1, key, 32), 0x4210);
  uint8_t extra[32] = { 0 };
  assert_int_equal(sys_hdkey_derive(HDKEY_DERIVE_MODE_SLIP28, CX_CURVE_NONE,
                                    path, valid.len, key, 32, extra, 32, NULL,
                                    0),
                   0x420e);
  assert_int_equal(sys_hdkey_derive(HDKEY_DERIVE_MODE_SLIP28, CX_CURVE_NONE,
                                    path, valid.len, key, 32, NULL, 0, extra,
                                    32),
                   0x420e);
  valid.bytes[9] = '7';
  assert_int_equal(derive(path, valid.len, key, 32), 0x4210);
  assert_memory_equal(key, untouched, 32);
}

static void test_label_length(void **state)
{
  (void)state;
  char script[112];
  test_path_t request = account;
  request.labels[2] = script;
  memset(script, 'a', 111);
  script[111] = 0;
  uint8_t key[32], expected[32];
  encoded_path_t path = encode(request);
  assert_int_equal(derive((const uint32_t *)path.bytes, path.len, key, 32),
                   0x4210);
  script[110] = 0;
  path = encode(request);
  hexstr2bin("f892930e3299bf13cad6afec2fe1b02c8b944c00dd606d389a8f51b1724f1a70",
             expected, 32);
  assert_int_equal(derive((const uint32_t *)path.bytes, path.len, key, 32), 0);
  assert_memory_equal(key, expected, 32);
}

static void test_app_permissions(void **state)
{
  (void)state;
  uint8_t permissions[] = "\x08\x8a\0SLIP-0028";
  encoded_path_t valid = encode(account);
  const uint32_t *path = (const uint32_t *)valid.bytes;
  uint8_t key[32] = { 0 };
  const uint8_t untouched[32] = { 0 };
  mock_derivation_path = permissions;
  mock_derivation_path_len = sizeof(permissions) - 1;
  permissions[0] = HDKEY_DERIVE_AUTH_ED25519;
  assert_int_equal(derive(path, valid.len, key, 32), 0x4215);
  mock_derivation_path_len = 1;
  assert_int_equal(derive(path, valid.len, key, 32), 0x4215);
  mock_derivation_path_len = sizeof(permissions) - 1;
  permissions[0] = HDKEY_DERIVE_AUTH_SLIP21;
  permissions[11] = '7';
  assert_int_equal(derive(path, valid.len, key, 32), 0x4215);
  assert_memory_equal(key, untouched, 32);
  permissions[11] = '8';
  assert_int_equal(derive(path, valid.len, key, 32), 0);
  mock_derivation_path = NULL;
  mock_derivation_path_len = 0;
}

int main(void)
{
  const struct CMUnitTest tests[] = {
    cmocka_unit_test(test_vectors),
    cmocka_unit_test(test_invalid_paths),
    cmocka_unit_test(test_label_length),
    cmocka_unit_test(test_app_permissions),
  };
  return cmocka_run_group_tests(tests, setup, NULL);
}
