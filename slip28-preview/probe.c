/*
 * Standalone test app for the Speculos preview. Never receives host requests.
 * Fixtures from ethereum/ERCs at 899c3000, assets/erc-8499/vectors.json.
 */
#include "bolos_syscalls.h"
#include "slip28_preview.h"

// Derivation permission TLV for the SLIP21 prefix 0x00 || "SLIP-0028".
const uint8_t install_parameters[] = {0x04, 12,  0x08, 0x8a, 0,   'S', 'L',
                                      'I',  'P', '-',  '0',  '0', '2', '8'};

// Test harness only. A Ledger SDK application uses sys_hdkey_derive directly.
__asm__(".thumb\n.global SVC_Call\n.thumb_func\nSVC_Call:\n"
        "svc #1\n"
        "cmp r1, #0\n"
        "it ne\n"
        "movne r0, r1\n"
        "bx lr\n");
extern uint32_t SVC_Call(uint32_t id, const uint32_t *args);

static const slip28_label_t account[] = {
    SLIP28_LITERAL("60"),         SLIP28_LITERAL("0"),
    SLIP28_LITERAL("mldsa65-v1"), SLIP28_LITERAL("ML-DSA-65"),
    SLIP28_LITERAL("0"),          SLIP28_LITERAL("seed")};
static const slip28_label_t application[] = {
    SLIP28_LITERAL("60"), SLIP28_LITERAL("0"),
    SLIP28_LITERAL("example.org/app"), SLIP28_LITERAL("secret")};

static unsigned check(unsigned kind, const slip28_label_t *labels, size_t count,
                      const uint8_t *expected) {
  uint32_t path[32];
  uint8_t out[32];
  size_t len = slip28_encode(path, sizeof(path), kind, labels, count);
  if (!len)
    return 1;
  const uint32_t args[] = {SPECULOS_SLIP28_MODE,
                           0,
                           (uintptr_t)path,
                           len,
                           (uintptr_t)out,
                           sizeof(out),
                           0,
                           0,
                           0,
                           0};
  if (SVC_Call(SYSCALL_hdkey_derive_ID_IN, args))
    return 2;
  unsigned diff = 0;
  for (size_t i = 0; i < sizeof(out); i++) {
    diff |= out[i] ^ expected[i];
    ((volatile uint8_t *)out)[i] = 0;
  }
  return diff ? 3 : 0;
}

__attribute__((section(".entry"), noreturn)) void probe(void) {
  static const uint8_t seed[32] = {
      0x36, 0x07, 0xa3, 0xf8, 0x83, 0x47, 0x6a, 0x9e, 0x94, 0x1a, 0x7a,
      0x2f, 0x63, 0xaf, 0x5d, 0x04, 0xdb, 0x4f, 0x75, 0x07, 0x22, 0xd0,
      0x24, 0x23, 0xd4, 0x53, 0x36, 0x97, 0x37, 0x24, 0xb8, 0x85};
  static const uint8_t secret[32] = {
      0xbc, 0x9a, 0xae, 0xb1, 0xeb, 0x05, 0xe2, 0x68, 0x3f, 0x8b, 0xf4,
      0x24, 0x29, 0xde, 0x25, 0x10, 0x34, 0xd3, 0xb8, 0x74, 0x32, 0x21,
      0x4e, 0x65, 0x49, 0x03, 0x9d, 0xd4, 0xa1, 0x5f, 0x06, 0x77};
  uint32_t status = check(SLIP28_ACCOUNT, account, 6, seed);
  if (status == 0) {
    status = check(SLIP28_APPLICATION, application, 4, secret);
    if (status)
      status += 10;
  }
  SVC_Call(SYSCALL_os_sched_exit_ID_IN, &status);
  __builtin_unreachable();
}
