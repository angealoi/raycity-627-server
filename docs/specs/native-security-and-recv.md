# native627 — GS 무권한 처리기 보호, 에이전트 수신 쪽 DestinationItem·수신 재개, patch-list 114행 대조 (2026-11-25)

표기: `정적 확인` = 원본 EXE 바이트(capstone)나 덤프 의사코드에서 직접 읽음, `단위 확인` = 서버 프로세스 없이 돌린 시험(원본 EXE 이미지를 제 주소에 올려 DLL 을 적용하고 실제 서버 코드를 실행하는 이미지 시험 포함), `실기 확인` = 627 클라이언트로 봄, `추론`, `미확인`.

**실기 상태: 이 문서의 어떤 것도 실기를 돌리지 않았다.** 서버·클라이언트·Frida 를 띄우지 않았고 `WORK\server\`, `dist\pinned-*`, LocalDB 는 건드리지 않았다. 아래 "한다"는 코드가 그렇게 짜여 있고 `build.cmd test`·`build_ra.cmd test` 가 통과한다는 뜻이다.

## 0. 결과 요약

- patch-list 114행 대조표: `specs-20261125\patch-list-status.csv` — 구현됨 95, 불필요 12, 부분 4(B15, H03, H05, I08), 미구현 3(E18, E19, E21).
- 이번에 새로 넣은 것
  - `rc627gs.dll` 0.9.0-security (패치 101 → 119): 새 영역 `security`(G01, G07·G08 GS 쪽, G10, G11, G12, G13, G15, G17, I12)와 `quest` 영역의 DestinationItem 읽기 쪽(D03 수신).
  - `rc627ta/ma/ca.dll` 0.2.0 (11/8/7 → 14/11/10), `rc627ra.dll` 0.4.0 (23 → 26), `rc627aa.dll` 0.5.0 (11 → 16): 수신 루프 문맥, length mismatch 뒤 재수신(게임 클라이언트 연결만), DestinationItem 읽기 쪽 u16. AA 는 쓰기 쪽 u16(D06 의 AA 행)도 처음 들어갔다.
- 패치하지 않기로 판정한 것: G14(PqServerRelay — 627 정상 흐름이 씀), G16, G05·G06(선택, 원본 검사를 627 값이 통과), I08 의 GS·AA(선택), I11(비권장).
- 시험: `build.cmd test` 통과(gs_tests 14376, gs_image_test 437, 에이전트 이미지 시험 ta 85 / ma 58 / ca 55 / cs 7, check_hooks 336곳·디투어 65), `build_ra.cmd test` 통과(ra_image_test 140, check_hooks_ra 79곳), `tests\aa_image_test.cpp` 수동 빌드·실행 31 통과.

## 1. 산출물 위치와 배치 상태

| DLL | 버전 | 새 빌드 위치 | `dist\` | 비고 |
| --- | --- | --- | --- | --- |
| rc627gs | 0.9.0-security | `native627\build\bin\rc627gs.dll` | `dist\gs` 는 0.8.0 그대로(건드리지 않음) | 통합 담당이 복사 |
| rc627aa | 0.5.0 | `native627\build\bin\rc627aa.dll` | `dist\aa` 는 0.4.0 그대로 | 같음 |
| rc627ra | 0.4.0 | `build\bin-ra\` | **`dist\ra` 가 빌드 스크립트에 의해 0.4.0 으로 덮였다** | `build_ra.cmd` 가 끝에서 복사한다 |
| rc627ta / ma / ca | 0.2.0 | `build\bin-agents\` | **`dist\ta`, `dist\ma`, `dist\ca`(와 cs)가 빌드 스크립트에 의해 덮였다** | `build_agents.cmd` 가 끝에서 복사한다 |

`WORK\server\` 와 `dist\pinned-0.8.0\` 은 그대로다(실기 검증자가 쓰는 것은 pinned-0.8.0 과 같은 파일). `dist\ra\rc627.ini.sample` 은 수정 허용 목록 밖이라 `recv_resume` 줄을 넣지 않았다(스위치는 기본 켬이고 ini 가 없어도 동작).

## 2. GS 영역 `security` (`src\gs\h_security.cpp`, `wire_security.h`, `hook_table_security.h`)

모든 처리기는 thiscall(ecx = 연결, 패킷) `ret 4` 이고 파일 전체에서 참조가 1곳(클라이언트 주 그룹 등록의 `push 처리기`)임을 원본 바이트로 확인했다(`tests\gs_tests_security.cpp` `security_exe_bytes`). 권한 비트는 580 `PqCheatCode` 처리기가 쓰는 검사를 그대로 옮겼다: `0x0058E2C6 movsx ecx, word [eax+0A64h] / and ecx,20h` (`정적 확인`).

| 행 | 지점 (원본 바이트) | 바꾼 것 | 627 정상 흐름이 쓰는가 | 근거 |
| --- | --- | --- | --- | --- |
| G10 | `0x0055B21F` `74 07 C6 05 4C BD 96 00 01` (PqQuestDead 처리기 `0x0055B1F0`) | 마지막 바이트 `01` → `00`: 플래그를 켜지 않음. 응답 PrQuestDead 는 그대로 | 쓰지 않음(`send-sites.csv` 에 PqQuestDead 송신 지점 없음) | `정적 확인`: `0x96BD4C` 는 파일에 2번만 나온다(이 쓰기와 `0x005527B5` 읽기 → `push 2625A00h`). 스위치 `quest_dead_flag` |
| G11 | `0x00599FD0` PqUserKick | 디투어: GM 비트 없으면 요청을 `0x00401CE0` 으로 해제하고 반환(응답 없음), 있으면 원래 처리기 | 쓰지 않음: 송신 지점 CL627 `0x00BDDCF7` 은 `ScCheat`(치트 콘솔) | `정적 확인`. 스위치 `gm_gate` |
| G12 | `0x005B3140` PcCheatUnlock, `0x005B31C0` PcCheatRelease, `0x005B3240` PcCheatReleaseUnlockwithCP, `0x005B3320` PcCheatChangeLockedDuration, `0x005B33C0` PcCheatSendEmail | 같음 | 쓰지 않음: 생성 함수 CL627 `0x00BF3217`·`0x00BF31E3`·`0x00BF324B`·`0x00A84207`·(직접) 의 호출자가 전부 치트 명령 해석기 `0x00BE3F6D`(cl-d xrefs: `0x00BEE223`, `0x00BEE25B`, `0x00BEE36A`, `0x00BEE3A2`, `0x00BEE482`) | `정적 확인`(IDA 읽기 전용 `cl-d`). `gm_gate` |
| G13 | `0x005A7F60` PcMakeGeQuestNpcDialog | 같음 | 쓰지 않음: 생성·송신이 `0x00BE3F6D`(ScCheat) 안 `0x00BE7DF7` 하나 | `정적 확인`(`send-sites.csv`). `gm_gate` |
| G14 | `0x005992E0` PqServerRelay | **패치 없음** | **쓴다**: CL627 `0x00D164F3`(P2pNetwork) ← 호출자 `0x00D1092E`, `0x00D134BB`, `0x00D14184`, `0x00D15879`, `0x00D15C7E` | `정적 확인`. 보낸 사람 nid 는 서버가 세션 값으로 채운다(`v4[667]`). 크기·대상 제한은 넣지 않았다 |
| G15 | `0x005B1980` PcDealPwdChange | 디투어: 패킷 `+20` ≠ 세션 캐릭터(`연결 +0xAA4`, getter `0x00550CF0`)면 해제하고 반환. 캐릭터가 0 이어도 거부 | **쓴다**: CL627 `0x007B623F`(GeDealPwdDlg), `+20` = `sub_4A4B4C(dword_118E8D8 + 12)` | 서버 쪽 `정적 확인`. 클라이언트가 넣는 값이 "자기 캐릭터 ID"라는 것은 `추론`(같은 창이 만드는 다른 패킷들(PcDealPwdCreate 등)도 `+20` 에 같은 getter 값을 넣고 서버가 그 값을 `@CharacterID` 로 쓴다). 스위치 `deal_pwd_owner` |
| G16 | 중계 4종 | 패치 없음 | 쓴다(patch-list) | — |
| G17 | `0x0059B190` PqStorageAccess (`0x0059B204` `74 12 68 68 31 00 00 68 A8 AD 8E 00 8B 4D 84 E8 …`), `0x0059B400` PqChangeStoragePwd (`0x0059B486`, 줄 0x317B), `0x005E5300` PqGetAuditReport (`0x005E532F`, 줄 0xA4) | 디투어: 처리기와 같은 조건(사용자 정보 `*(연결+0xAE0)` 가 null / 키 `^0xA194DC68 ≠ 0x0DA35B98`)이면 DLL 이 같은 파일·줄(`0x008EADA8` 12648·12667, `0x008F4B08` 164)로 `0x005A8960` 을 부르고 요청을 해제한 뒤 반환 — 580 본문은 실행되지 않음 | 창고 2종은 쓴다(조건은 비정상 상태에서만 성립). 감사 보고는 쓰지 않음(F03) | `정적 확인`. PqUseClassRacePointItem `0x005AEDA0` 은 강제 로그아웃 4곳(15774·15775·15776·15781) 뒤가 모두 `jmp 0x005AF32A`(함수 끝)이라 **패치 불필요**(patch-list 의 "계속 진행 여부 미확인"을 바이트로 닫음). 스위치 `logout_return` |
| I12 | `0x0058E2A0` PqCheatCode (디투어 8바이트 `55 8B EC B8 50 4D 00 00`, 트램펄린은 `call __chkstk` `0x0058E2A8` 로 이어짐) | GM 이고 명령(`+20` u16) = 0x20 이면 해제하고 반환. 나머지는 원래 처리기(비 GM 은 원래 처리기가 버림) | 쓰지 않음(치트 콘솔) | `정적 확인`. **정정**: 명령 0x20 은 "임의 SQL"이 아니라 고정 문장 3개(`update CharacterState set {Acquire,Improve,LegendAcquire}Point = … + %d where CharacterID = %d`, 값 ≤ 100)를 `sp_executesql` 로 보내는 명령이다(덤프 의사코드 0x58E2A0 case 0x20, `0x005D9A50` 호출 3곳이 전부 이 분기). 스위치 `cheat_sql` |
| G01 | `0x00574C13` `83 FA 0A` | `83 FA 14` (보유 상한 20) | — | `정적 확인`. patch-list 는 필수인데 소스에 없던 행이다. 스위치 `bingo_limit` |
| G07·G08 (GS) | OcParamMovCar 읽기 `0x004563E0` 의 `0x0045652A`(7바이트), OcParamCar 읽기 `0x00456BB0` 의 `0x00456C9B`·`0x00456CB9`(각 6바이트) | 함수 중간 디투어 3개: 슬롯 인덱스 ≥ 42 → 함수 출구 `0x004565B6`, 전개 인덱스 ≥ 126 → 루프 다음 `0x00456CD7` | 정상 클라이언트로는 도달 불가(patch-list) | `정적 확인`: 두 함수는 TrafficAgent `0x004159A0`·`0x00416170` 과 명령 단위로 같다(capstone 비교, 170 / 300 명령). 스위치 `decode_guard` |

판정 규칙은 D6 권고안이다(사용자 미정). 무력화가 아니라 GM 비트 분기로 넣었으므로 운영 계정(AccountState 에 0x20)은 580 과 같이 쓴다.

동작이 달라지는 점(의도): GM 비트 없는 계정이 치트 콘솔 명령 7종을 보내면 응답이 없다(580 은 PrUserKick 등으로 응답). GM 이 명령 0x20 을 보내면 PrCheatCode 응답이 없다.

## 3. DestinationItem 수신 쪽과 수신 루프

### 3.1 수신 루프가 같은 코드라는 확인

GS `0x00761AE0`, TA `0x00615F40`, MA `0x00619150`, CA `0x005A0610`, RA `0x00694930`, AA `0x005DA200`: 길이 0x7EC, 명령 512개가 같은 오프셋에 같은 니모닉으로 있고 5자리 미만 피연산자(프레임 오프셋 `[ebp-4]`·`[ebp-0x184]`, `+0x8DC` 등)가 전부 같다 — 다른 것은 호출 대상뿐(`정적 확인`, capstone 으로 전 구간 비교). 그래서 GS 의 `recv` 패치(`src\gs\wire_recv.h`)를 그대로 옮겼다.

| 모듈 | 수신 루프(디투어) | mismatch 꼬리 (+0x642, 앞 6바이트 → `jmp stub / nop`) | 재수신 지점 (+0x7C3) | 해제 함수 | delete[] 썽크 | 클라이언트 연결 vtable |
| --- | --- | --- | --- | --- | --- | --- |
| TA | `0x00615F40` | `0x00616582` | `0x00616703` | `0x00401290` | `0x004C8F22` | `0x00696DA4` |
| MA | `0x00619150` | `0x00619792` | `0x00619913` | `0x00401130` | `0x004CFF32` | `0x006E80BC` |
| CA | `0x005A0610` | `0x005A0C52` | `0x005A0DD3` | `0x00401230` | `0x0045756C` | `0x0066715C` |
| RA | `0x00694930` | `0x00694F72` | `0x006950F3` | `0x004010A0` | `0x0054BE5C` | `0x007908A4` |
| AA | `0x005DA200` | `0x005DA842` | `0x005DA9C3` | `0x00401130` | `0x004901D4` | `0x0069D81C` |

- 게임 클라이언트 연결(첫 dword = 그 모듈의 `ClientTcpCommunicator` vtable)만 "패킷 해제 → 큰 본문 버퍼 해제 → 다음 헤더 수신 무장"으로 간다. Center 링크 등은 580 동작 그대로(수신 정지)이고 로그에 `on a server link` 한 줄이 남는다.
- AA 의 클라이언트 vtable 은 RTTI 이름 `.?AUClientTcpCommunicator@@` 에서 역으로 찾았다(`정적 확인`, `tests\gs_tests_aa_agent.cpp` 가 고정).
- 스위치 `recv_resume`(각 DLL, 기본 켬).

### 3.2 DestinationItem 읽기 (+u16)

| 모듈 | 읽기 함수(디투어, thiscall(객체, 아카이브) `ret 4`) | vtable 칸 1(유일한 참조) |
| --- | --- | --- |
| GS | `0x007758B0` | `0x00910028` |
| TA | `0x005F6F50` | `0x006A7EF8` |
| MA | `0x005FA510` | `0x006F5B58` |
| CA | `0x00580F60` | `0x006727D8` |
| RA | `0x00675040` | `0x007AD9A8` |
| AA | `0x005BAD40` | `0x006AE6C8` (쓰기 `0x005BAEC0`, 칸 2 `0x006AE6CC` 도 이번에 추가) |

580 읽기를 실행한 뒤, (a) 지금 스레드가 **클라이언트 연결의 수신 루프 안**이고 (b) 객체의 vtable 이 DestinationItem 자신이며 (c) 스트림에 2바이트 이상 남아 있으면(스트림 자신의 "읽을 수 있나" vtable +24, GS `0x00744040` — 같은 바이트가 네 에이전트에도 있음, `정적 확인`) u16 하나를 읽어 버린다. 580 객체에는 넣을 멤버가 없다. 값은 쓰기 쪽이 항상 0 을 보내므로 재전달 때 잃는 정보는 클라이언트가 채운 값뿐이다(클라이언트가 채우는지는 `미확인`, patch-list D03 "사용처 미발견").

- GS 스위치 `destination_item_read`, 에이전트는 기존 `destination` 스위치가 읽기·쓰기를 같이 켠다.
- 실제로 627 클라이언트가 채팅·중계 객체 슬롯에 DestinationItem 을 싣는지는 여전히 `미확인`이다. 싣지 않으면 이 패치는 발동하지 않는다. 다른 형식 차이로 mismatch 가 나도 3.1 때문에 그 연결은 계속 받는다.

### 3.3 AA 의 구현 방식

`build.cmd` 가 `rc627aa.dll` 을 `src\aa\dllmain.cpp` 한 파일로 빌드하고 빌드 스크립트는 수정 허용 목록 밖이어서, 다른 에이전트가 쓰는 공용 코드 `src\ta\agent.cpp` 를 `dllmain.cpp` 끝에서 `#include` 했다. `build.cmd` 의 AA 줄에 `src\ta\agent.cpp` 를 넣으면 그 include 는 지울 수 있다(통합 담당 판단). 주소표는 `src\aa\hook_table_aa.h`, 원본 바이트 대조는 `tests\gs_tests_aa_agent.cpp`(AA 는 `check_hooks_agents.py` 대상이 아니다).

