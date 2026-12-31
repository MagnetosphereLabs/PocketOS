#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

bool ntls50cancelled(void);
void ntls50yield(void);
bool ntls50reserve(bool compact);
bool ntls50starved(void);
void ntls50streaming(void);
void ntls50release(void);
const char* ntls50problem(void);
bool ntls50open(int fd,uint32_t timeout_ms);
bool ntls50openService(int fd,const char *hostname,uint32_t timeout_ms);

bool ntls50forgetService(void);

int ntls50send(const void* buf,size_t n);
int ntls50recv(void* buf,size_t n);
void ntls50close(void);

size_t ntls50inputBytes(bool compact);
bool ntls50webReserve(bool compact);
bool ntls50webReserveTight(void);
bool ntls50webStarved(void);
const char *ntls50webProblem(void);
bool ntls50webOpen(int fd,const char *host,uint32_t timeout_ms,bool (*cancel)(void*),void *ctx);
int ntls50webSend(const void *data,size_t len);

enum { NTLS50_LARGE_RECORD = -2 };
int ntls50webRecv(void *data,size_t len);
void ntls50webClose(void);
void ntls50webRelease(void);
#ifdef __cplusplus
}
#endif
