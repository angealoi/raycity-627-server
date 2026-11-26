// Host process of tests\agent_image_test.cpp: an EXE at ImageBase 0x400000 whose image is as large as the largest of
// TrafficAgent / MessengerAgent / ChatAgent / CenterServer (the array below only reserves the address range). It
// loads agent_image_test.dll from its own folder and hands control over; the DLL overwrites this image with the
// server's and ends the process itself. Same scheme as tests\gs_image_host.cpp.
#include <windows.h>

#include <stdio.h>
#include <string.h>

#define AGENT_FIRST 0x401000u
#define AGENT_END 0x9A8000u  // above ImageBase + SizeOfImage of MessengerAgent.exe (0x9A7000), the largest of the four
#pragma section(".0hole", read, write, execute)
__declspec(allocate(".0hole")) unsigned char g_hole[AGENT_END - AGENT_FIRST] = {0};

int main(int argc, char** argv) {
    char path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    while (n && path[n - 1] != '\\') n--;
    strcpy(path + n, "agent_image_test.dll");
    HMODULE dll = LoadLibraryA(path);
    typedef void(__cdecl * RunFn)(int, char**);
    RunFn run = dll ? (RunFn)GetProcAddress(dll, "agent_image_run") : nullptr;
    if (!run) { fprintf(stderr, "cannot load %s (%lu)\n", path, GetLastError()); return 2; }
    g_hole[0] = 0;  // keeps the array (and with it the size of the image)
    run(argc, argv);
    return 3;  // not reached
}
