// A stand-in for the 627 KR client's side of the billing window protocol (spec round27-cash-shop-balance.md 2.4 / 3.2),
// used by billing_tests.exe. It does what the client does: FindWindowW(NULL, title) once, SendMessageW(WM_COPYDATA,
// wParam = own window, dwData 0, cbData = length + 1) and takes the answer as a WM_COPYDATA whose wParam must be the
// launcher window.
//
//   billing_fake_client.exe <title> <mode> <balance1> <buy balance> <balance2> <character> <min buy ms> <max buy ms> [login|0|0]
//     mode mem  : a CStringW with the login id is put where the client keeps it (variable at 0x0118E864)
//     mode ansi : the same as a CStringA
//     mode none : nothing there (the billing window has to use the command line / the purchase's character)
//     the login for mem / ansi comes from the environment variable RC627_FAKE_LOGIN
// Linked at the client's fixed base 0x400000 without ASLR, with a 15 MB zero-filled array in the image, so that the
// client's address 0x0118E864 lies inside this image's own data (as it does in the client).
// Exit code: 0 all checks passed, 1 a check failed, 3 the address is not inside the array.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static unsigned char g_image_filler[0xF00000];   // .bss: no bytes in the file

static HWND g_launcher = nullptr;
static bool g_in_send = false;
static int g_replies = 0;
static std::string g_reply;
static bool g_reply_in_send = false, g_reply_from_launcher = false, g_reply_nul = false;
static int g_failed = 0;

static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failed;
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COPYDATA) {
        const COPYDATASTRUCT* cds = reinterpret_cast<const COPYDATASTRUCT*>(lp);
        ++g_replies;
        g_reply_in_send = g_in_send;
        g_reply_from_launcher = reinterpret_cast<HWND>(wp) == g_launcher;   // the client drops anything else (0x004F0B09)
        const char* data = static_cast<const char*>(cds->lpData);
        g_reply_nul = cds->cbData > 0 && data[cds->cbData - 1] == 0;        // the client reads up to the NUL
        g_reply.assign(data, cds->cbData ? cds->cbData - 1 : 0);
        return 1;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HWND g_self = nullptr;

static LRESULT request(const std::string& text) {
    COPYDATASTRUCT cds = {};
    cds.dwData = 0;
    cds.cbData = static_cast<DWORD>(text.size() + 1);
    cds.lpData = const_cast<char*>(text.c_str());
    g_in_send = true;
    LRESULT r = SendMessageW(g_launcher, WM_COPYDATA, reinterpret_cast<WPARAM>(g_self), reinterpret_cast<LPARAM>(&cds));
    g_in_send = false;
    return r;
}

// Pumps messages until a reply arrived or ms passed; returns the time waited.
static DWORD pump(DWORD ms, int replies_before) {
    DWORD start = GetTickCount();
    for (;;) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (g_replies > replies_before) break;
        DWORD waited = GetTickCount() - start;
        if (waited >= ms) break;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, ms - waited < 20 ? ms - waited : 20, QS_ALLINPUT);
    }
    return GetTickCount() - start;
}

static void expect_reply(const char* name, const std::string& text, const std::string& want, DWORD min_ms, DWORD max_ms) {
    char line[512];
    int before = g_replies;
    g_reply.clear();
    DWORD t0 = GetTickCount();
    LRESULT r = request(text);
    std::snprintf(line, sizeof line, "%s: SendMessage returns the launcher window (0x%08X, got 0x%08X)", name,
                  static_cast<unsigned>(reinterpret_cast<uintptr_t>(g_launcher)), static_cast<unsigned>(r));
    check(reinterpret_cast<HWND>(r) == g_launcher, line);
    std::snprintf(line, sizeof line, "%s: no answer while SendMessage was still running", name);
    check(g_replies == before, line);
    pump(max_ms + 3000, before);
    DWORD took = GetTickCount() - t0;
    std::snprintf(line, sizeof line, "%s: one answer \"%s\" (got %d: \"%s\") after %lu ms", name, want.c_str(), g_replies - before,
                  g_reply.c_str(), took);
    check(g_replies == before + 1 && g_reply == want, line);
    std::snprintf(line, sizeof line, "%s: answer wParam is the launcher window, NUL terminated, not inside SendMessage", name);
    check(g_reply_from_launcher && g_reply_nul && !g_reply_in_send, line);
    std::snprintf(line, sizeof line, "%s: answer time %lu ms within %lu..%lu", name, took, min_ms, max_ms);
    check(took >= min_ms && took <= max_ms, line);
}

