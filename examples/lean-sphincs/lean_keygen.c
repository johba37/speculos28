/*
 * Simulator-only leanSPHINCS:160-v1 key generation and signing, STANDARD (b=10).
 * Based on ethereum/lean-sphincs 8cc0d760, formal/Scheme/Spec.lean and
 * evm/sphincs.py. See LICENSE.lean-sphincs.
 */
#ifdef SPECULOS_LEANSPHINCS
#include "lean_keygen.h"
#include "os_hdkey.h"
#include "os_seed.h"
#include "read.h"
#include "write.h"
#include "app_mem_utils.h"
#include "slip28_preview.h"

enum { N = 20, CHAINS = 40, PROFILE = 10, TOP = 20, ADRS = 22 };
enum { CHAIN = 0, WOTS_PK = 1, TREE = 2, FORS_TREE, FORS_ROOTS, WOTS_PRF, FORS_PRF, ENCODING, SURROGATE, KEYS = 9 };

typedef struct {
    unsigned layer, tree;
    uint8_t (*cache)[N];
    uint8_t prefix[N + ADRS];  // P || compressed address
    uint8_t values[CHAINS * N];
    uint8_t stack[PROFILE + 1][N];
    cx_sha3_t hash;
    uint8_t digest[32];
} workspace_t;

// STANDARD uses at most 15 tree bits and 10 keypair bits.
// The remaining address words are zero unless explicitly assigned.
static void address(workspace_t *w, uint8_t type, unsigned leaf) {
    uint8_t *a = w->prefix + N;
    memset(a, 0, ADRS);
    a[0] = w->layer;
    write_u32_be(a, 5, w->tree);
    a[9] = type;
    a[12] = leaf >> 8;
    a[13] = leaf;
}

static bool shake(workspace_t *w, const uint8_t *seed, size_t count) {
    cx_hash_t *ctx = (cx_hash_t *) &w->hash;
    return cx_shake256_init_no_throw(&w->hash, count * 8) == CX_OK &&
           cx_hash_update(ctx, w->prefix, sizeof(w->prefix)) == CX_OK &&
           cx_hash_no_throw(ctx, CX_LAST, seed, 32, w->values, count) == CX_OK;
}

// Ethereum Keccak-256, truncated to 20 bytes. The destination may alias input.
static bool th(workspace_t *w, const uint8_t *input, size_t len, uint8_t *out) {
    cx_hash_t *ctx = (cx_hash_t *) &w->hash;
    if (cx_keccak_init_no_throw(&w->hash, 256) != CX_OK ||
        cx_hash_update(ctx, w->prefix, sizeof(w->prefix)) != CX_OK ||
        cx_hash_no_throw(ctx, CX_LAST, input, len, w->digest, sizeof(w->digest)) != CX_OK) {
        return false;
    }
    memcpy(out, w->digest, N);
    return true;
}

enum { LOWER = 5, K = 17, A = 10, RATE = 136, WOTS_BYTES = 4 + CHAINS * N };
_Static_assert(N + K * (A + 1) * N + 3 * WOTS_BYTES + (2 * LOWER + TOP) * N == LEAN_SIGNATURE,
               "signature length");

typedef struct {
    workspace_t w;
    uint8_t seed[64], prf[32], root[N], roots[K * N];
    // Cache one level of the top tree. Rebuild just the chosen 32-leaf subtree.
    uint8_t cache[1 << (PROFILE - LOWER)][N];
    cx_sha3_t stream;
    uint8_t block[RATE], secret[N];
} signer_t;

