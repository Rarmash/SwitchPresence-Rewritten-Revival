#include "Utils.h"

namespace Utils
{
namespace
{
PadState g_pad;
bool g_padInitialized = false;

void ensurePadInitialized()
{
    if (!g_padInitialized)
    {
        padInitializeDefault(&g_pad);
        g_padInitialized = true;
    }
}

size_t getJpegSize(const u8 *data, size_t maxSize)
{
    if (maxSize < 4 || data[0] != 0xFF || data[1] != 0xD8)
        return 0;

    for (size_t i = 2; i < maxSize; i++)
    {
        if (data[i - 1] == 0xFF && data[i] == 0xD9)
            return i + 1;
    }

    return 0;
}
} // namespace

void printItems(const std::vector<std::string> &items, std::string menuTitle, int selection)
{
    printf(CONSOLE_MAGENTA "\x1b[0;%dH%s\n", (40 - ((int)menuTitle.size() / 2)), menuTitle.c_str());
    for (int i = 0; i < (int)items.size(); i++)
    {
        const char *prefix = " ";
        if (selection == i)
            prefix = ">";
        printf(CONSOLE_WHITE "%s%s", prefix, items[i].c_str());

        printf("\n");
    }
}

PresenceState getPresenceState()
{
    PresenceState state;
    u64 programId = 0;

    if (R_SUCCEEDED(pmdmntGetProcessId(&programId, SYSMODULE_PROGRAMID)))
    {
        if (programId > 0)
            //note that this returns instantly
            //because the file might not exist but still be running
            return PresenceState::Enabled;
        else
            state = PresenceState::Error;
    }
    else
        state = PresenceState::Disabled;

    if (!std::filesystem::exists(PROGRAMDIR))
        state = PresenceState::NotFound;

    return state;
}

Result DumpIcons()
{
    NsApplicationRecord *appRecords = new NsApplicationRecord[512];
    s32 actualAppRecordCnt = 0;
    Result rc;
    rc = nsListApplicationRecord(appRecords, sizeof(NsApplicationRecord) * 512, 0, &actualAppRecordCnt);
    if (R_FAILED(rc))
    {
        delete[] appRecords;
        return rc;
    }

    mkdir("sdmc:/Icons", 0777);
    for (s32 i = 0; i < actualAppRecordCnt; i++)
    {
        std::stringstream ss;
        ss << "sdmc:/Icons/" << 0 << std::hex << appRecords[i].application_id << ".jpg";
        if (!std::filesystem::exists(ss.str()))
        {
            NsApplicationControlData *appControlData = new NsApplicationControlData();
            Result rc = Utils::getAppControlData(appRecords[i].application_id, appControlData);
            if (R_FAILED(rc))
            {
                delete appControlData;
                //2016-0050: GetApplicationControlData: unable to find control for the input title ID
                if (rc == MAKERESULT(16, 50))
                    continue;
                else
                    return rc;
            }

            const size_t iconSize = getJpegSize(appControlData->icon, sizeof(appControlData->icon));
            if (iconSize == 0)
            {
                delete appControlData;
                return (MAKERESULT(417, 0));
            }

            FILE *file = fopen(ss.str().c_str(), "wb");
            if (!file)
            {
                delete appControlData;
                return (MAKERESULT(417, 1));
            }

            fwrite(appControlData->icon, 1, iconSize, file);
            fclose(file);
            delete appControlData;
        }
    }
    delete[] appRecords;
    return 0;
}

Result getAppControlData(u64 programId, NsApplicationControlData *appControlData)
{
    size_t appControlDataSize = 0;

    memset(appControlData, 0x00, sizeof(NsApplicationControlData));

    Result rc;
    rc = nsGetApplicationControlData(NsApplicationControlSource_Storage, programId, appControlData, sizeof(NsApplicationControlData), &appControlDataSize);
    if (R_FAILED(rc))
        return rc;

    return 0;
}

u64 GetControllerInputs()
{
    ensurePadInitialized();
    padUpdate(&g_pad);
    return padGetButtonsDown(&g_pad);
}
} // namespace Utils
