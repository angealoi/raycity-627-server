# native627 18차 — MessengerAgent: 로그인 직후 길드 상태(NP) 밀어 주기 (`rc627ma.dll` 0.3.0-round18)

작성 2026-11-26, 구현 담당. 선행 명세 `round20-skill-remaining.md` 1절(G2)·6절.
표기: `정적 확인`(원본 EXE 바이트를 capstone 으로 직접 디코드 + 덤프 의사코드), `단위 확인`(서버 프로세스 없이, 원본 EXE 이미지를 제 주소에 올린 이미지 시험 포함), `실기 확인`, `추론`, `미확인`.

**실기 상태: 실기를 하지 않았다.** 서버·클라이언트를 띄우지 않았고 `server\` 는 읽기(해시)만 했다. DB 쓰기·IDA 쓰기 없음. 아래 "한다"는 코드가 그렇게 짜여 있고 `build_agents.cmd test` 가 통과했다는 뜻이다. 배치하지 않았다(`server\Agent\Messenger\rc627ma.dll` 은 0.2.0, `A9E84293…9FA3` 그대로).

## 1. 원인 확인 — "MA 가 로그인 전 패킷을 버린다"

| 주장 | 근거 | 상태 |
| --- | --- | --- |
| MA 는 로그인 전 세션의 패킷을 `PqLoginAgent` 만 빼고 응답·로그 없이 버린다 | `ClientTcpCommunicator::onPacket` `MA 0x00474D30`(vtable `0x006E80BC` 칸 12): `0x00474D3C` `movzx ecx, byte [eax+908h] / test / jnz 0x474D77`(분배), 아니면 `0x00474D59` `cmp edx,[0x7653F4]`(PqLoginAgent opcode) `/ jz 0x474D77`, 둘 다 아니면 `0x00474D70` `call 0x401130`(패킷 해제) 후 `ret 4` | 정적 확인 |
| 그 바이트(세션 `+0x908`)는 로그인 응답 직전에야 1 이 된다 | `PrCenterUserEnterRace` 성공 잡 처리기 `MA 0x00475220`(잡 키 `0x1F2F0001`, 등록 `0x004747EB`)의 `0x004757BC` `mov byte [ecx+908h], 1` — 사용자 풀 등록 뒤, `PrLoginAgent` 생성 직전. 이 값을 1 로 쓰는 곳은 여기뿐 | 정적 확인 |
| 그래서 `PcUpdateGuild` 가 `PrLoginAgent` 보다 먼저 온 로그인에서는 클라의 `PqNotifyConnect`·`PqGetGuildGP` 가 사라진다 | 위 두 줄 + 20차 로그(7회 모두 7~12 ms 앞섬, 이후 `PrGetGuildGP` 0건) | 코드 쪽 `정적 확인`, 그 요청이 실제로 MA 에 도착했다가 버려졌는지는 `추론`(MA 수신 로그 없음 — 4절 V1) |

결론: 지시서의 추론은 코드와 일치한다. 수정 방향을 바꿀 이유가 없다.

## 2. 수정

`MA 0x00475220` 을 디투어한다. 원본을 그대로 실행한 뒤, **그 호출이 세션 `+0x908` 을 0 → 1 로 바꿨을 때만** 서버의 `PqNotifyConnect` 처리기 `MA 0x0047ED50` 을 `(ecx = 세션, 패킷 = null)` 로 한 번 부른다. 그 뒤는 전부 580 코드다.

| 지점 | 원본 바이트 | 하는 일 |
| --- | --- | --- |
| `0x00475220` (디투어, thiscall(세션, a2, a3, 잡) `ret 0Ch`) | `55 8B EC 81 EC D0 01 00 00` (9B) | `jmp` → DLL `hook_login_job`. 트램펄린으로 원본 실행, 반환값 그대로 전달 |

검사만 하는 지점(하나라도 다르면 DLL 이 0x627 로 종료, `guild_login_notify=1` 일 때만 검사):

| 이름 | 주소 | 바이트 | 뜻 |
| --- | --- | --- | --- |
| `kOnPacket` | `0x00474D30` | `55 8B EC 83 EC 38` | 수신 게이트 함수 |
| `kLoginGate` | `0x00474D3C` | `0F B6 88 08 09 00 00 85 C9 75 30` | `+0x908` 검사 |
| `kLoginGateOpcode` | `0x00474D59` | `3B 15 F4 53 76 00 74 16` | PqLoginAgent 만 통과 |
| `kLoginJobOkSetFlag` | `0x004757BC` | `C6 81 08 09 00 00 01` | 로그인 완료 표시 |
| `kLoginJobOkEnd` | `0x00475E23` | `8B E5 5D C2 0C 00` | 유일한 출구(`ret 0Ch`) |
| `kLoginJobOkRegistration` | `0x004747EB` | `68 20 52 47 00 68 01 00 2F 1F B9 20 59 76 00` | 유일한 참조(잡 등록) |
| `kNotifyConnect` | `0x0047ED50` | `55 8B EC 81 EC 4C 01 00 00 89 8D B8 FE FF FF` | 호출 대상(디투어 아님), thiscall(세션, 패킷) `ret 4` |
| `kNotifyConnectCid` | `0x0047ED6A` | `8B 85 B8 FE FF FF 8B 88 14 09 00 00` | 인자에서 쓰는 것은 세션 `+0x914`(cid)뿐 |
| `kNotifyConnectGuildCall` | `0x0047EE31` | `E8 2A 15 02 00` | `call 0x4A0360`(ecx = 길드 시스템 `0x7287D0`) |
| `kNotifyConnectNullPacket` | `0x0047EF2B` | `83 7D 08 00 74 14` | 패킷은 null 이 아닐 때 해제만 한다 |
| `kNotifyConnectEnd` | `0x0047F035` | `8B E5 5D C2 04 00` | 출구 |
| `kNotifyConnectRegistration` | `0x0047433B` | `68 50 ED 47 00 68 C0 FC 71 00 B9 20 59 76 00` | 유일한 참조(클라 그룹 등록) |

### 2.1 `0x0047ED50` 이 하는 일 (`정적 확인`, 의사코드 + 디스어셈블)
1. `GetCharacterID2GuildIDX(세션+0x914)` → 성공하면 세션 `+0x918` = 길드 번호.
2. `+0x918` ≠ 0 이면 `0x004A0360(길드, 세션)`: 콘텐츠 키 **`hasNewGuild2010` 이 없으면 바로 끝**(이 DLL 은 건드리지 않는다 — SQL `GetContentRelease` 쪽에서 키 추가). 있으면 `0x004A05C0`: 기존 cid 매핑 제거(`0x004A07B0`) 후 cid → 길드 맵 등록, 길드 온라인 목록에 세션 추가(`0x00490920`, cid 로 중복 검사), `0x00493FD0` = **그 세션에 `PrGetGuildGP{GuildIDX, CurrentGP}`**, 이어서 `ChkGuildDailyLog` → 그날 첫 접속이면 길드 경험치 +100·GP +20.
3. `0x004A09C0` 으로 길드를 찾으면 `0x00496180` = `PcUpdateGuildSkill`.
4. 패킷이 null 이 아니면 해제(`0x0047EF2B`) — null 을 넘기므로 합성 패킷이 필요 없다(선행 명세 G2 의 "참조수 큰 정적 객체"는 쓰지 않았다).

### 2.2 두 번 도는 경우
클라의 원래 `PqNotifyConnect` 가 로그인 뒤에 도착하면(순서가 반대인 로그인) 같은 경로가 한 번 더 돈다. 맵은 지우고 다시 넣고, 온라인 목록은 cid 로 걸러지고, 일일 보너스는 `ChkGuildDailyLog` 가 막는다(`정적 확인`: `0x004A05C0`·`0x00490920`·`0x004A0360`; 같은 재등록을 `PqMyStateChange` `0x00478670` 도 한다). 결과는 `PrGetGuildGP`·`PcUpdateGuildSkill` 이 한 번 더 가는 것뿐이다(`추론`: 클라 처리기는 값 덮어쓰기).

### 2.3 클라가 받는 순서
`PrLoginAgent` → 친구 목록 등(원본) → `PrGetGuildGP` → `PcUpdateGuildSkill`. 클라의 `PrGetGuildGP` 처리(`CL 0x00526C15`)는 길드 객체 `+12` == GuildIDX 일 때만 NP 를 쓴다. 그 객체는 GS 의 `PcUpdateGuild` 가 채우므로:
- `PcUpdateGuild` 가 먼저(20차 7/7): 이 수정의 `PrGetGuildGP` 로 NP 가 들어간다.
- MA 로그인이 먼저: 이 수정의 `PrGetGuildGP` 는 무시되지만, 그때는 클라의 첫 `PcUpdateGuild` 요청이 로그인된 MA 에 도착하므로 원래 경로로 응답이 간다.

## 3. GS 쪽 `PrGetGuildInfo` 추가 전송(선행 명세 G3) — 하지 않았다

이유: 위 2.3 의 두 순서 모두 MA 쪽만으로 NP 가 들어간다(GS 경로는 같은 값을 한 번 더 쓰는 보강일 뿐). GS DLL 은 지금 실기 중인 0.19/0.20 계열이고, 로그인 경로(`GS 0x00584370`)에 합성 요청을 끼워 넣는 것은 이득 없이 회귀 위험만 늘린다. 4절 V2 에서 NP 가 여전히 0 이면(예: 클라가 MA 가 아니라 GS 로 `PqGetGuildInfo` 를 보내는데 GS 가 응답하지 않는 경우) 그때 G3 을 넣는다.

## 4. 스위치·로그

- `server\Agent\Messenger\rc627.ini` `[features] guild_login_notify=0|1`(기본 1 = 파일 없음). 0 이면 `0x00475220` 을 건드리지 않고 관련 검사도 하지 않는다(580 동작). 끄면 `features: WARNING` 줄이 남는다.
- 기동 로그 `server\Agent\Messenger\log\rc627_ma.log`:
  - `rc627ma loaded: version=0.3.0-round18`
  - `features: … guild_login_notify=1 …`
  - `detour ok kLoginJobOk @0x00475220 …`
  - `guild_login: login job 0x475220 detoured, PqNotifyConnect 0x47ED50 runs once after every messenger login`
  - `rc627ma ready: 12 patches applied`(0.2.0 은 11, 스위치를 끄면 11)
- 로그인마다(처음 5회, 이후 1000회마다): `guild_login: #N character <cid> logged in, PqNotifyConnect path run (guild <GuildIDX>)`. guild 0 = 길드 없음 또는 `GetCharacterID2GuildIDX` 실패.