static void expect_refused(const char* name, const std::string& text) {
    char line[512];
    int before = g_replies;
    LRESULT r = request(text);
    pump(300, before);
    std::snprintf(line, sizeof line, "%s: returns 0 (got 0x%08X) and no answer follows (%d)", name, static_cast<unsigned>(r), g_replies - before);
    check(r == 0 && g_replies == before, line);
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 9) {
        std::printf("usage: billing_fake_client <title> <mem|ansi|none> <balance1> <buy balance> <balance2> <character> <min buy ms> <max buy ms> [login|...]\n");
        return 2;
    }
    std::wstring title = argv[1], mode = argv[2];
    int balance1 = _wtoi(argv[3]), buy_balance = _wtoi(argv[4]), balance2 = _wtoi(argv[5]), character = _wtoi(argv[6]);
    DWORD min_buy = static_cast<DWORD>(_wtoi(argv[7])), max_buy = static_cast<DWORD>(_wtoi(argv[8]));

    if (mode == L"mem" || mode == L"ansi") {
        char login[128] = "";
        GetEnvironmentVariableA("RC627_FAKE_LOGIN", login, sizeof login);
        // the page that holds the variable 0x0118E864, and the string object on the same page
        unsigned char* page = reinterpret_cast<unsigned char*>(0x0118E000);
        if (page < g_image_filler || page + 0x1000 > g_image_filler + sizeof g_image_filler) {
            std::printf("0x0118E000 is not inside the image filler (%p..%p)\n", static_cast<void*>(g_image_filler),
                        static_cast<void*>(g_image_filler + sizeof g_image_filler));
            return 3;
        }
        // ATL CStringData { IAtlStringMgr* pStringMgr; int nDataLength; int nAllocLength; long nRefs; } then the text
        unsigned char* object = page + 0x100;
        int length = static_cast<int>(std::strlen(login));
        std::memcpy(object + 4, &length, 4);
        std::memcpy(object + 8, &length, 4);
        unsigned char* data = object + 16;
        if (mode == L"mem")
            for (int i = 0; i <= length; ++i) reinterpret_cast<wchar_t*>(data)[i] = static_cast<wchar_t>(login[i]);
        else std::memcpy(data, login, static_cast<size_t>(length) + 1);
        unsigned int pointer = static_cast<unsigned int>(reinterpret_cast<uintptr_t>(data));
        std::memcpy(page + 0x864, &pointer, 4);
    }

    WNDCLASSW wc = {};
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"rc627FakeGameWindow";
    RegisterClassW(&wc);
    g_self = CreateWindowExW(0, wc.lpszClassName, L"fake game window", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
    check(g_self != nullptr, "own window");

    g_launcher = FindWindowW(nullptr, title.c_str());   // the client: once, at start (0x004F0679)
    check(g_launcher != nullptr, "FindWindowW(NULL, title) finds the billing window");
    if (!g_launcher) return 1;
    check(!IsWindowVisible(g_launcher), "the billing window is hidden");

    expect_reply("balance", "52401F44-E3B9-4bc9-A58F-89A477DF3726", "CASH=" + std::to_string(balance1), 0, 2000);

    expect_refused("charge 690D6E17", "690D6E17-6D6A-4f51-9F8A-F81339DAB686");
    expect_refused("coupon 7F7D5D1D", "7F7D5D1D-E648-4b56-9161-C5FF277B9C4D=27701");
    expect_refused("gift D065B59C", "D065B59C-67EF-4aa9-B822-6A9142299318=27701|1|2");
    expect_refused("4A027B02", "4A027B02-1C87-46FC-BF8F-6C5C87A6E827");
    expect_refused("8F7D5D1D", "8F7D5D1D-E648-4b56-9161-C5FF277B9C4D");
    expect_refused("buy GUID without '='", "6487A280-3B1C-4e8f-9DA5-FDADD9978041");
    expect_refused("garbage", "hello");
    expect_refused("empty", "");

    expect_reply("buy", "6487A280-3B1C-4e8f-9DA5-FDADD9978041=27701|0|" + std::to_string(character) + "|0|0|0|",
                 "RESULT=1|RETMSG=OK|CASH=" + std::to_string(buy_balance), min_buy, max_buy);

    expect_reply("balance again", "52401F44-E3B9-4bc9-A58F-89A477DF3726", "CASH=" + std::to_string(balance2), 0, 2000);

    std::printf("%s (%d failed)\n", g_failed ? "FAILED" : "PASSED", g_failed);
    return g_failed ? 1 : 0;
}
