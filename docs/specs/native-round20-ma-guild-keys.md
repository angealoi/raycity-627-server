# native627 20차 — MessengerAgent: 콘텐츠 키 `hasNewGuild2010`·`hasNewGuild2011` 항상 참 (`rc627ma.dll` 0.4.0-round20)

작성 2026-11-26, 구현 담당. 선행 명세 `round22-guild-skill-ui.md` 1절.
표기: `정적 확인`(원본 EXE 바이트를 capstone 으로 직접 디코드 + 덤프 의사코드), `로그 확인`(서버 로그 직접 읽음), `단위 확인`(서버 프로세스 없이, 원본 EXE 이미지를 제 주소에 올린 이미지 시험 포함), `실기 확인`, `추론`, `미확인`.

**실기 상태: 실기를 하지 않았다.** 서버·클라이언트를 띄우지 않았고 `server\` 는 읽기(로그, 해시)만 했다. DB 쓰기·IDA 쓰기 없음. 배치하지 않았다(`server\Agent\Messenger\rc627ma.dll` 은 0.3.0-round18 `AE85E91B…46AF` 그대로). 아래 "한다"는 코드가 그렇게 짜여 있고 `build_agents.cmd test` 가 통과했다는 뜻이다.

## 1. 원인

| # | 사실 | 근거 | 상태 |
| --- | --- | --- | --- |
| 1 | MA 의 콘텐츠 맵은 CS 가 보내는 `PcUpdateContentsSetting` 하나로만 채워진다. 처리기 `MA 0x473340`(Center 그룹 등록 `0x472479`)이 패킷 `+14h` 맵을 저장소 `0x728080` 에 복사(`0x40CB10`). MA 가 CS 에 요청하는 패킷은 없다 | MA `0x473340`, `0x472440` | 정적 확인 |
| 2 | CS 가 이 패킷을 MA 에 보내는 곳은 둘: ① messenger 의 hello 처리(`CS 0x454930`, `type == "messenger"` 일 때 `0x44A220` 으로 현재 맵 사본을 실어 보냄) ② `GetContentRelease` 결과가 직전과 달라졌을 때(`CS 0x449AE0` → 모든 GS + `0x434D90(pkt, 채널 0, 0, "messenger")`). 대상 분기에서 MA 를 빼는 코드는 없다 — **hello 때 CS 가 가진 맵이 비어 있을 뿐이다** | CS `0x454930`, `0x449AE0`, `0x44A220`, `0x434D90` | 정적 확인 |
| 3 | CS 는 `GetContentRelease` 를 기동 중에 읽지 않는다. ConfigSystem 스레드(`EventReload`, 1초 주기 `CS 0x44B6D0`)가 `now − [+4] ≥ 60000` 일 때 `0x449AE0` 을 부르고, `[+4]` 는 시작 때 0(`CS 0x445E60`), 시계는 `timeGetTime` → 첫 조회는 스레드의 첫 틱(DB 준비 플래그 `byte_4C39E3` 이 선 뒤) | CS `0x44B6D0`, `0x445E60`, `0x469E40` | 정적 확인(첫 조회의 실제 시각은 `미확인`) |
| 4 | 7종은 같은 초에 뜬다(CS·MA 로그 시작 시각이 0~1초 차). MA 의 기동 직후 통계 덤프에 `PcUpdateContentsSetting` 1건 **8바이트**(= 빈 맵)가 찍힌다. 2026-11-25 06:32 이후 통계가 남은 기동 13회가 전부 그렇다(그 전에는 90바이트 1건인 기동도 있다 = CS 가 이미 맵을 가진 뒤에 MA 가 붙은 경우). 30분 뒤 덤프가 있는 6개 세션은 전부 2건(8 + 188 또는 8 + 310바이트) → 맵이 실린 두 번째 패킷은 나중에 온다 | `server\Agent\Messenger\log\packet_0001.log`, `main_0001.log`, `server\CenterServer\log\main_0001.log` | 로그 확인. 두 번째 패킷의 도착 시각은 로그에 없다(`미확인`). 22차 세션(04:58:06)의 05:28 덤프는 머리줄만 남아 있다 |
| 5 | MA 는 hello 가 끝나면 주 스레드에서 길드 시스템을 시작한다(`MA 0x405180` → `0x49F800`). 그 안의 `0x4A2BF0` 이 구역 목록(`0x4692D0`)의 주인 길드마다 `getGuild 0x4A0BE0` → 없으면 `new GuildInstance 0x4904B0` → 적재 `0x490D60`. 즉 **구역 주인 길드는 10초 타이머보다 먼저, 기동 직후에 적재된다**(선행 명세 1.2 #8 의 "첫 10초 틱"보다 이르다. 타이머 `0x4A1C20` 도 같은 일을 하지만 이미 캐시에 있다) | MA `0x405180`, `0x49F800`, `0x4A2BF0`, `0x4A0BE0`, `0x4904B0` | 호출 순서·적재 경로 정적 확인. `0x405180` 이 hello 완료를 기다린 뒤 진행한다는 것과 실제 시각은 `추론` |
| 6 | 적재 `0x490D60` 은 `hasNewGuild2010` 이 참일 때만 `GetGuildSkillList`·`GetSkillImproveList` 를 읽어 길드 `+204` 표를 채우고, `hasNewGuild2011` 이 참일 때만 오일 스킬을 읽는다 | 선행 명세 1.2 #5, 호출 위치 `0x4913DD`, `0x49186C` | 정적 확인 |
| 7 | 맵이 나중에 와도 캐시의 길드는 다시 적재되지 않는다: `0x473340` 은 맵만 바꾼다. 재적재(`0x4A19D0` → `0x490D60`)는 `PcNotifyUpdateGuild`(`0x4734F0`)·`PcNotifyGuildMemberChange`(`0x4735C0`)·만료 뒤 재생성(`0x4A1C20` 끝의 버킷 정리)에서만 일어난다 | MA `0x473340`, `0x4734F0`, `0x4735C0`, `0x4A19D0`, `0x4A1C20` | 정적 확인 |
| 8 | 그래서 길드 2(구역 1~10 주인)는 키 없이 적재돼 `+204` 가 빈 채로 남고, 로그인 때 `PcUpdateGuildSkill` 이 빈 목록으로 나간다 | 3~7 | `추론`(강함). 실기로는 3절 1번 로그로 갈린다 |

MA 가 읽는 키(전수, `정적 확인`): 조회 함수 `0x473F50` 의 호출은 9곳뿐이고(파일 전체 `E8` 스캔, 주소가 값으로 저장된 곳 없음) 전부 `mov ecx,0x728080 / call 0x40CB50 / mov ecx,eax / call 0x473F50` 꼴이다. 키는 두 개뿐이다.

| 호출 | 함수 | 키 |
| --- | --- | --- |
| `0x47291C` | Center 분배 `0x4725A0`(길드 패킷 `0x76579C`) | 2010 |
| `0x473942` | `PcNotifyGuildMemberLevelUp` `0x4738E0` | 2010 |
| `0x481612` | `0x4815B0` | 2010 |
| `0x4913DD` | 길드 적재 `0x490D60`(스킬 목록) | 2010 |
| `0x49186C` | 길드 적재 `0x490D60`(오일) | 2011 |
| `0x491970` | `0x491930` | 2010 |
| `0x491BB4` | `0x491B80`(`GetGuildOilSkill`) | 2011 |
| `0x496326` | 길드 스킬 사용 `0x4962F0` | 2010 |
| `0x4A03A0` | 접속 통지 `0x4A0360`(`PrGetGuildGP`, `PcUpdateGuildSkill`) | 2010 |

`GetContentRelease` 의 나머지 17키는 MA 가 읽지 않는다.

## 2. 수정 — 택한 안과 이유

**택한 안: 명세의 대안 (b)** — 조회 함수 `MA 0x473F50` 을 디투어해 두 키만 항상 참.

(a) "MA 가 올바른 맵을 받게"를 택하지 않은 이유:
- MA DLL 만으로는 불가능하다. MA 는 요청 수단이 없고, hello 시점에 CS 는 보낼 맵이 없다(1절 2·3).
- CS 쪽에서 고치려면(hello 응답 전에 `0x449AE0` 을 먼저 돌림) `rc627cs.dll` 에 첫 디투어를 넣고 **지금 원본 EXE 로 도는 CenterServer 를 임포트 패치본으로 바꿔야** 한다(`src\cs\` 는 I08 바이트 패치뿐, `server\CenterServer\CenterServer.exe` 는 원본, pinned 묶음에 CS DLL 없음). 허브 프로세스의 배치 형태를 바꾸는 일이고, IOCP 스레드에서 DB 조회를 돌리게 되며, 그래도 MA 안에서 "다음 패킷 처리(IOCP 스레드)"와 "길드 시스템 시작(주 스레드)"의 순서는 보장되지 않는다.
- MA 에서 "맵이 온 뒤 캐시 재적재"로 고치면 디투어 3개(적재·맵 수신·재적재 호출)와 기동 중 스레드 경합을 떠안고, 두 번째 패킷이 오기 전의 로그인은 여전히 키 없이 처리된다(`0x4A0360` 이 바로 끝남).
- (b) 는 디투어 하나, 기동 순서·CS 동작과 무관하게 결정적이고, MA 가 이 두 키 말고는 맵을 쓰지 않으므로 다른 기능에 닿지 않는다. 627 전용 서버는 두 기능이 항상 켜져 있어야 한다(DB 도 둘 다 `'true'`).

**재적재 없음 문제**: 해결된다(`정적 확인` + `단위 확인`, 실기 `미확인`). DLL 은 EXE 진입점보다 먼저 패치하므로 기동 직후 `0x4A2BF0` 의 첫 적재부터 두 키가 참이다 → 키 없이 적재된 캐시가 생기지 않는다. 재적재가 필요 없다.

부작용: DB 에서 두 키를 `'false'` 로 바꿔도 MA 는 길드 2010/2011 기능을 끄지 않는다(GS·클라는 DB 값을 따른다). 끄려면 `guild_keys_forced=0`.

### 2.1 패치 지점

| 지점 | 원본 바이트 | 하는 일 |
| --- | --- | --- |
| `0x00473F50` (디투어, thiscall(맵, `const wchar_t**` 키, `char*` 기본값) `ret 8`) | `55 8B EC 83 EC 3C` (6B) | `jmp` → DLL `hook_flag`. 키가 `hasNewGuild2010`/`hasNewGuild2011`(정확히 일치)이면 원본을 기본값 0 으로 한 번 불러 맵의 실제 답을 로그에 남기고 1 반환. 다른 키는 원본 그대로 |
| `0x00473340` (디투어, (ecx 미사용, 패킷) `ret 4`) | `55 8B EC 83 EC 2C` (6B) | **로그 전용.** 패킷의 항목 수(`+24h`)를 읽고 원본 실행, 그 뒤 맵이 두 키에 무엇을 답하는지 기록. 동작 변경 없음 |

검사만 하는 지점(하나라도 다르면 0x627 종료): `kContentFlagFind 0x473F93`(`call 0x471D00`), `kContentFlagEnd 0x474050`(`8B E5 5D C2 08 00`), `kContentStoreMap 0x40CB50`(`… 05 A0 00 00 00` = 저장소 `+A0h`), 호출 9곳 `kContentFlagCall1..9`(각 17B), 키 문자열 `0x6E8030`·`0x6E8E94`(UTF-16), `kContentHandlerStore 0x473380`, `kContentHandlerEnd 0x4733B6`(`8B E5 5D C2 04 00`), `kContentHandlerRegistration 0x472479`. 전부 `src\ma\hook_table_ma.h`.

### 2.2 스위치·로그

`rc627.ini [features]`(배치본에는 ini 없음, 기본 켬): `guild_keys_forced`(조회 디투어), `content_setting_log`(수신 로그 디투어).

`log\rc627_ma.log`:
- 로드: `rc627ma loaded: version=0.4.0-round20`, `guild_keys: content flag reader 0x473F50 detoured, hasNewGuild2010 and hasNewGuild2011 always read as true (9 call sites, no other key is read)`, `content: PcUpdateContentsSetting handler 0x473340 detoured (log only)`, `rc627ma ready: 14 patches applied`(전에는 12).
- 실행 중: `guild_keys: #N hasNewGuild2010 read as true (the content map answered 0)`(키별 처음 5회, 이후 1000회마다), `guild_keys: the content map itself answers true for … from now on (N reads were forced before)`(키별 1회), `content: PcUpdateContentsSetting #N with K entries; the map now answers hasNewGuild2010=… hasNewGuild2011=…`.

