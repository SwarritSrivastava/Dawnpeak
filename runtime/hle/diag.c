// nn::diag abort interceptor for clear fatal diagnostics
#include <stdio.h>
#include <stdlib.h>
#include "../hle.h"

HLE_FUNC("_ZN2nn4diag6detail9AbortImplEPKcS3_S3_i", diag_abort_impl) {
    const char *expr = (const char *)(uintptr_t)c->x[0];
    const char *func = (const char *)(uintptr_t)c->x[1];
    const char *file = (const char *)(uintptr_t)c->x[2];
    int line = (int)c->x[3];
    LOG("\n=======================================================\n");
    LOG("[nn::diag::Abort] %s:%d in %s\n", file ? file : "(null)", line, func ? func : "(null)");
    LOG("  Assertion failed: %s\n", expr ? expr : "(null)");
    LOG("=======================================================\n\n");
    FATAL("guest abort at %s:%d (%s): %s\n", file ? file : "?", line, func ? func : "?", expr ? expr : "?");
}

HLE_FUNC("_ZN2nn4diag6detail10VAbortImplEPKcS3_S3_iPKNS_6ResultEPKNS_2os17UserExceptionInfoES3_RSt9__va_list", diag_vabort_impl) {
    const char *expr = (const char *)(uintptr_t)c->x[0];
    const char *func = (const char *)(uintptr_t)c->x[1];
    const char *file = (const char *)(uintptr_t)c->x[2];
    int line = (int)c->x[3];
    const char *fmt = (const char *)(uintptr_t)c->x[6];
    LOG("\n=======================================================\n");
    LOG("[nn::diag::VAbort] %s:%d in %s\n", file ? file : "(null)", line, func ? func : "(null)");
    LOG("  Message: %s (expr: %s)\n", fmt ? fmt : "(null)", expr ? expr : "(null)");
    LOG("=======================================================\n\n");
    FATAL("guest abort at %s:%d (%s): %s\n", file ? file : "?", line, func ? func : "?", fmt ? fmt : (expr ? expr : "?"));
}