## 5. 시험 (`native627\build_agents.cmd test`, 서버 프로세스 없음) — 전부 통과

| 시험 | 내용 | 결과 |
| --- | --- | --- |
| `ta_tests.exe` | `src\ma\guild_login.h` 의 판정(0→1 일 때만), 세션 필드 오프셋 | 1429 검사 0 실패 |
| `agent_image_host.exe ma <원본 EXE> rc627ma.dll` | 원본 MessengerAgent.exe 이미지에 DLL 로드(검사 13곳 + 디투어 실제 적용). `0x475220` 을 실제 주소에서 호출(본문은 시험 콜백으로 대체): 성공 로그인 → `0x47ED50` 주소가 (세션, null) 로 1회 호출 / 실패 로그인(플래그 0 유지) → 0회 / 이미 로그인된 세션 → 0회 / 다음 로그인 → 다시 1회. 반환값 전달, 스택 인자 3개 정리(esp 차 0) | 86 검사 0 실패 |
| 같은 호스트 `… guild_login_notify0` | `[features] guild_login_notify=0` 으로 로드: `0x475220` 원본 그대로(`55`), 어떤 경우에도 호출 0회, 패치 11 | 82 검사 0 실패 |
| `tools\check_hooks_agents.py --require-decode` | 표 39곳(디투어 6) ↔ 원본·패치본 EXE 바이트, 새 관계: 두 처리기 주소가 파일에 각 1회, 등록이 그 주소·잡 키 `0x1F2F0001` 을 push, 게이트와 처리기가 같은 세션 바이트, 처리기 출구가 `ret 0Ch` 하나, `kNotifyConnectGuildCall` = `call 0x4A0360` | 통과 |

