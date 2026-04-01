#pragma once
#include <switch.h>

#define R_ASSERT(res_expr)          \
    ({                              \
        const auto rc = (res_expr); \
        if (R_FAILED(rc))           \
        {                           \
            fatalThrow(rc);         \
        }                           \
    })

namespace Utils
{
const char *getAppName(u64 programId);
void logLine(const char *fmt, ...);
} // namespace Utils