### 2.3 시험 (`단위 확인`)

`build_agents.cmd test` 통과: `ta_tests` 1440(키 판정 11건 추가), 이미지 시험 ma 150 / `guild_login_notify0` 146 / `guild_keys0` 150(새 실행), ta 85, ca 55, cs 7, `check_hooks_agents` ma 58곳(디투어 8).
- 이미지 시험: 원본 `MessengerAgent.exe` 이미지의 `0x473F50` 을 실제 주소에서 호출(실제 find `0x471D00`·스핀 플래그 실행, 빈 맵). DLL 전: 두 키 = 기본값. DLL 후: 두 키 = 1, 다른 키·대소문자 다른 키·빈 키 = 기본값, 스택 인자 2개 정리, 스핀 플래그 해제, 저장소 맵 `0x728120` 로도 같음. `0x473340` 은 본문을 잘라 원본 1회 실행·반환값·`ret 4` 확인. `guild_keys0` 이면 두 함수 모두 580 바이트 그대로.
- `check_hooks_agents.py`: 파일의 `call 0x473F50` 전수 = 표의 9곳, 각 호출이 저장소 맵을 싣고 직전에 두 키 문자열 중 하나를 push, 키 문자열 = `guild_keys.h` 의 두 이름, 처리기 주소 참조 1곳.
- 시험하지 못한 것: 값이 든 맵에서의 조회(문자열 → bool `0x4D3620` 이 CRT 임포트를 쓴다), 실제 길드 적재.

