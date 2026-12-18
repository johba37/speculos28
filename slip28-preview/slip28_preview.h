/*
 * Experimental Speculos ABI. Do not build into hardware releases.
 */
#pragma once
#ifndef SPECULOS_SLIP28_PREVIEW
#error "Only enable SPECULOS_SLIP28_PREVIEW in a simulator test build"
#endif
#include <stddef.h>
#include <stdint.h>

#if __has_include("os_pic.h")
#include "os_pic.h"
#endif

enum {
  SPECULOS_SLIP28_MODE = 0x80,
  SLIP28_ACCOUNT = 0,
  SLIP28_UTXO = 1,
  SLIP28_APPLICATION = 2,
};

typedef struct {
  const uint8_t *bytes;
  size_t len;
} slip28_label_t;

// For string literals only. Supply a pointer and a length for binary labels.
#define SLIP28_LITERAL(s)                                                      \
  { (const uint8_t *)("" s), sizeof("" s) - 1 }

// Encode into a word-aligned caller buffer. Capacity and return value are
// byte counts. Zero means failure. Never submit the buffer on failure.
static inline size_t slip28_encode(uint32_t *buffer, size_t capacity,
                                   unsigned kind, const slip28_label_t *labels,
                                   size_t count) {
  const uint8_t purpose[] = "\0SLIP-0028";
  uint8_t *p = (uint8_t *)buffer;
  if (!buffer || !labels || capacity < 12 || count > 255 ||
      !((kind == SLIP28_ACCOUNT && count == 6) ||
        (kind == SLIP28_UTXO && count == 7) ||
        (kind == SLIP28_APPLICATION && count >= 3))) {
    return 0;
  }
  size_t pos = 0;
  for (; pos < sizeof(purpose) - 1; ++pos) {
    p[pos] = purpose[pos];
  }
  p[pos++] = (uint8_t)kind;
  p[pos++] = (uint8_t)count;
  for (size_t i = 0; i < count; ++i) {
    size_t n = labels[i].len;
    if (!labels[i].bytes || n == 0 || n > 110 || capacity - pos < n + 1) {
      return 0;
    }
    // An SDK build can place the label table in flash with link-time
    // pointers. Resolve each pointer once. The fixed-address probe has no SDK.
    const uint8_t *bytes = labels[i].bytes;
#ifdef PIC
    bytes = (const uint8_t *)PIC(bytes);
#endif
    p[pos++] = (uint8_t)n;
    for (size_t j = 0; j < n; ++j) {
      p[pos++] = bytes[j];
    }
  }
  return pos;
}
