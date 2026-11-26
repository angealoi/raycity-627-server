#include "status.h"

#include <cstdio>

namespace rc {

const std::vector<ModuleDef>& modules() {
    static const std::vector<ModuleDef> list = {
        {"CS", "CenterServer", "CenterServer", "CenterServer.exe", "rc627cs.dll", 0, "rc627_cs.log"},
        {"GS", "GameServer", "GameServer", "GameServer.exe", "rc627gs.dll", 2, "rc627_gs.log"},
        {"AA", "AuctionAgent", "Agent\\Auction", "AuctionAgent.exe", "rc627aa.dll", 2, "rc627_aa.log"},
        {"CA", "ChatAgent", "Agent\\Chat", "ChatAgent.exe", "rc627ca.dll", 1, "rc627_ca.log"},
        {"MA", "MessengerAgent", "Agent\\Messenger", "MessengerAgent.exe", "rc627ma.dll", 1, "rc627_ma.log"},
        {"RA", "RaceAgent", "Agent\\Race", "RaceAgent.exe", "rc627ra.dll", 2, "rc627_ra.log"},
        {"TA", "TrafficAgent", "Agent\\Traffic", "TrafficAgent.exe", "rc627ta.dll", 1, "rc627_ta.log"},
    };
    return list;
}

std::vector<int> ready_ports(const std::string& key, int center_port, const ServerPorts& p) {
    std::vector<int> out;
    auto add = [&](int v) {
        if (v > 0) out.push_back(v);
    };
    if (key == "CS") {
        add(center_port);
        if (center_port > 0) add(center_port + 1);
    } else if (key == "GS") add(p.game);
    else if (key == "AA") add(p.auction);
    else if (key == "CA") add(p.chat);
    else if (key == "MA") add(p.messenger);
    else if (key == "RA") add(p.race);
    else if (key == "TA") add(p.traffic);
    return out;
}

int expected_center_port(const std::string& key, int center_port) {
    if (key == "CS" || center_port <= 0) return 0;
    return key == "GS" ? center_port : center_port + 1;
}

ExitKind classify_exit(uint32_t code) {
    if (code == 0) return ExitKind::Clean;
    if (code == 0x627) return ExitKind::PatchFailed;
    if (code == 0xC0000135u) return ExitKind::DllMissing;
    if (code == 1) return ExitKind::Killed;
    if ((code & 0xF0000000u) == 0xC0000000u || (code & 0xF0000000u) == 0xE0000000u) return ExitKind::Crash;
    return ExitKind::Other;
}

std::string describe_exit(uint32_t code) {
    char hex[32];
    std::snprintf(hex, sizeof hex, "0x%08X", code);
    std::string text;
    switch (classify_exit(code)) {
        case ExitKind::Clean: text = "스스로 종료(코드 0)"; break;
        case ExitKind::PatchFailed: text = "rc627 DLL 패치 실패(기대 바이트 불일치 등, DLL 로그 확인)"; break;
        case ExitKind::DllMissing: text = "필요한 DLL 을 찾지 못함(STATUS_DLL_NOT_FOUND)"; break;
        case ExitKind::Killed: text = "강제 종료됨(TerminateProcess 코드 1)"; break;
        case ExitKind::Crash:
            text = code == 0xC0000005u   ? "크래시(접근 위반)"
                   : code == 0xC0000409u ? "크래시(스택 버퍼 검사 / fail-fast)"
                   : code == 0xC00000FDu ? "크래시(스택 오버플로)"
                                         : "크래시";
            break;
        default: text = "비정상 종료"; break;
    }
    return text + " " + hex;
}

ModState module_state(bool started, bool alive, const std::vector<int>& need, const std::vector<int>& listening) {
    if (!started) return ModState::NotStarted;
    if (!alive) return ModState::Exited;
    for (int port : need) {
        bool found = false;
        for (int l : listening) found = found || l == port;
        if (!found) return ModState::Starting;
    }
    return ModState::Ready;
}

const char* state_text(ModState s) {
    switch (s) {
        case ModState::NotStarted: return "미기동";
        case ModState::Starting: return "기동 중";
        case ModState::Ready: return "준비됨";
        default: return "종료됨";
    }
}

Action decide_on_exit(const std::string& policy, uint32_t exit_code, int restarts_done, int restart_max) {
    if (policy != "restart") return Action::Stop;
    ExitKind kind = classify_exit(exit_code);
    if (kind == ExitKind::PatchFailed || kind == ExitKind::DllMissing) return Action::Stop;
    return restarts_done < restart_max ? Action::Restart : Action::Stop;
}

bool is_gs_first_packet(const unsigned char* d, size_t n) {
    return n >= 8 && d[4] == 0x0B && d[5] == 0x05 && d[6] == 0x1A && d[7] == 0x22;
}

bool valid_password(const std::string& s) {
    if (s.empty() || s.size() > 64) return false;
    for (unsigned char c : s)
        if (c < 0x21 || c > 0x7E) return false;
    return true;
}

bool valid_account_name(const std::string& s) {
    if (s.empty() || s.size() > 32) return false;
    for (char c : s) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
                  c == '-' || c == '@';
        if (!ok) return false;
    }
    return true;
}

}  // namespace rc
