#include "common.h"
#include <stdbool.h>
#include "ssl_misc.h"
#if !defined(MBEDTLS_SSL_VARIABLE_BUFFER_LENGTH) || MBEDTLS_SSL_IN_CONTENT_LEN != 16384
#error Review the transport allocation policy when changing the SDK
#endif
extern size_t ntls50recordBytes(void);
#undef MBEDTLS_SSL_IN_BUFFER_LEN
#define MBEDTLS_SSL_IN_BUFFER_LEN ntls50recordBytes()

extern bool ntls50publicOwner(void);
#define mbedtls_ssl_get_input_buflen(ctx) \
 (ntls50publicOwner()?ntls50recordBytes():mbedtls_ssl_get_input_buflen(ctx))
