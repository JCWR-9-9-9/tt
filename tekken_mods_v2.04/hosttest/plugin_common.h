
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <sys/types.h>
#define GOLDHEN_PATH "/tmp/tkcm_test/GoldHEN"
#define u32 uint32_t
#define s32 int32_t
#define s64 int64_t
#define TEX_ICON_SYSTEM "icon"
#define attr_public
#define attr_module_hidden static __attribute__((unused))
#define final_printf(...) 
// The host has no Orbis clock. It advances on every call, so a PIN drawn from it differs between loads and
// a timing comparison still moves forward. static inline so any test that includes this header links.
static inline uint64_t sceKernelGetProcessTime(void) {
    static uint64_t t = 1000000;
    return t += 1237;
}
#define boot_ver()
void NotifyStatic(const char* i, const char *t);
void Notify(const char* i, const char *f, ...);