시험이 **못 하는 것**: 실제 `0x475220`·`0x47ED50` 본문(DB·사용자 풀·길드 시스템이 필요), 실제 연결, 호출 스레드. 전부 실기 몫이다.

## 6. 산출물·배치

| 파일 | SHA256 |
| --- | --- |
| `native627\dist\pinned-0.21.0\rc627ma.dll` (= `dist\ma\rc627ma.dll`, `build\bin-agents\rc627ma.dll`), 410112 B | `AE85E91BEC8760C1331135240B2EA5E260A6DE3049EAF2854684EA06B21046AF` |

- `pinned-0.21.0\` 은 `pinned-0.20.0\` 의 사본에서 `rc627ma.dll` 만 바꾼 것이다(나머지 8개 파일 해시 동일, `SHA256SUMS.txt` 참조). `pinned-0.20.0\` 이하 기존 폴더는 그대로다.
- 배치(서버가 꺼져 있을 때): `native627\dist\pinned-0.21.0\rc627ma.dll` → `server\Agent\Messenger\rc627ma.dll` 교체. EXE(`MessengerAgent.exe` 패치본 `B329E8C0…D2B7`)는 그대로. 되돌리기 = `pinned-0.20.0\rc627ma.dll`.
- 같이 있어야 효과가 나는 것: SQL 쪽 `GetContentRelease` 의 `hasNewGuild2010`·`hasNewGuild2011` 추가와 CS 재기동(선행 명세 G1). 키가 없으면 이 수정은 `GetCharacterID2GuildIDX` 한 번만 부르고 아무것도 보내지 않는다.
- `build_agents.cmd` 는 네 DLL 을 모두 다시 빌드해 `dist\<m>\` 에 복사한다. 이번에는 `dist\ta`·`dist\ca`·`dist\cs` 를 빌드 전 파일로 되돌려 두었다(바뀐 것은 `dist\ma` 뿐).

## 7. 실기 확인 절차 (verifier)

| # | 무엇을 | 기대 |
| --- | --- | --- |
| V0 | MA 기동 | `rc627_ma.log` 에 4절의 5줄, `ready: 12 patches applied`. `expect FAIL`·종료 코드 0x627 이면 EXE 가 다른 빌드 |
| V1 | 원인 확정(선택) | 배치 전 상태에서 MA `0x00474D70`(게이트의 해제 호출) 진입 시 패킷 `+0x10` opcode 기록 → `PqNotifyConnect 0x2F320604`·`PqGetGuildGP 0x1D04046D` 가 로그인 전 세션에서 버려지는지 |
| V2 | G1(SQL 키) + 이 DLL 배치 후 길드원(12579, 길드 2) 로그인 | MA 로그 `guild_login: #1 character 12579 logged in … (guild 2)`, 클라 rx `PrGetGuildGP{2, 100000}`(그날 첫 접속이면 +20 과 `PcGuildGPChanged`), `PcUpdateGuildSkill`, 클라 메모리 `0x01190568` = GP, 길드 창 NP 표시. `GlobalAccount.dbo.RC627_GuildDailyLog` 에 행 |
| V3 | 길드 스킬 사용(선행 명세 V3) | `PqUseSkill` → `PrUseSkill{801, 0}`(cid → 길드 맵이 채워졌으므로 결과 1 이 아님) |
| V4 | 회귀 | 길드 없는 캐릭터 로그인: 로그 `(guild 0)`, 추가 패킷 없음, 친구 목록·귓속말 정상. 재로그인·채널 이동(MA 재접속)마다 로그 1줄, `PrGetGuildGP` 1회(클라 요청이 뒤늦게 통과하면 2회 — 2.2). 2클라 동시 로그인에서 MA 생존 |
| V5 | 스위치 | `guild_login_notify=0` 으로 기동 → `ready: 11`, 20차와 같은 증상(NP 0) 재현 |

