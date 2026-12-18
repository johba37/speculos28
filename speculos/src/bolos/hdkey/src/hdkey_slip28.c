/**
 * @file hdkey_slip28.c
 * @brief Derivation of SLIP-0027 inputs and application secrets under
 * SLIP-0028. https://github.com/satoshilabs/slips/pull/2136
 */

#define _SDK_2_0_

#include "hdkey_slip28.h"
#include "environment.h"
#include "os_bip32.h"
#include <string.h>

#define MAX_LABEL_LEN 110u
#define KEY_LEN       (CX_SHA512_SIZE / 2)

static const uint8_t purpose[] = "\0SLIP-0028";
#define PURPOSE_LEN (sizeof(purpose) - 1)

enum path_kind { ACCOUNT = 0, UTXO = 1, APPLICATION = 2 };

static bool is_decimal(const uint8_t *label, size_t len)
{
  if (len > 1 && label[0] == '0') {
    return false;
  }
  for (size_t i = 0; i < len; i++) {
    if (label[i] < '0' || label[i] > '9') {
      return false;
    }
  }
  return true;
}

static bool valid_label(uint8_t kind, size_t level, const uint8_t *label,
                        size_t len)
{
  if (level == 0) {
    // A SLIP44 coin type without the hardening bit.
    return is_decimal(label, len) &&
           (len < 10 || (len == 10 && memcmp(label, "2147483647", 10) <= 0));
  }
  if (level == 1 || (kind == ACCOUNT && level == 4) ||
      (kind == UTXO && level == 5)) {
    return is_decimal(label, len); // account, key index or address index
  }
  if (kind == UTXO && level == 4) {
    return len == 1 && (label[0] == '0' || label[0] == '1');
  }
  // Script, scheme, input and application labels are supplied by the app.
  return true;
}

// The count prevents a truncated path from silently selecting another key.
// All current SLIP27 registry entries use a single input label.
static bool valid_header(const uint8_t *path, size_t len)
{
  if (path == NULL || len < PURPOSE_LEN + 2 ||
      memcmp(path, purpose, PURPOSE_LEN) != 0) {
    return false;
  }
  const uint8_t kind = path[PURPOSE_LEN];
  const uint8_t count = path[PURPOSE_LEN + 1];
  return (kind == ACCOUNT && count == 6) || (kind == UTXO && count == 7) ||
         (kind == APPLICATION && count >= 3);
}

// Keep the HMAC state local so the last parent's derivation key can be erased.
static bool hmac_sha512(const uint8_t *key, size_t key_len, const uint8_t *data,
                        size_t len, uint8_t *node)
{
  cx_hmac_ctx ctx;
  size_t out_len = CX_SHA512_SIZE;
  bool ok = spec_cx_hmac_init(&ctx, CX_SHA512, key, key_len) &&
            spec_cx_hmac_update(&ctx, data, len) &&
            spec_cx_hmac_final(&ctx, node, &out_len) &&
            out_len == CX_SHA512_SIZE;
  explicit_bzero(&ctx, sizeof(ctx));
  return ok;
}

os_result_t HDKEY_SLIP28_derive(const HDKEY_params_t *params)
{
  if (params == NULL || params->private_key == NULL || params->chain != NULL ||
      params->chain_len != 0 || params->seed_key != NULL ||
      params->seed_key_len != 0) {
    return OS_ERR_BAD_PARAM;
  }
  if (params->private_key_len < KEY_LEN) {
    return OS_ERR_SHORT_BUFFER;
  }
  const uint8_t *path = (const uint8_t *)params->path;
  if (!valid_header(path, params->path_len)) {
    return OS_ERR_BAD_FORMAT;
  }

  uint8_t seed[MAX_SEED_SIZE];
  uint8_t node[CX_SHA512_SIZE];
  uint8_t message[1 + MAX_LABEL_LEN] = { 0 };
  os_result_t result = OS_ERR_CRYPTO_INTERNAL;
  size_t seed_len = env_get_seed(seed, sizeof(seed));
  if (seed_len == 0 ||
      !hmac_sha512(SLIP21_SEED, SLIP21_SEED_LENGTH, seed, seed_len, node) ||
      !hmac_sha512(node, KEY_LEN, purpose, PURPOSE_LEN, node)) {
    goto end;
  }

  // SLIP21 hashes zero-prefixed labels. Omit the transport framing.
  size_t offset = PURPOSE_LEN + 2;
  for (size_t i = 0; i < path[PURPOSE_LEN + 1]; i++) {
    if (offset == params->path_len) {
      result = OS_ERR_BAD_FORMAT;
      goto end;
    }
    size_t len = path[offset++];
    if (len == 0 || len > MAX_LABEL_LEN || len > params->path_len - offset ||
        !valid_label(path[PURPOSE_LEN], i, path + offset, len)) {
      result = OS_ERR_BAD_FORMAT;
      goto end;
    }
    memcpy(message + 1, path + offset, len);
    if (!hmac_sha512(node, KEY_LEN, message, 1 + len, node)) {
      goto end;
    }
    offset += len;
  }
  if (offset != params->path_len) {
    result = OS_ERR_BAD_FORMAT;
    goto end;
  }
  memcpy(params->private_key, node + KEY_LEN, KEY_LEN);
  result = OS_SUCCESS;

end:
  explicit_bzero(seed, sizeof(seed));
  explicit_bzero(node, sizeof(node));
  return result;
}
