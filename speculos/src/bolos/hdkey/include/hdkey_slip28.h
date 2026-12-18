#pragma once

#include "hdkey.h"

// Return the 32-byte SLIP21 Key(N) at a validated SLIP28 path.
os_result_t HDKEY_SLIP28_derive(const HDKEY_params_t *params);
