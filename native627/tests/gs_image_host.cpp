// Host process of tests\gs_image_test.cpp: an EXE at ImageBase 0x400000 whose image is as large as GameServer.exe's
// (the array below only reserves the address range). It loads gs_image_test.dll from its own folder and hands
// control over; the DLL overwrites this image with the server's and ends the process itself.
#include <windows.h>

#include <stdio.h>
#include <string.h>

#define GS_FIRST 0x401000u
#define GS_END 0xBBC000u  // ImageBase + SizeOfImage of the original GameServer.exe
#pragma section(".0hole", read, write, execute)
__declspec(allocate(".0hole")) unsigned char g_hole[GS_END - GS_FIRST] = {0};

int main(int argc, char** argv) {
    char path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    while (n && path[n - 1] != '\\') n--;
    strcpy(path + n, "gs_image_test.dll");
    HMODULE dll = LoadLibraryA(path);
    typedef void(__cdecl * RunFn)(int, char**);
    RunFn run = dll ? (RunFn)GetProcAddress(dll, "gs_image_run") : nullptr;
    if (!run) { fprintf(stderr, "cannot load %s (%lu)\n", path, GetLastError()); return 2; }
    g_hole[0] = 0;  // keeps the array (and with it the size of the image)
    run(argc, argv);
    return 3;  // not reached
}