static bool wots(workspace_t *w, const uint8_t *seed, unsigned leaf,
                 const uint8_t *message, uint8_t *out) {
    uint8_t digits[CHAINS];
    if (message) {
        uint8_t input[N + 4], encoding[N];
        memcpy(input, message, N);
        address(w, ENCODING, leaf);
        for (uint32_t counter = 0;; counter++) {
            write_u32_be(input, N, counter);
            if (!th(w, input, sizeof(input), encoding)) return false;
            unsigned sum = 0;
            for (unsigned i = 0; i < N; i++) {
                digits[2 * i] = encoding[i] >> 4;
                digits[2 * i + 1] = encoding[i] & 15;
                sum += digits[2 * i] + digits[2 * i + 1];
            }
            if (sum == 375) {
                write_u32_be(out, 0, counter);
                break;
            }
            if (counter == UINT32_MAX) return false;
        }
    }
    address(w, WOTS_PRF, leaf);
    if (!shake(w, seed, sizeof(w->values))) {
        return false;
    }
    address(w, CHAIN, leaf);
    for (unsigned i = 0; i < CHAINS; i++) {
        w->prefix[N + 17] = i;
        uint8_t *x = w->values + i * N;
        for (unsigned j = 0; j < (message ? digits[i] : 15); j++) {
            w->prefix[N + 21] = j;
            if (!th(w, x, N, x)) {
                return false;
            }
        }
    }
    if (message) {
        memcpy(out + 4, w->values, sizeof(w->values));
        return true;
    }
    address(w, WOTS_PK, leaf);
    return th(w, w->values, sizeof(w->values), out);
}

// Fold successive nodes with a stack of pending left children. Save the
// sibling of the selected branch at each height when building a proof.
static bool fold(workspace_t *w, uint8_t node[N], unsigned h, unsigned i,
                 unsigned target, uint8_t *auth, unsigned base) {
    for (;;) {
        if (w->cache && h == LOWER) memcpy(w->cache[i], node, N);
        if (auth && i == ((target >> h) ^ 1u)) memcpy(auth + h * N, node, N);
        if (!(i & 1)) {
            memcpy(w->stack[h], node, N);
            return true;
        }
        h++;
        i >>= 1;
        w->prefix[N + 17] = h;
        write_u32_be(w->prefix, N + 18, (base >> h) + i);
        uint8_t pair[2 * N];
        memcpy(pair, w->stack[h - 1], N);
        memcpy(pair + N, node, N);
        if (!th(w, pair, sizeof(pair), node)) return false;
    }
}

static bool tree(workspace_t *w, const uint8_t *seed, unsigned height,
                 unsigned target, uint8_t *auth, signer_t *signer) {
    for (unsigned i = 0; i < (1u << height);) {
        uint8_t node[N];
        unsigned h = 0;
        if (signer && auth && (i >> LOWER) != (target >> LOWER)) {
            memcpy(node, signer->cache[i >> LOWER], N);
            h = LOWER;
        } else {
            if (!wots(w, seed, i, NULL, node)) return false;
        }
        address(w, TREE, 0);
        if (!fold(w, node, h, i >> h, target, auth, 0)) return false;
        i += 1u << h;
    }
    return true;
}

static bool top(workspace_t *w, const uint8_t *seed, signer_t *signer, unsigned target,
                uint8_t *auth) {
    w->layer = 2;
    w->tree = 0;
    w->cache = signer && !auth ? signer->cache : NULL;
    if (!tree(w, seed, PROFILE, target, auth, signer)) return false;
    w->cache = NULL;
    address(w, SURROGATE, 0);
    if (!shake(w, seed, (TOP - PROFILE) * N)) return false;
    if (auth) memcpy(auth + PROFILE * N, w->values, (TOP - PROFILE) * N);
    uint8_t *root = w->stack[PROFILE];
    address(w, TREE, 0);
    for (unsigned h = PROFILE; h < TOP; h++) {
        uint8_t pair[2 * N];
        memcpy(pair, root, N);
        memcpy(pair + N, w->values + (h - PROFILE) * N, N);
        w->prefix[N + 17] = h + 1;
        if (!th(w, pair, sizeof(pair), root)) return false;
    }
    return true;
}

static bool public_key(workspace_t *w, const uint8_t *seed, signer_t *signer) {
    w->layer = w->tree = 0;
    memset(w->prefix, 0, N);
    memcpy(w->prefix, "leanSPHINCS", 11);
    w->prefix[N - 1] = PROFILE;
    address(w, KEYS, 0);
    if (!shake(w, seed, N + 32)) {
        return false;
    }
    memcpy(w->prefix, w->values, N);
    if (signer) memcpy(signer->prf, w->values + N, 32);
    explicit_bzero(w->values, N + 32);
    return top(w, seed, signer, 0, NULL);
}

