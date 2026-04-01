#include "Utils.h"
#include <cstring>
#include <cstdarg>
#include <cstdio>

namespace Utils
{
void logLine(const char *fmt, ...)
{
    FILE *log = fopen("sdmc:/SwitchPresence.log", "a");
    if (!log)
        return;

    va_list args;
    va_start(args, fmt);
    vfprintf(log, fmt, args);
    va_end(args);
    fputc('\n', log);
    fclose(log);
}

const char *getAppName(u64 programId)
{
    static NsApplicationControlData appControlData;
    size_t appControlDataSize;
    NacpLanguageEntry *languageEntry;

    memset(&appControlData, 0, sizeof(NsApplicationControlData));

    if (R_SUCCEEDED(nsGetApplicationControlData(NsApplicationControlSource_Storage, programId, &appControlData, sizeof(NsApplicationControlData), &appControlDataSize)))
    {
        if (R_SUCCEEDED(nacpGetLanguageEntry(&appControlData.nacp, &languageEntry)))
        {
            if (languageEntry != nullptr)
            {
                logLine("nsGetApplicationControlData ok programId=0x%016llX name=%s", static_cast<unsigned long long>(programId), languageEntry->name);
                return languageEntry->name;
            }
        }
    }
    logLine("nsGetApplicationControlData failed programId=0x%016llX", static_cast<unsigned long long>(programId));
    return "A Game";
}
} // namespace Utils