## 4. 시험이 실제로 한 것 (`단위 확인`)

- `gs_tests`(`tests\gs_tests_security.cpp`): 규칙(GM 비트 조합, 소유 검사, 명령 0x20, 사용자 정보 null·감사 키), 처리기 12개의 프롤로그·`ret 4`·단일 참조, 플래그 `0x96BD4C` 참조 2곳, 강제 로그아웃 3곳의 `push 줄 / push 파일 / call 0x5A8960`, PqUseClassRacePointItem 의 `jmp 함수 끝` 4곳, DestinationItem 읽기 꼬리.
- `gs_image_test`(`tests\gs_image_security.inc`): 원본 GameServer 이미지에 DLL 을 적용하고 **실제 처리기 주소**를 호출 — 비 GM 은 요청이 서버의 `0x00401CE0` 으로 정확히 1번 해제되고 본문 미도달, GM 은 본문 도달(본문은 "0x777 반환"으로 바꿔 둠). 강제 로그아웃 자리는 기록기로 바꿔 줄·파일·연결을 확인. 실제 OcParam 판독기 2개를 정상·조작 입력으로 실행. DestinationItem 읽기를 수신 루프 안(클라이언트 / 서버 링크)·송신 루프 안·루프 밖에서 실행.
- 에이전트 이미지 시험(`tests\agent_image_test.cpp`, `tests\ra_image_test.cpp`): 수신 루프 디투어를 거쳐 읽기 훅 실행(클라이언트 2바이트 소비 / 그 밖 0), mismatch 꼬리를 가짜 프레임으로 실행(클라이언트: 패킷 1회 해제·큰 버퍼 해제·재수신 지점 도달, 다른 연결: 원래 꼬리).
- 시험이 **못 하는 것**: 실제 연결에서의 재수신(다음 프레임이 정상 디코드되는지), 실제 DB 를 거치는 처리기 본문, 실제 627 클라이언트 UI 가 보내는 값.