static bool wallet_seed(uint32_t account, uint32_t index, uint8_t seed[64]) {
    const uint32_t hard = 0x80000000u;
    const uint32_t path[] = {hard | 44, hard | 1272979177, hard | account, hard, hard | index};
    uint8_t tag[] = "leanSPHINCS seed";
    // Use the SDK's hardened byte-string derivation. No EC key is computed.
    return os_derive_bip32_with_seed_no_throw(HDW_ED25519_SLIP10, CX_CURVE_Ed25519,
                                              path, 5, seed, NULL, tag, sizeof(tag) - 1) == CX_OK;
}

static slip28_label_t decimal(uint8_t buf[10], uint32_t n) {
    unsigned pos = 10;
    do {
        buf[--pos] = '0' + n % 10;
        n /= 10;
    } while (n);
    return (slip28_label_t) {buf + pos, 10 - pos};
}

// Separate, experimental labels. These are not the upstream wallet path.
static bool preview_seed(uint32_t account, uint32_t index, uint8_t seed[64]) {
    uint8_t a[10], i[10];
    const slip28_label_t labels[] = {
        SLIP28_LITERAL("60"), decimal(a, account), SLIP28_LITERAL("example.org/lean-160-v1"),
        SLIP28_LITERAL("example.org/lean-sphincs-160-v1"), decimal(i, index), SLIP28_LITERAL("seed")
    };
    uint32_t path[32];
    size_t len = slip28_encode(path, sizeof(path), SLIP28_ACCOUNT, labels, 6);
    return len && sys_hdkey_derive((HDKEY_derive_mode_t) SPECULOS_SLIP28_MODE,
                                    CX_CURVE_NONE, path, len, seed, 32, NULL, 0, NULL, 0) == 0;
}

uint16_t handle_lean_public_key(const command_t *cmd, uint32_t *tx) {
    *tx = 0;
    if (cmd->p1 > 1 || cmd->p2) {
        return SWO_WRONG_P1_P2;
    }
    if (cmd->lc != 8) {
        return SWO_WRONG_DATA_LENGTH;
    }
    uint32_t account = read_u32_be(cmd->data, 0);
    uint32_t index = read_u32_be(cmd->data, 4);
    if ((account | index) & 0x80000000u) {
        return SWO_INCORRECT_DATA;
    }

    uint8_t seed[64] = {0};
    workspace_t w;
    uint16_t status = SWO_SECURITY_CONDITION_NOT_SATISFIED;
    bool ok = cmd->p1 ? preview_seed(account, index, seed) : wallet_seed(account, index, seed);
    if (ok) {
        status = SWO_UNKNOWN;
        if (public_key(&w, seed, NULL)) {
            memcpy(G_io_tx_buffer, w.prefix, N);
            memcpy(G_io_tx_buffer + N, w.stack[PROFILE], N);
            *tx = 2 * N;
            status = SWO_SUCCESS;
        }
    }
    explicit_bzero(&w, sizeof(w));
    explicit_bzero(seed, sizeof(seed));
    return status;
}

static bool select_leaf(signer_t *s, const uint8_t message[40], uint8_t *r,
                        uint32_t *index, unsigned indices[K]) {
    workspace_t *w = &s->w;
    static const uint8_t frame[] = "\x00\x12leanSPHINCS:160-v1";
    cx_hash_t *ctx = (cx_hash_t *) &w->hash;
    // R0 = H(prf || P || frame || message). Then hash R || P || root || frame || message.
    for (uint64_t attempt = 0; attempt <= (1ULL << 32); attempt++) {
        if (cx_keccak_init_no_throw(&w->hash, 256) != CX_OK ||
            cx_hash_update(ctx, attempt ? r : s->prf, attempt ? N : 32) != CX_OK ||
            cx_hash_update(ctx, w->prefix, N) != CX_OK ||
            (attempt && cx_hash_update(ctx, s->root, N) != CX_OK) ||
            cx_hash_update(ctx, frame, sizeof(frame) - 1) != CX_OK ||
            cx_hash_no_throw(ctx, CX_LAST, message, 40, w->digest, 32) != CX_OK) return false;
        if (!attempt) {
            memcpy(r, w->digest, N);
            continue;
        }
        *index = ((read_u32_be(w->digest, 22) & 0x1ffffffu) << 5) | (w->digest[26] & 31);
        if (*index < (1u << (PROFILE + 2 * LOWER))) {
            for (unsigned c = 0; c < K; c++) {
                unsigned bit = c * A;
                indices[c] = (read_u16_be(w->digest, bit / 8) >> (6 - bit % 8)) & 1023;
            }
            return true;
        }
        for (unsigned i = N; i && ++r[i - 1] == 0; i--) {}
    }
    return false;
}

