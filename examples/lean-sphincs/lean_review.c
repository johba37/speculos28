// Simulator-only Sepolia transfer approval. No generic digest-signing command.
#ifdef SPECULOS_LEANSPHINCS
#include "lean_keygen.h"
#include "shared_context.h"
#include "app_mem_utils.h"
#include "common_ui.h"
#include "ui_nbgl.h"
#include "ui_icons.h"
#include "ui_utils.h"
#include "nbgl_use_case.h"
#include "format.h"
#include "read.h"
#include "write.h"

enum { LIMIT = 130687, SLOTS = 16, CHUNK = 220 };

typedef struct {
    uint32_t mode, account, index, count;
} counter_t;

const struct {
    counter_t entries[SLOTS];
    uint32_t reserved;
} N_lean_counts;
#define COUNTS ((volatile counter_t *) PIC(&N_lean_counts))

static struct {
    counter_t key;
    char account[11], index[11], nonce[11], recipient[43], amount[21];
    uint8_t message[40];
    uint8_t *signature;
    unsigned offset;
    bool reviewing;
} session;

bool lean_reviewing(void) {
    return session.reviewing;
}

void lean_reset(void) {
    if (session.signature) {
        explicit_bzero(session.signature, LEAN_SIGNATURE);
        APP_MEM_FREE_AND_NULL((void **) &session.signature);
    }
    explicit_bzero(&session, sizeof(session));
}

// RLP for one unsigned field of at most eight bytes.
static size_t integer(uint8_t *out, const uint8_t *data, size_t n) {
    while (n && !*data) {
        data++;
        n--;
    }
    if (n == 1 && *data < 128) {
        *out = *data;
        return 1;
    }
    *out = 0x80 + n;
    memcpy(out + 1, data, n);
    return n + 1;
}

static bool transfer(const uint8_t *data) {
    const uint8_t *nonce = data + 8, *to = data + 12, *amount = data + 32;
    static const uint8_t zero[20] = {0};
    if (!memcmp(to, zero, 20) || !read_u64_be(amount, 0)) return false;

    // EIP-1559 unsigned payload. Fixed chain, both fee caps, gas, empty data and access list.
    uint8_t tx[57] = {2, 0, 0x83, 0xaa, 0x36, 0xa7};
    static const uint8_t fees[] = {0x84, 0x3b, 0x9a, 0xca, 0x00, 0x84, 0x3b, 0x9a,
                                   0xca, 0x00, 0x82, 0x52, 0x08, 0x94};
    size_t n = 6;
    n += integer(tx + n, nonce, 4);
    memcpy(tx + n, fees, sizeof(fees));
    n += sizeof(fees);
    memcpy(tx + n, to, 20);
    n += 20;
    n += integer(tx + n, amount, 8);
    tx[n++] = 0x80;
    tx[n++] = 0xc0;
    tx[1] = 0xc0 + n - 2;
    memcpy(session.message, "LSPH-TX1", 8);
    cx_sha3_t hash;
    if (cx_keccak_init_no_throw(&hash, 256) != CX_OK ||
        cx_hash_no_throw((cx_hash_t *) &hash, CX_LAST, tx, n, session.message + 8, 32) != CX_OK)
        return false;
    memcpy(session.recipient, "0x", 2);
    if (format_hex(to, 20, session.recipient + 2, sizeof(session.recipient) - 2) != 41) return false;
    return format_u64(session.account, sizeof(session.account), session.key.account) &&
           format_u64(session.index, sizeof(session.index), session.key.index) &&
           format_u64(session.nonce, sizeof(session.nonce), read_u32_be(nonce, 0)) &&
           format_u64(session.amount, sizeof(session.amount), read_u64_be(amount, 0));
}

static uint16_t chunk(unsigned offset, uint32_t *tx) {
    if (!session.signature || offset != session.offset || session.reviewing)
        return SWO_CONDITIONS_NOT_SATISFIED;
    *tx = MIN(CHUNK, LEAN_SIGNATURE - offset);
    memcpy(G_io_tx_buffer, session.signature + offset, *tx);
    session.offset += *tx;
    if (session.offset == LEAN_SIGNATURE) lean_reset();
    return SWO_SUCCESS;
}

