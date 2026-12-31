#pragma once
#include <stdint.h>

enum {
    MATRIX_MAIL = 0x1b80, MATRIX_MAGIC = 0x4b425331, MATRIX_SCAN_US = 10000,
    MATRIX_SELECT = (1u<<8)|(1u<<9)|(1u<<11),
    MATRIX_READ = (1u<<3)|(1u<<4)|(1u<<5)|(1u<<6)|(1u<<7)|(1u<<13)|(1u<<15)
};
typedef struct MatrixMail {
    volatile uint32_t magic, pressed;
    uint32_t previous, waitRelease, period, last;
} MatrixMail;