## 5. 실기에서 볼 지점

1. **기동**: `log\rc627_gs.log` `rc627gs ready: 119 patches applied`, TA 14, MA 11, CA 10, RA 26, AA 16. `expect FAIL` / 종료 코드 0x627 이 없어야 한다.
2. **회귀 없음(가장 중요)**: 거래 비밀번호 변경(GeDealPwdDlg)이 평소처럼 `stDealPWChangeOK` 로 끝나는지. `security: PcDealPwdChange … dropped` 가 정상 사용에서 찍히면 G15 의 `추론`(클라이언트가 `+20` 에 자기 캐릭터 ID 를 넣는다)이 틀린 것이다 → 스위치 `deal_pwd_owner=0` 으로 분리해 확인.
3. 창고 열기·창고 비밀번호 변경(이미 실기 통과한 기능)이 그대로인지, 빙고 카드 11장째 사용이 되는지(G01).
4. **GM 분기**: AccountState 에 0x20 이 없는 계정으로 치트 콘솔에서 kick 계열 명령을 보내면 `security: PqUserKick #1 dropped` 만 남고 연결이 유지되는지, 0x20 이 있는 계정은 580 과 같이 동작하는지. 클라이언트가 응답을 기다리며 멈추지 않는지(`미확인`).
5. **수신 재개(에이전트)**: 에이전트 로그에 `recv: … length mismatch … from a client: packet dropped, connection keeps receiving` 가 찍힌 뒤 같은 연결의 다음 요청(채팅 한 줄 등)이 처리되는지. 찍히지 않는 것이 정상이며, 찍히면 그 opcode 가 아직 남은 형식 차이다(로그의 opcode·길이를 기록).
6. `destination: item … received from a client, trailing u16 read`(에이전트) / `quest: DestinationItem … received from a client`(GS)가 찍히는 상황이 있는지 — 찍히면 그 패킷이 버려지지 않고 처리됐는지.
7. P2P 중계(PqServerRelay, G14)는 건드리지 않았다 — 2클라 주행·레이스가 이전과 같아야 한다.

