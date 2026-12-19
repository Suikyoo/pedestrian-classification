#pragma once
#include <stddef.h>
#include <stdint.h>

#define SHA256_DIGEST_SIZE 32

/* Plain SHA-256, so the host tests can run without mbedtls. */
void sha256(const uint8_t *data, size_t len, uint8_t out[SHA256_DIGEST_SIZE]);
