#pragma once
#include <nvs.h>
#ifdef __cplusplus
extern "C" {
#endif
esp_err_t pocket_bond_read(nvs_handle_t, const char *, void *, size_t *);
esp_err_t pocket_bond_write(nvs_handle_t, const char *, const void *, size_t);
#ifdef __cplusplus
}
#endif