## 8. 남은 불확실성

1. `0x00475220` 이 불리는 스레드에서 `0x0047ED50` 을 부르는 것의 안전성: 같은 함수가 그 자리에서 이미 동기 DB 호출·송신·길드 관련 호출(`0x004AC3A0`)을 하므로 문제없다고 본다(`추론`). 실기 V4 의 2클라 동시 로그인으로 본다.
2. 키가 켜진 뒤 일일 보너스(GP +20, 경험치 +100)가 로그인 시점에 처리된다 — 580 설계 그대로지만 지금까지 한 번도 돌지 않은 경로다(`RC627_GuildDailyLog` 0행). `ChkGuildDailyLog`·`SetGuildPoint`·`SetGuildLevelInfo` 프로시저의 실기 동작은 `미확인`.
3. 클라가 NP 요청을 MA 가 아니라 GS 로 보내는 구성(에이전트 객체 `+144` = 0)이라면 이 수정과 무관하게 GS 가 `PrGetGuildInfo` 로 답해야 한다 — 3절.

## 9. 바뀐 파일

```
native627\src\ma\h_guild_login.cpp      (새) 디투어 본문·설치
native627\src\ma\guild_login.h          (새) 세션 오프셋, 판정 함수(Win32 비의존)
native627\src\ma\hook_table_ma.h        지점 13개 추가
native627\src\ma\ma.h                   Features.guild_login_notify, install_guild_login
native627\src\ma\dllmain.cpp            버전 0.3.0-round18, 스위치, 설치 호출
native627\build_agents.cmd              SRC_ma 에 h_guild_login.cpp, ma 스위치 끔 시험 1줄
native627\tests\agent_image_test.cpp    ma 로그인 잡 시험, guild_login_notify0 인자
native627\tests\ta_tests.cpp            판정 단위 시험
native627\tools\check_hooks_agents.py   ma 관계 검사 추가
native627\dist\ma\rc627ma.dll, native627\dist\pinned-0.21.0\*
native627\RESUME.md
```