## 6. 남은 것

| 행 | 상태 | 이유 |
| --- | --- | --- |
| E18 RA 방 오브젝트 | 미구현(지시로 제외) | Rm 객체 블롭 머리(클래스 선택 CL627 `0x00458ACE`)·값 의미·메시지 ID 표 `미확인`. 틀린 블롭은 클라이언트 연결을 끊는다(`src\ra\NOTES.md` 3.6·7절). 패킷 클래스 등록과 송신 함수만 있다 |
| E19 미션 신규 송신(McEatItemPoint·McTeamPoint·McUpdateTime) | 미구현 | GS 소스에 클래스·송신이 없다. 미션 점수 규칙 설계가 먼저다. 이번 작업 범위(보안·수신)에서 다루지 않았다 |
| E21 RUN 폭주 | 미구현 | C05·C07 값이 0 고정. 폭주 채널 정의가 없고 TA 쪽 할 일은 명세에 없다 |
| B15 / H05 / H03 | 부분 | AA 장착 구조 676→772, AA `0x0042FB60`·RA `0x004B73F0` 생성 루프 48칸, GS 42칸 함수군 전수 |
| I08 GS·AA | 미적용(선택) | patch-list "지금 근거로는 불필요" |
| G15 의 나머지 | 미구현 | 서버는 여전히 "현재 비밀번호 확인"을 강제하지 않는다(확인 요청과 변경 요청 사이 상태가 없다). patch-list 요구는 소유 검사뿐 |
| G14 | 패치 없음 | 정상 흐름이 쓴다. 크기·대상 제한을 넣을지는 결정 사항 |
| PqGetAuditReport | G17 만 | 키(`0xAC3787F0`)를 아는 클라이언트는 여전히 감사 보고를 요청할 수 있다. GM 비트를 함께 요구할지는 결정 사항(D6) |
| `dist\gs`, `dist\aa` 갱신, `dist\ra\rc627.ini.sample` 의 `recv_resume` 줄 | 안 함 | 통합 담당 몫 / 허용 목록 밖 |

