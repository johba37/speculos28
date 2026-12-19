#pragma once

#include "apdu_constants.h"

// Simulator only. Returns a 40-byte leanSPHINCS-160 public key.
uint16_t handle_lean_public_key(const command_t *cmd, uint32_t *tx);

enum { LEAN_SIGNATURE = 6772 };
bool lean_sign(uint8_t mode, uint32_t account, uint32_t index,
               const uint8_t message[40], uint8_t *signature);
uint16_t handle_lean_transfer(const command_t *cmd, uint32_t *tx);
bool lean_reviewing(void);
void lean_reset(void);
