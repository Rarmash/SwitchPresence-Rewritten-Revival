#pragma once
#include <switch.h>

#define PACKETMAGIC 0xFFAADD23u
#define PORT 0xCAFE

struct NX_PACKED titlepacket
{
    u64 magic;
    u64 programId;
    char name[612];
};

static_assert(sizeof(titlepacket) == 628, "titlepacket layout must match PresenceClient protocol");

Result socketServerInitialize();
void socketServerUpdateTitle(u64 programId, const char *name);
void socketServerExit();
