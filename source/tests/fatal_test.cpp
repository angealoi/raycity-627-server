// Checks bootstrap(): "ok" -> process continues (exit 0); "fail" -> required patch failed -> process is
// terminated with exit code 0x627 and a FATAL line is logged. Linked at /BASE:0x400000 so the ImageBase check passes.
#include <windows.h>

#include <cstdio>
#include <cstring>

#include "../src/common/bootstrap.h"

static bool apply_ok() { return true; }
static bool apply_fail() { return false; }

int main(int argc, char** argv) {
    bool fail = argc > 1 && !strcmp(argv[1], "fail");
    rc627::bootstrap(GetModuleHandleW(nullptr), DLL_PROCESS_ATTACH, "fataltest", "test", fail ? apply_fail : apply_ok);
    printf("survived bootstrap\n");
    return 0;
}
