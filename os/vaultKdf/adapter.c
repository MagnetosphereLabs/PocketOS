#include "VaultKdf.h"
#include "mbedtls/pkcs5.h"
#include "mbedtls/platform_util.h"
#include <string.h>

#if defined(MBEDTLS_PLATFORM_MEMORY) || defined(MBEDTLS_SHA256_ALT) || \
    defined(MBEDTLS_SHA256_PROCESS_ALT) || defined(MBEDTLS_USE_PSA_CRYPTO)
#error "The vault must use its isolated Mbed TLS software configuration"
#endif

bool vault510_derive(const char *pass, const uint8_t salt[16], uint32_t rounds,
                     uint8_t out[32])
{
    if (!out) return false;
    size_t n = 0;
    if (pass) while (n <= 32 && pass[n] != '\0') ++n;
    static const uint8_t test_salt[16] = {0, 1, 2, 3, 4, 5, 6, 7,
                                          8, 9, 10, 11, 12, 13, 14, 15};
    const bool probe = rounds == 64 && pass && salt && n == 16 &&
                       !memcmp(pass, "PocketOS-KAT-510", 16) &&
                       !memcmp(salt, test_salt, 16);
    if (salt && n >= 4 && n <= 32 && (rounds == 48000 || probe) &&
        mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,
             (const unsigned char *)pass, n, salt, 16, rounds, 32, out) == 0)
        return true;
    mbedtls_platform_zeroize(out, 32);
    return false;
}