// The pinned SDK only offers one-shot SHAKE output. On little-endian ARM,
// absorb a single padded block, then squeeze the rate bytes from acc.
// Absorbing a zero block applies the next permutation without XORing data.
static bool fors_tree(signer_t *s, unsigned leaf, unsigned c, unsigned target, uint8_t *proof) {
    workspace_t *w = &s->w;
    cx_hash_t *ctx = (cx_hash_t *) &s->stream;
    unsigned base = c << A;
    address(w, FORS_PRF, leaf);
    write_u32_be(w->prefix, N + 18, base);
    memcpy(s->block, w->prefix, sizeof(w->prefix));
    memcpy(s->block + sizeof(w->prefix), s->seed, 32);
    s->block[sizeof(w->prefix) + 32] = 0x1f;
    s->block[RATE - 1] = 0x80;
    if (cx_shake256_init_no_throw(&s->stream, 256) != CX_OK ||
        cx_hash_update(ctx, s->block, RATE) != CX_OK) return false;
    explicit_bzero(s->block, RATE);
    unsigned offset = 0;
    address(w, FORS_TREE, leaf);
    for (unsigned i = 0; i < (1u << A); i++) {
        uint8_t node[N];
        for (unsigned j = 0; j < N; j++) {
            if (offset == RATE) {
                if (cx_hash_update(ctx, s->block, RATE) != CX_OK) return false;
                offset = 0;
            }
            s->secret[j] = ((uint8_t *) s->stream.acc)[offset++];
        }
        if (i == target) memcpy(proof, s->secret, N);
        w->prefix[N + 17] = 0;
        write_u32_be(w->prefix, N + 18, base + i);
        if (!th(w, s->secret, N, node) ||
            !fold(w, node, 0, i, target, proof + N, base)) return false;
    }
    memcpy(s->roots + c * N, w->stack[A], N);
    return true;
}

static bool sign_message_lean(signer_t *s, const uint8_t *message, uint8_t *sig) {
    workspace_t *w = &s->w;
    uint32_t index;
    unsigned indices[K];
    uint8_t m[N];
    if (!public_key(w, s->seed, s)) return false;
    memcpy(s->root, w->stack[PROFILE], N);
    if (!select_leaf(s, message, sig, &index, indices)) return false;
    sig += N;
    w->layer = 0;
    w->tree = index >> LOWER;
    for (unsigned c = 0; c < K; c++) {
        if (!fors_tree(s, index & 31, c, indices[c], sig)) return false;
        sig += (A + 1) * N;
    }
    address(w, FORS_ROOTS, index & 31);
    if (!th(w, s->roots, sizeof(s->roots), m)) return false;
    for (unsigned layer = 0; layer < 3; layer++) {
        unsigned leaf = layer < 2 ? index & 31 : index;
        w->layer = layer;
        w->tree = layer < 2 ? index >> LOWER : 0;
        if (!wots(w, s->seed, leaf, m, sig)) return false;
        sig += WOTS_BYTES;
        if (layer == 2) {
            return top(w, s->seed, s, leaf, sig) && memcmp(s->root, w->stack[PROFILE], N) == 0;
        }
        if (!tree(w, s->seed, LOWER, leaf, sig, NULL)) return false;
        memcpy(m, w->stack[LOWER], N);
        sig += LOWER * N;
        index >>= LOWER;
    }
    return false;
}

bool lean_sign(uint8_t mode, uint32_t account, uint32_t index,
               const uint8_t message[40], uint8_t *signature) {
    signer_t *s = NULL;
    if (!APP_MEM_CALLOC((void **) &s, sizeof(*s))) return false;
    bool ok = mode ? preview_seed(account, index, s->seed) : wallet_seed(account, index, s->seed);
    if (ok) ok = sign_message_lean(s, message, signature);
    explicit_bzero(s, sizeof(*s));
    APP_MEM_FREE_AND_NULL((void **) &s);
    return ok;
}
#endif