static void choice(bool approve) {
    ui_pairs_cleanup();
    if (!approve || !session.reviewing) {
        io_seproxyhal_send_status(SWO_CONDITIONS_NOT_SATISFIED, 0, true, true);
        return;
    }
    session.reviewing = false;
    if (!APP_MEM_CALLOC((void **) &session.signature, LEAN_SIGNATURE) ||
        !lean_sign(session.key.mode, session.key.account, session.key.index,
                   session.message, session.signature)) {
        io_seproxyhal_send_status(SWO_UNKNOWN, 0, true, true);
        return;
    }
    uint32_t tx = 0;
    uint16_t sw = chunk(0, &tx);
    io_seproxyhal_send_status(sw, tx, false, true);
}

static uint16_t review(void) {
    if (!ui_pairs_init(8)) return SWO_UNKNOWN;
    g_pairs[0].item = "Network";
    g_pairs[0].value = "Sepolia test";
    g_pairs[1].item = "Derivation";
    g_pairs[1].value = session.key.mode ? "SLIP-28 preview" : "Wallet";
    g_pairs[2].item = "Account";
    g_pairs[2].value = session.account;
    g_pairs[3].item = "Key index";
    g_pairs[3].value = session.index;
    g_pairs[4].item = "To";
    g_pairs[4].value = session.recipient;
    g_pairs[5].item = "Amount (wei)";
    g_pairs[5].value = session.amount;
    g_pairs[6].item = "Max fee (wei)";
    g_pairs[6].value = "21000000000000";
    g_pairs[7].item = "Nonce";
    g_pairs[7].value = session.nonce;
    session.reviewing = true;
    nbgl_useCaseReview(TYPE_OPERATION, g_pairsList, &LARGE_REVIEW_ICON,
                       "Review leanSPHINCS transfer", NULL, "Sign transfer", choice);
    return SWO_NO_RESPONSE;
}

uint16_t handle_lean_transfer(const command_t *cmd, uint32_t *tx) {
    *tx = 0;
    if (G_called_from_swap || appState != APP_STATE_IDLE || session.reviewing)
        return SWO_CONDITIONS_NOT_SATISFIED;
    if (cmd->ins == 0xFB) {
        if (cmd->lc) return SWO_WRONG_DATA_LENGTH;
        return chunk((cmd->p1 << 8) | cmd->p2, tx);
    }
    if (cmd->p1 > 1 || cmd->p2) return SWO_WRONG_P1_P2;
    if (cmd->lc != (cmd->ins == 0xFA ? 8 : 40)) return SWO_WRONG_DATA_LENGTH;
    counter_t key = {cmd->p1, read_u32_be(cmd->data, 0), read_u32_be(cmd->data, 4), 0};
    if ((key.account | key.index) & 0x80000000u) return SWO_INCORRECT_DATA;
    unsigned i;
    for (i = 0; i < SLOTS; i++) {
        counter_t entry = COUNTS[i];
        if (!entry.count) break;
        if (entry.mode == key.mode && entry.account == key.account && entry.index == key.index) {
            key.count = entry.count;
            break;
        }
    }
    if (i == SLOTS) return SWO_CONDITIONS_NOT_SATISFIED;
    if (cmd->ins == 0xFA) {
        write_u32_be(G_io_tx_buffer, 0, key.count);
        write_u32_be(G_io_tx_buffer, 4, LIMIT);
        *tx = 8;
        return SWO_SUCCESS;
    }
    if (key.count >= LIMIT) return SWO_CONDITIONS_NOT_SATISFIED;
    session.key = key;
    if (!transfer(cmd->data)) return SWO_INCORRECT_DATA;
    // Count even repeated, declined or failed requests. Never recycle a slot.
    key.count++;
    nvm_write((void *) &COUNTS[i], &key, sizeof(key));
    if (COUNTS[i].count != key.count) return SWO_UNKNOWN;
    return review();
}
#endif
