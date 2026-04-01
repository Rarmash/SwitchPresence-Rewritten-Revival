#include "Sockets.h"
#include "Results.h"
#include "Utils.h"
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <cerrno>

namespace
{
Thread g_socketThread{};
alignas(0x1000) u8 g_socketThreadStack[0x8000];
Mutex g_packetLock;
volatile bool g_running = false;
titlepacket g_currentPacket{};

int g_serverSocket = -1;
int g_clientSocket = -1;

void closeClientSocket()
{
    if (g_clientSocket >= 0)
    {
        Utils::logLine("closing client fd=%d", g_clientSocket);
        close(g_clientSocket);
        g_clientSocket = -1;
    }
}

void closeServerSocket()
{
    if (g_serverSocket >= 0)
    {
        Utils::logLine("closing server fd=%d", g_serverSocket);
        close(g_serverSocket);
        g_serverSocket = -1;
    }
}

Result openServerSocket()
{
    closeServerSocket();

    g_serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (g_serverSocket == -1)
        return MAKERESULT(Module_Discord, Error_SocketInitFailed);

    Utils::logLine("socket server created fd=%d", g_serverSocket);

    int opt = 1;
    if (setsockopt(g_serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1)
    {
        closeServerSocket();
        return MAKERESULT(Module_Discord, Error_OptFailed);
    }

    sockaddr_in servaddr{};
    servaddr.sin_family = AF_INET;
    servaddr.sin_port = htons(PORT);
    servaddr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(g_serverSocket, reinterpret_cast<const sockaddr *>(&servaddr), sizeof(servaddr)) == -1)
    {
        Utils::logLine("bind failed errno=%d socket_rc=0x%X", errno, static_cast<unsigned int>(socketGetLastResult()));
        closeServerSocket();
        return MAKERESULT(Module_Discord, Error_SocketInitFailed);
    }

    if (listen(g_serverSocket, 20) == -1)
    {
        closeServerSocket();
        return MAKERESULT(Module_Discord, Error_ListenFailed);
    }

    Utils::logLine("socket server listening fd=%d", g_serverSocket);
    return 0;
}

void socketThreadFunc(void *)
{
    titlepacket pendingPacket{};
    size_t pendingOffset = 0;
    constexpr size_t kChunkSize = 64;

    while (g_running)
    {
        if (g_serverSocket < 0)
        {
            if (R_FAILED(openServerSocket()))
            {
                svcSleepThread(1e+9L);
                continue;
            }
        }

        if (g_clientSocket < 0)
        {
            fd_set readfds;
            FD_ZERO(&readfds);
            FD_SET(g_serverSocket, &readfds);
            timeval acceptTimeout{};
            acceptTimeout.tv_sec = 0;
            acceptTimeout.tv_usec = 200000;

            const int selectRc = select(g_serverSocket + 1, &readfds, nullptr, nullptr, &acceptTimeout);
            if (selectRc > 0 && FD_ISSET(g_serverSocket, &readfds))
            {
                g_clientSocket = accept(g_serverSocket, nullptr, nullptr);
                if (g_clientSocket >= 0)
                {
                    Utils::logLine("client accepted fd=%d", g_clientSocket);
                    u32 nonBlocking = 1;
                    if (ioctl(g_clientSocket, FIONBIO, &nonBlocking) == -1)
                        Utils::logLine("failed to set client nonblocking errno=%d socket_rc=0x%X", errno, static_cast<unsigned int>(socketGetLastResult()));
                    timeval sendTimeout{};
                    sendTimeout.tv_sec = 0;
                    sendTimeout.tv_usec = 500000;
                    setsockopt(g_clientSocket, SOL_SOCKET, SO_SNDTIMEO, &sendTimeout, sizeof(sendTimeout));
                    memset(&pendingPacket, 0, sizeof(pendingPacket));
                    pendingOffset = 0;
                }
                else
                {
                    Utils::logLine("accept failed errno=%d socket_rc=0x%X", errno, static_cast<unsigned int>(socketGetLastResult()));
                }
            }

            continue;
        }

        titlepacket packet{};
        mutexLock(&g_packetLock);
        packet = g_currentPacket;
        mutexUnlock(&g_packetLock);

        if (pendingOffset == 0)
            pendingPacket = packet;

        if (pendingOffset == 0)
            Utils::logLine("sendData attempt programId=0x%016llX name=%s", static_cast<unsigned long long>(pendingPacket.programId), pendingPacket.name);

        while (g_running && g_clientSocket >= 0 && pendingOffset < sizeof(pendingPacket))
        {
            errno = 0;
#ifdef MSG_DONTWAIT
#ifdef MSG_NOSIGNAL
            const int flags = MSG_DONTWAIT | MSG_NOSIGNAL;
#else
            const int flags = MSG_DONTWAIT;
#endif
#else
#ifdef MSG_NOSIGNAL
            const int flags = MSG_NOSIGNAL;
#else
            const int flags = 0;
#endif
#endif
            const size_t chunkSize = (sizeof(pendingPacket) - pendingOffset) > kChunkSize
                ? kChunkSize
                : (sizeof(pendingPacket) - pendingOffset);

            const int rc = send(
                g_clientSocket,
                reinterpret_cast<const char *>(&pendingPacket) + pendingOffset,
                chunkSize,
                flags);

            Utils::logLine("sendData rc=%d errno=%d socket_rc=0x%X offset=%u remaining=%u programId=0x%016llX name=%s",
                rc,
                errno,
                static_cast<unsigned int>(socketGetLastResult()),
                static_cast<unsigned int>(pendingOffset),
                static_cast<unsigned int>(sizeof(pendingPacket) - pendingOffset),
                static_cast<unsigned long long>(pendingPacket.programId),
                pendingPacket.name);

            if (rc > 0)
            {
                pendingOffset += static_cast<size_t>(rc);
                continue;
            }

            if (rc == -1 && (errno == EAGAIN || errno == EWOULDBLOCK))
            {
                svcSleepThread(10'000'000L);
                continue;
            }

            closeClientSocket();
            memset(&pendingPacket, 0, sizeof(pendingPacket));
            pendingOffset = 0;
            break;
        }

        if (pendingOffset >= sizeof(pendingPacket))
            pendingOffset = 0;

        svcSleepThread(1e+9L);
    }

    closeClientSocket();
    closeServerSocket();
}
} // namespace

Result socketServerInitialize()
{
    mutexInit(&g_packetLock);
    memset(&g_currentPacket, 0, sizeof(g_currentPacket));
    g_currentPacket.magic = PACKETMAGIC;
    std::strncpy(g_currentPacket.name, "SNULL", sizeof(g_currentPacket.name) - 1);
    g_running = true;

    Result rc = threadCreate(&g_socketThread, socketThreadFunc, nullptr, g_socketThreadStack, sizeof(g_socketThreadStack), 0x2D, -2);
    if (R_FAILED(rc))
        return rc;

    rc = threadStart(&g_socketThread);
    if (R_FAILED(rc))
    {
        threadClose(&g_socketThread);
        g_running = false;
        return rc;
    }

    return 0;
}

void socketServerUpdateTitle(u64 programId, const char *name)
{
    titlepacket packet{};
    packet.magic = PACKETMAGIC;
    packet.programId = programId;
    std::strncpy(packet.name, name ? name : "A Game", sizeof(packet.name) - 1);

    mutexLock(&g_packetLock);
    g_currentPacket = packet;
    mutexUnlock(&g_packetLock);
}

void socketServerExit()
{
    if (!g_running)
        return;

    g_running = false;
    threadWaitForExit(&g_socketThread);
    threadClose(&g_socketThread);
}