## 3. 배치와 실기 확인 절차

배치: 서버 정지 후 `native627\dist\pinned-0.23.0\rc627ma.dll`(SHA256 `601A87A99FEC9FE01EA94EB93AEA9C85876A3F1EE925DF3F30989ED98D59CF6B`) → `server\Agent\Messenger\rc627ma.dll`. `rc627.ini` 는 두지 않는다. 나머지 파일은 pinned-0.22.0 과 같다(GS 0.22.0-round19). SQL 변경 없음.

1. 기동 직후 `server\Agent\Messenger\log\rc627_ma.log`: `ready: 14`. 이어서 `content: PcUpdateContentsSetting #1 with 0 entries; … =0 =0`(hello), 곧바로 `guild_keys: #1 hasNewGuild2010 read as true (the content map answered 0)` 와 `#1 hasNewGuild2011 …`(기동 중 구역 주인 길드 적재 — 이 줄이 #1 패킷 뒤, 로그인 전에 나오면 1절의 원인이 실기 확인된다), 나중에 `content: … #2 with 19 entries; … =1 =1` 과 `the content map itself answers true …`(두 번째 패킷의 실제 도착 시각이 여기서 나온다).
2. DB: 기동 시각 근처에 `GetGuildSkillList`·`GetGuildOilSkill` 실행 1회 이상(`sys.dm_exec_procedure_stats`).
3. 12579(길드 2) 로그인: 클라 rx `PcUpdateGuildSkill` 의 `+20` 맵 **13개**(801~806, 808~810, 821~824), `PrGetGuildGP`.
4. 화면: 메신저(R) → 길드 → 길드 버프 탭이 "획득" 대신 **"사용"**(강화 가능한 것은 "강화").
5. UI 로 801 "사용" 클릭 → tx `PqUseSkill`(messenger) → rx `PrUseSkill{801,0}`, NP −100, 다른 길드원(12585)에 `PcAffectedSkill`.
6. 회귀: 길드 없는 캐릭터 로그인, 2클라 동시 로그인, 주유소 길드 줄(`PrGetGuildFuelList`), 강화 1회(`PqImproveSkill`).
7. 실패 시 분리: `rc627.ini` `[features] guild_keys_forced=0` 으로 580 동작 비교. 그래도 13개가 안 나오면 `0x496180` 직전 길드 `+204` 내용과 종류 판정 `0x4A6810` 을 봐야 한다(선행 명세 7절 1번, `미확인`).

## 4. 바뀐 파일

- 새 파일: `native627\src\ma\h_guild_keys.cpp`, `native627\src\ma\guild_keys.h`
- 수정: `native627\src\ma\hook_table_ma.h`(지점 19개 + 상수 2개), `ma.h`, `dllmain.cpp`(0.4.0-round20), `native627\build_agents.cmd`, `native627\tests\agent_image_test.cpp`, `native627\tests\ta_tests.cpp`, `native627\tools\check_hooks_agents.py`, `native627\RESUME.md`
- 산출물: `native627\dist\pinned-0.23.0\`(MA 만 교체, `SHA256SUMS.txt` 갱신), `native627\dist\ma\rc627ma.dll`(같은 파일). `dist\ta`·`ca`·`cs` 는 빌드 전 파일로 되돌렸다.

## 5. 남은 것

- 실기 전부(3절).
- CS 가 hello 때 빈 맵을 보내는 것 자체는 고치지 않았다. GS 의 `PrFirstPacket` 맵이 기동 직후 비는 문제(선행 명세 대안 C)는 그대로다.
- 두 번째 `PcUpdateContentsSetting` 이 언제 오는지(3절 1번 로그로 확인 가능).
