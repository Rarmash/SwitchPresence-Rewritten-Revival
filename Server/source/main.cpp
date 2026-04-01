#include "Sockets.h"
#include "Utils.h"
#include <cstdio>

extern "C"
{
    u32 __nx_applet_type = AppletType::AppletType_None;

    // setup a fake heap
    #define HEAP_SIZE 0x200000
    char fake_heap[HEAP_SIZE];

    // we override libnx internals to do a minimal init
    void __libnx_initheap(void)
    {
        extern char *fake_heap_start;
        extern char *fake_heap_end;

        // setup newlib fake heap
        fake_heap_start = fake_heap;
        fake_heap_end = fake_heap + HEAP_SIZE;
    }

    void __appInit(void)
    {
        R_ASSERT(smInitialize());
        R_ASSERT(setsysInitialize());
        SetSysFirmwareVersion fw;
        R_ASSERT(setsysGetFirmwareVersion(&fw));
        hosversionSet(MAKEHOSVERSION(fw.major, fw.minor, fw.micro));
        setsysExit();
        R_ASSERT(setInitialize());
        R_ASSERT(fsInitialize());
        fsdevMountSdmc();
        R_ASSERT(pmdmntInitialize());
        R_ASSERT(nsInitialize());
        R_ASSERT(pminfoInitialize());
        constexpr SocketInitConfig sockConf = {
            .tcp_tx_buf_size = 0x800,
            .tcp_rx_buf_size = 0x800,
            .tcp_tx_buf_max_size = 0x4000,
            .tcp_rx_buf_max_size = 0x4000,
            .udp_tx_buf_size = 0x0,
            .udp_rx_buf_size = 0x0,
            .sb_efficiency = 1,
            .num_bsd_sessions = 3,
            .bsd_service_type = BsdServiceType_Auto,
        };
        R_ASSERT(socketInitialize(&sockConf));
        Utils::logLine("sysmodule init complete hos=%u.%u.%u", HOSVER_MAJOR(hosversionGet()), HOSVER_MINOR(hosversionGet()), HOSVER_MICRO(hosversionGet()));
        smExit();
    }

    void __appExit(void)
    {
        Utils::logLine("sysmodule exit");
        socketServerExit();
        socketExit();
        pminfoExit();
        nsExit();
        pmdmntExit();
        fsdevUnmountAll();
        fsExit();
        setExit();
    }
}

static u64 lastProcessId = 0;
static u64 lastProgramId = 0;
static const char * lastGameName = "A game";
static u32 noApplicationStreak = 0;

int main(int argc, char **argv)
{
    remove("sdmc:/SwitchPresence.log");
    Utils::logLine("main start");
    R_ASSERT(socketServerInitialize());

    while (true)
    {
        u64 processId;
        u64 programId = 0;
        const Result appRc = pmdmntGetApplicationProcessId(&processId);

        if (R_SUCCEEDED(appRc))
        {
            noApplicationStreak = 0;
            Utils::logLine("application pid=0x%016llX", static_cast<unsigned long long>(processId));
            if (lastProcessId != processId)
            {
                lastProcessId = processId;
                if (R_SUCCEEDED(pminfoGetProgramId(&programId, processId)))
                {
                    if (lastProgramId != programId)
                    {
                        lastProgramId = programId;
                        lastGameName = Utils::getAppName(programId);
                    }
                }
                else
                {
                    Utils::logLine("pminfoGetProgramId failed for pid=0x%016llX", static_cast<unsigned long long>(processId));
                }
            }

            socketServerUpdateTitle(lastProgramId, lastGameName);
        }
        else
        {
            Utils::logLine("no application process rc=0x%X", static_cast<unsigned int>(appRc));
            if (++noApplicationStreak >= 3)
            {
                lastProcessId = 0;
                lastProgramId = 0;
                lastGameName = "SNULL";
                socketServerUpdateTitle(0, "SNULL");
            }
        }

        svcSleepThread(1e+9L);
    }
}
