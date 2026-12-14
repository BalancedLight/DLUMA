#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <wchar.h>

#define DLUMA_ANALYSIS_BRIDGE_IO_DEADLINE_MS 3000ULL

static struct {
    HANDLE stop_event;
    volatile LONG stop_succeeded;
} g_dluma_analysis_bridge;
static HANDLE response_written;
static const char response[] = "authenticated reply";

static LONG dluma_atomic_exchange(volatile LONG* address, LONG value)
{
    return InterlockedExchange(address, value);
}

static void dluma_log_hex(const char* level, const char* message, DWORD value)
{
    fprintf(stderr, "%s %s %lu\n", level, message, value);
}

static int dluma_analysis_bridge_handle_client(HANDLE pipe)
{
    DWORD written = 0;
    int success = WriteFile(pipe, response, sizeof(response), &written, NULL)
        && written == sizeof(response);
    assert(SetEvent(response_written));
    return success;
}

#include "analysis_bridge_worker.generated.h"

int main(void)
{
    WCHAR name[128];
    HANDLE pipe, client, worker;
    ULONG peer = 0;
    DWORD read = 0;
    char reply[sizeof(response)];

    assert(swprintf_s(name, _countof(name), L"\\\\.\\pipe\\DLUMA.Test.Reply.%lu",
                     GetCurrentProcessId()) > 0);
    pipe = CreateNamedPipeW(name, PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_NOWAIT |
                            PIPE_REJECT_REMOTE_CLIENTS, 1, 4096, 4096, 0, NULL);
    assert(pipe != INVALID_HANDLE_VALUE);
    g_dluma_analysis_bridge.stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    response_written = CreateEventW(NULL, TRUE, FALSE, NULL);
    assert(g_dluma_analysis_bridge.stop_event && response_written);
    worker = CreateThread(NULL, 0, dluma_analysis_bridge_worker, pipe, 0, NULL);
    assert(worker && WaitNamedPipeW(name, 1000));
    client = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                         OPEN_EXISTING, 0, NULL);
    assert(client != INVALID_HANDLE_VALUE);
    assert(WaitForSingleObject(response_written, 1000) == WAIT_OBJECT_0);
    Sleep(75);
    assert(ReadFile(client, reply, sizeof(reply), &read, NULL));
    assert(read == sizeof(response) && !memcmp(reply, response, sizeof(reply)));
    assert(GetNamedPipeServerProcessId(client, &peer) && peer == GetCurrentProcessId());
    assert(CloseHandle(client));

    assert(ResetEvent(response_written));
    assert(WaitNamedPipeW(name, 1000));
    client = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                         OPEN_EXISTING, 0, NULL);
    assert(client != INVALID_HANDLE_VALUE);
    assert(WaitForSingleObject(response_written, 1000) == WAIT_OBJECT_0);
    assert(SetEvent(g_dluma_analysis_bridge.stop_event));
    assert(WaitForSingleObject(worker, 1000) == WAIT_OBJECT_0);
    assert(g_dluma_analysis_bridge.stop_succeeded);
    CloseHandle(client);
    CloseHandle(worker);
    CloseHandle(response_written);
    CloseHandle(g_dluma_analysis_bridge.stop_event);
    CloseHandle(pipe);
    return 0;
}
