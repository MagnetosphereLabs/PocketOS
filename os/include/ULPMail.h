#pragma once
#include <stdint.h>
#include "RaiseCore.h"

enum { ULP_RESERVED=0x1c00, ULP_MAIL=0x1b00, ULP_GUARD=0x1700,
       ULP_MAGIC=0x50333155, ULP_SENTINEL=0x55ca3e19 };
typedef struct ULPMail {
    volatile uint32_t magic, stop, busy, heartbeat;
    volatile int32_t outcome;
    volatile uint32_t bytes;
    RaiseState motion;
} ULPMail;
#if defined(__cplusplus)
static_assert(sizeof(ULPMail)<=ULP_RESERVED-ULP_MAIL,"ULP mailbox overflow");
#else
_Static_assert(sizeof(ULPMail)<=ULP_RESERVED-ULP_MAIL,"ULP mailbox overflow");
#endif