## 7. 파일

```
native627\src\gs\h_security.cpp, wire_security.h, hook_table_security.h     새 영역 security
native627\src\gs\h_quest.cpp, wire_quest.h, hook_table_quest.h               DestinationItem 읽기
native627\src\gs\dllmain.cpp                                                 영역 한 줄, 버전 0.9.0-security
native627\src\ta\agent.cpp, agent.h, agent_wire.h                            수신 문맥·재개·읽기(공용)
native627\src\ta\dllmain.cpp, ta.h, hook_table_ta.h   src\ma\…   src\ca\…    주소표·스위치 recv_resume
native627\src\ra\ctx.cpp, ra.h, wire.h, hook_table_ra.h, dllmain.cpp         RA 0.4.0
native627\src\aa\dllmain.cpp, hook_table_aa.h(새 파일)                        AA 0.5.0
native627\tests\gs_tests_security.cpp, gs_tests_aa_agent.cpp, gs_image_security.inc(새 파일)
native627\tests\gs_image_test.cpp, agent_image_test.cpp, ra_image_test.cpp, aa_image_test.cpp
native627\tools\check_hooks_agents.py, check_hooks_ra.py                      수신 루프·읽기 칸 관계 검사
native627\dist\gs\rc627.ini.sample, native627\README.md
specs-20261125\patch-list-status.csv, native-security-and-recv.md
```

IDA: `%LOCALAPPDATA%\ray-re\par\cl-d` 를 읽기 전용으로 열어 xref·의사코드만 읽고 저장 없이 닫았다. 이름·주석을 쓴 것은 없다.

> 2026-11-25 갱신: 위 표의 E19·E21 은 rc627gs 0.10.0-e19-e21 에서 `부분`(빌드·단위·이미지 시험, 실기 미검증)으로 바뀌었고 E18 은 재조사 결과만 추가됐다. 대조표 집계는 구현됨 95, 불필요 12, 부분 6(B15, H03, H05, I08, E19, E21), 미구현 1(E18). 상세: `specs-20261125\native-e19-e21-skills.md`.
