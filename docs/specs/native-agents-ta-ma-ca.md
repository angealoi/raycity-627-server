# native627 6단계 잔여 — TrafficAgent·MessengerAgent·ChatAgent·CenterServer 네이티브 DLL (2026-11-25)

표기: `정적 확인` = 원본 EXE 바이트(capstone) 또는 덤프 의사코드에서 직접 읽음, `단위 확인` = 서버 프로세스 없이 실행한 시험(실제 EXE 코드를 실제 주소에 올린 이미지 시험 포함), `실기 확인` = 627 클라이언트로 봄, `추론`, `미확인`.

**실기 상태: 이 문서의 어떤 것도 실기를 돌리지 않았다.** 서버·클라이언트·Frida 를 띄우지 않았고 `WORK\server\` 는 읽기만 했다(원본 4종을 `backup-original\` 로 복사). 아래 "한다"는 말은 코드가 그렇게 짜여 있고 `build_agents.cmd test` 가 통과한다는 뜻이다. 패치본 EXE 4종이 실제로 기동하는지(임포트 추가 뒤 자체 검사·CS 의 imageName 검사 유무)부터 `미확인`이다.

## 1. 산출물과 해시

| 모듈 | 원본 sha256 (`backup-original\`, = `580server\` = `WORK\server\`) | 패치본 `native627\patched\` sha256 | 크기 원본 → 패치본 | DLL `native627\dist\<m>\` sha256 |
| --- | --- | --- | --- | --- |
| TrafficAgent | `f2ca41b23a8dc4e167484fe5c2b02dabbd0f253fd871e6f7d29f0f5d39e6dbd6` | `5e5cd6f6d654b8aed95835ea559b839d685874711bd13e73099d7d723dab487b` | 3037696 → 3038208 | `rc627ta.dll` `0f24ae6ee0fbcef376089a5b9fb321577fca72a35d73a215ef205018074a64f0` |
| MessengerAgent | `32438056f1dbc42c56e77ed9fe0fc03ea9e5fddcd462843c843dc068c6603a83` | `b329e8c080a2b712c3b9c28b79c1a5fdeddb542e48f9d2c58d79057cbcced2b7` | 3448832 → 3452928 | `rc627ma.dll` `66154978c3079c4e974b4d533c33e424df5817f7385578af3985a8165837350d` |
| ChatAgent | `0dcaffdb2b133d4ebd8618e9108976c7266257a9887a89e6652820c29f4a6f1b` | `9c5024e2e66a2bbdb351e1739c6d2e8ccae17211189755770dbeeb44ea57c601` | 2842624 → 2846720 | `rc627ca.dll` `8fb06c992a8c8d8d8a46ad04286093304eb090bacf73d14e48b1e59032efe4f9` |
| CenterServer (선택) | `108d5075342a2a14e2cf0a8a06a6a129de7b8611a5560110eb748ce948c69e4d` | `533956f1328629aac76bbdbd0f9ed049b0b13d03143d5c72430eeb8b58d34374` | 828928 → 829440 | `rc627cs.dll` `eccc2dab100c002d9511733d03daff6d93b5e09ed414cbaffb82542dacf986d2` |

- 패치본은 `tools\pe_add_import.py <원본> patched\<이름>.exe --dll rc627xx.dll --func rc627_anchor --expect-sha256 <원본 해시>` 로 만들고 `--verify` 를 통과시켰다(바뀐 것: 새 섹션 `.rc627`, 헤더 필드 CheckSum·DataDirectory[1]·NumberOfSections·SizeOfImage·SizeOfInitializedData). `patched\hashes.json` 에 4개 항목을 **추가**했다(기존 3개 항목은 그대로). `tools\make_patched.py` 는 건드리지 않았다(그 스크립트는 `WORK\server\` 의 GS·RA·AA 가 원본일 때만 동작).
- DLL 해시는 다시 빌드하면 바뀐다(PDB 경로·타임스탬프). 배치 때는 `dist\` 의 파일을 그대로 쓴다.
- DLL 은 로드 시 기대 바이트를 전부 검사하고 하나라도 다르면 0x627 로 종료한다. 기동 로그 `log\rc627_<m>.log` 의 마지막 줄: `rc627ta ready: 11 patches applied`, `rc627ma ready: 8 …`, `rc627ca ready: 7 …`, `rc627cs ready: 2 …`.

## 2. 패치 지점과 근거

공통: 네 EXE 는 RaceAgent 와 같은 프레임워크 빌드다. 직렬화 루프·DestinationItem 쓰기·NPC 원소 쓰기·OcParam 읽기는 RA 의 대응 함수와 **명령 단위로 같고 호출 대상만 다르다**(capstone 으로 나란히 디코드해 비교, `정적 확인`). 그래서 방식은 `rc627ra.dll` 과 같다.

### 2.1 클라이언트 연결 판별 (TA·MA·CA)

| 모듈 | 직렬화 루프(디투어, 프롤로그 `55 8B EC 81 EC DC 00 00 00` 9B, thiscall(연결), `ret`) | 루프 안 쓰기 호출 | `ClientTcpCommunicator` vtable(생성자 저장 지점, 칸 12 onPacket) |
| --- | --- | --- | --- |
| TA | `0x00616B00` (끝 `0x00616FC0`) | `0x00616C73` → `0x0040ED80` | `0x00696DA4` (`0x0046C4B4`, `0x0046C680`) |
| MA | `0x00619D10` (끝 `0x0061A1D0`) | `0x00619E83` → `0x004139B0` | `0x006E80BC` (`0x00474844`, `0x00474D30`) |
| CA | `0x005A11D0` (끝 `0x005A1690`) | `0x005A1343` → `0x0040ABC0` | `0x0066715C` (`0x0043D734`, `0x0043D9A0`) |

- 스레드별 "지금 직렬화 중인 연결"을 두고 그 연결의 첫 dword 가 위 vtable 일 때만 627 형식으로 쓴다. Center 링크·프레임 밖은 580 바이트 그대로. vtable 은 RTTI 이름 `.?AUClientTcpCommunicator@@` 에서 역으로 찾았다(`정적 확인`). 루프 주소는 `analysis-v2\_work\srv-common-net\xmod-out.csv` "send frame (wrap)" 과 일치.
- `단위 확인`: 이미지 시험에서 실제 루프 주소를 DLL 훅 → 트램펄린으로 통과시켜 클라이언트 연결 627 / 다른 클래스·vtable 없는 연결·프레임 밖 580 / 중첩 프레임 복원을 확인.

### 2.2 패킷·객체 변환

| 항목 | 모듈 | 지점 | 방식 | 넣는 값 | 근거 |
| --- | --- | --- | --- | --- | --- |
| C17 PcAddNpc 원소 | TA | 원소 쓰기 `0x004095A0`(cdecl(archive, entry), 유일한 호출자 PcAddNpc write `0x0040BA60` 의 `0x0040BAC4`) 안 `0x004096B7` `E8 F4 05 00 00`(`call 0x00409CB0`, 잡 목록 쓰기; 인자 (archive, entry+0x34)) | 호출 대상 교체, 원래 호출 앞 | `u8 0, u8 0, u16, u16` — 종류(entry+48) 1..13 이면 (1, 255), 아니면 (0, 0). GS C15·RA C16 과 같은 규칙 | 지점·형식 `정적 확인`(patch-list 가 "원소 write 위치 미확인"이라 한 주소를 찾음), 실제 580 쓰기 함수로 `단위 확인`. **도달 경로 없음**: 580 TA 는 PcAddNpc 를 등록만 하고 만들거나 보내는 코드가 없다(`TrafficAgent\overview.md` 5절) |
| D06 DestinationItem | TA | 쓰기 `0x005F70D0`(thiscall(object, archive) `ret 4`, 프롤로그 `55 8B EC 83 EC 5C` 6B), vtable `0x006A7EF4` 칸 2(유일한 참조) | 디투어, 원래 함수 뒤, 그 vtable 일 때만 | `u16 0`(의미 `미확인`) | 형식 `정적 확인`, 실제 쓰기 함수로 `단위 확인`. 송신 경로 `미확인`(patch-list "선택") |
| D06 | MA | `0x005FA690`, vtable `0x006F5B54` | 같음 | 같음 | 같음 |
| D06 | CA | `0x005810E0`, vtable `0x006727D4` | 같음 | 같음 | 같음 |

- patch-list C17 의 fill_value 는 "0×6" 이지만 GS·RA 네이티브가 쓰는 규칙(종류 1..13 = 1, 255)에 맞췄다. 클라이언트 판독기는 같은 클래스다.
- TA 가 실제로 클라이언트에 보내는 패킷(`PrLoginAgent`, `GopAICarMove`, `GopDelObject`)과 받는 5종은 580 = 627 이다(`followups\08`, `reconcile.csv`) — 변환 없음.

### 2.3 방어 (G07·G08, TA)

| 항목 | 지점 | 방식 | 근거 |
| --- | --- | --- | --- |
| G08 OcParamMovCar 읽기 `0x004159A0` | `0x00415AEA` `0F B6 55 FE 8B 45 C0`(7B, 슬롯 인덱스 `[ebp-2]` 를 쓰기 직전) | 함수 중간 디투어: 인덱스 ≥ 42 면 함수 출구 `0x00415B76` 으로 | `정적 확인`(RA `0x004F1830` 과 명령 동일), 실제 판독기를 정상·조작 입력으로 실행해 `단위 확인` |
| G07 OcParamCar 읽기 `0x00416170` | `0x0041625B`, `0x00416279` 각 `8B 4D FC 8B 55 90`(6B) | 함수 중간 디투어: 전개 인덱스 `[ebp-4]` ≥ 126 이면 루프 다음 `0x00416297` 로 | 같음 |

- 상한 42 / 126 은 580 객체 메모리 크기다(슬롯 +76..+244, dword +200..+704). 627 클라이언트는 TA 에 이 객체를 보내지 않으므로(`followups\07`, `08`) 조작 클라이언트 대비용이다.

### 2.4 운영

| 항목 | 모듈 | 지점·원래 바이트 | 바꾼 것 | 근거 |
| --- | --- | --- | --- | --- |
| I04 SetSystemTime | TA | `0x0044822D`, `0x0044825A`(PrCenterHello 처리 `0x00448180` 실패·성공), `0x00448366`(PcCenterTimeSync `0x00448350`) 각 `FF 15 C0 00 69 00` | `58 31 C0 40 90 90`(pop eax / xor eax,eax / inc eax / nop×2: 인자 제거, 반환 1) | `정적 확인`. IAT 칸이 `kernel32!SetSystemTime` 임을 임포트 표로 확인, 그 칸을 부르는 `FF 15` 가 파일에 이 3곳뿐임을 검사기가 확인. 패치된 6바이트 실행(스택 균형·eax=1) `단위 확인` |
| I05 | MA | `0x0040244D`, `0x0040247A`, `0x00402586` 각 `FF 15 10 E0 6D 00` | 같음 | 같음 |
| I03 | CA | `0x00433B0D`, `0x00433B3A`, `0x00433C46` 각 `FF 15 40 20 66 00` | 같음 | 같음 |
| I10 PqCheatCode | MA | 처리기 `0x00486250`(프롤로그 `55 8B EC 81 EC C0 0A 00 00` 9B, thiscall(session, packet), 끝 `0x0048800B` `5E 8B E5 5D C2 04 00`), 유일한 참조 = 클라이언트 그룹 `0x00765920` 등록 `0x004747D7` | 디투어: 요청을 `0x00401130`(참조 해제, 처리기 자신의 끝 `0x00488006` 이 부르는 함수)으로 해제하고 반환. 580 본문은 실행되지 않고 PrCheatCode 응답도 없다. 스위치 없음 | `정적 확인`(결정 D6 권고 (b)). 실제 주소에서 실행해 참조 2→1→0·소멸 1회 `단위 확인` |
| I08 Win32FileHandle::Write int3 | TA | `0x004D60EB` `75 01 CC`, `0x004D6114` `74 01 CC` (함수 `0x004D60D0`) | `CC` → `90` | `정적 확인`(patch-list 파일 오프셋 TA 0xD54D9 = VA `0x004D60D9`). 실제 함수를 실패 조건으로 실행해 0 반환 `단위 확인` |
| I08 | MA | `0x004E172B`, `0x004E1754` (함수 `0x004E1710`) | 같음 | 같음 |
| I08 | CA | `0x00463E1B`, `0x00463E44` (함수 `0x00463E00`) | 같음 | 같음 |
| I08 | CS | `0x00466D4B`, `0x00466D74` (함수 `0x00466D30`) | 같음 | 같음 |

- I10: GM 명령(길드 경험치 등) 전부가 죽는다. RA I09 와 같은 처리.
- I08 은 patch-list 가 "지금 근거로는 불필요(선택)"로 둔 항목이다. RA(I07)와 같은 2바이트라 같이 넣었다. 쓰기 실패가 프로세스 종료 대신 "0바이트 씀" 반환이 된다.

### 2.5 CenterServer

patch-list 에서 CS 가 들어간 행은 I08 하나뿐이고 CS 는 `SetSystemTime` 을 임포트하지 않는다(`정적 확인`). **627 동작에 CS 수정은 필요 없다.** `rc627cs.dll` + `patched\CenterServer.exe` 는 I08 두 바이트만 고치는 선택 산출물이다 — 통합 때 CS 는 원본 그대로 두어도 된다(권장: 다른 여섯이 실기에서 안정된 뒤에 넣는다. CS 는 모든 모듈의 기동 선행 조건이라 실패 비용이 크다).

### 2.6 개발 스위치

각 EXE 옆 `rc627.ini` `[features]`(없으면 전부 켜짐 = 출하 상태): TA `npc`, `destination`, `file_write_trap`, `system_time`, `decode_guard`; MA·CA `destination`, `file_write_trap`, `system_time`; CS `file_write_trap`. MA 의 PqCheatCode 차단과 연결 판별 디투어에는 스위치가 없다.

## 3. GS·AA 의 SetSystemTime (보고만 — 소스는 다른 구현자 소유)

`src\gs\`, `src\aa\` 에는 아직 이 패치가 없다(grep 0건). RA 는 1차에서 2곳 제거됨. 아래는 원본 EXE 에서 직접 읽었다(`정적 확인`: 임포트 표의 그 IAT 칸이 `kernel32!SetSystemTime`, 그 칸을 부르는 `FF 15` 전수 검색 결과가 정확히 이 목록). 임포트 패치본에서도 VA 는 같다.

| 모듈 | 호출 VA | 파일 오프셋 | 기대 바이트 | 함수 |
| --- | --- | --- | --- | --- |
| GS (I01) | `0x0051FDEE` | `+0x11F1EE` | `FF 15 AC 20 8D 00` | PrCenterHello 처리 `0x0051FCD0` |
| GS (I01) | `0x0051FF46` | `+0x11F346` | `FF 15 AC 20 8D 00` | PcCenterTimeSync 처리 `0x0051FF30` |
| AA (I06) | `0x004023FD` | `+0x23FD` | `FF 15 10 B0 69 00` | PrCenterHello 처리 `0x00402350`(실패 분기) |
| AA (I06) | `0x0040242A` | `+0x242A` | `FF 15 10 B0 69 00` | 같은 함수(성공 분기) |
| AA (I06) | `0x00402536` | `+0x2536` | `FF 15 10 B0 69 00` | PcCenterTimeSync 처리 `0x00402520` |

권장 교체 바이트: `58 31 C0 40 90 90`(이 문서의 TA·MA·CA, RA 와 같음). 이 5곳이 들어가면 D8 의 16곳이 전부 닫힌다(RA 2 + TA·MA·CA 9 + GS 2 + AA 3).

## 4. 시험 (`native627\build_agents.cmd test`, 서버 프로세스 없음) — 전부 통과

1. `ta_tests.exe`(1424 검사): 코덱 규칙(NPC 6바이트, DestinationItem 꼬리, 잘린 입력 거부, 상한), 후킹 본체(`src\ta\agent_wire.h`)를 가짜 아카이브로 — 바이트 순서·클라이언트 여부·vtable 가드.
2. `agent_image_host.exe <ta|ma|ca|cs> <원본 EXE> <DLL>`(검사 59 / 32 / 29 / 7): 원본 EXE 의 모든 섹션을 제 주소에 올리고 빌드된 DLL 을 로드(DllMain 이 실제 바이트에 전부 적용, 실패 시 0x627). 그 뒤 실제 서버 코드를 훅을 거쳐 실행: 직렬화 루프(본문만 콜백으로 교체) 안에서 실제 DestinationItem 쓰기·(TA) 실제 PcAddNpc 원소 쓰기, 실제 Win32FileHandle::Write(정상 쓰기 5바이트 / 실패 0), 패치된 SetSystemTime 6바이트, (TA) 실제 OcParam 판독기 2종의 정상·조작 입력, (MA) PqCheatCode 처리기.
3. `tools\check_hooks_agents.py --require-decode`: TA 28곳(디투어 5) / MA 17(3) / CA 13(2) / CS 3(0). 표 ↔ 원본·패치본 EXE 바이트, 두 파일의 sha256 ↔ `hashes.json`, 패치본의 임포트(`rc627xx.dll!rc627_anchor` 추가, 기존 IAT 칸 불변), 호출 지점 ↔ 함수, vtable 칸·상수, 함수 범위, SetSystemTime 임포트 칸·전수, 디투어 프롤로그의 명령 경계·위치 독립.

시험이 **못 하는 것**: 패치본 EXE 의 실제 기동, 실제 연결·실제 패킷, CS 링크. 전부 실기 몫이다.

`build.cmd` 끝에 `call build_agents.cmd %1` 블록을 추가했다(출력은 `build\bin-agents\`, `build\obj-agents\` 로 분리). `src\codec\traffic_codec.*` 는 Win32 비의존이고 `/W4 /WX` 로 경고 0 — GS 와일드카드 빌드에 들어간다(GS 빌드는 다른 구현자가 작업 중이라 직접 돌리지 않았다, `미확인`).

## 5. 배치 절차 (통합 담당, 서버가 꺼져 있을 때)

모듈마다 두 파일. EXE 를 덮기 전에 `WORK\server\` 의 현재 EXE 가 원본 해시(1절)인지 확인한다. 원본 사본은 이미 `native627\backup-original\` 에 있다.

| 복사 원본 | 대상 |
| --- | --- |
| `native627\patched\TrafficAgent.exe` | `server\Agent\Traffic\TrafficAgent.exe` |
| `native627\dist\ta\rc627ta.dll` | `server\Agent\Traffic\rc627ta.dll` |
| `native627\patched\MessengerAgent.exe` | `server\Agent\Messenger\MessengerAgent.exe` |
| `native627\dist\ma\rc627ma.dll` | `server\Agent\Messenger\rc627ma.dll` |
| `native627\patched\ChatAgent.exe` | `server\Agent\Chat\ChatAgent.exe` |
| `native627\dist\ca\rc627ca.dll` | `server\Agent\Chat\rc627ca.dll` |
| (선택) `native627\patched\CenterServer.exe` | `server\CenterServer\CenterServer.exe` |
| (선택) `native627\dist\cs\rc627cs.dll` | `server\CenterServer\rc627cs.dll` |

- EXE 와 DLL 은 반드시 같이 넣는다(패치본 EXE 는 DLL 이 없으면 로더 단계에서 뜨지 않는다). 되돌리기 = `backup-original\` 의 EXE 를 다시 복사.
- `rc627.ini` 는 두지 않는다. Frida 원형과 겹치는 변환은 없다(이 세 에이전트에는 JS 어댑터가 없었다).
- 한 번에 하나씩 넣는 순서를 권한다: CA → MA → TA → (CS). CA·MA 는 로그인 직후부터 쓰이므로 회귀가 바로 보인다.

## 6. 실기에서 볼 지점

1. **기동**: 각 `server\...\log\rc627_<m>.log` 에 `ready: N patches applied`(TA 11, MA 8, CA 7, CS 2). `expect FAIL` 이나 프로세스 종료 코드 0x627 이면 EXE 가 다른 빌드다. 패치본이 CS hello 를 통과하고 포트(2181 traffic, 2182 chat, 2183 messenger)를 여는지 — 임포트 추가 뒤의 기동 자체가 처음이다.
2. **회귀 없음**: 627 클라이언트 2개로 로그인 → 필드 → 일반·귓속말·길드 채팅(CA·MA), 친구 목록(MA), 필드의 교통 차량 표시(TA `GopAICarMove`). 기존 실기 결과와 같아야 한다. 변환이 실제로 걸리면 로그에 `destination: item #…` / `npc: entry #…` 가 찍힌다 — **찍히지 않는 것이 예상**이다(도달 경로 미확인). 찍힌다면 그 패킷 뒤에 클라이언트 연결이 유지되는지 본다.
3. **시계**: 에이전트를 관리자 권한으로 띄우고 CS 머신 시각과 어긋나게 둔 뒤 기동·1시간(PcCenterTimeSync 주기) 경과 후 OS 시각이 바뀌지 않는지(보안 이벤트 4616 없음). GS·AA 는 3절이 들어가기 전까지 여전히 바꾼다.
4. **치트 차단**: 클라이언트에서 GM 명령(메신저 경로)을 보내면 MA 로그에 `cheat_block: PqCheatCode #1 ignored (type 51)` 만 남고 연결이 유지되는지. 클라이언트가 PrCheatCode 응답을 기다리며 멈추지 않는지(`미확인`).
5. **CS(넣었다면)**: 일곱 모듈 전부의 hello 가 평소대로 끝나는지.

## 7. 못 한 것·남은 것

- **실기 전부**(위 6절).
- **C17 의 발동 경로**: 580 TA 는 PcAddNpc 를 보내지 않는다. 변환은 "보내게 되면 맞는 형식"일 뿐이다.
- **D06 의 수신 쪽**: 627 클라이언트가 채팅 객체 슬롯(`PcChatMsg`, `PcChatMsgGlobal`, `PqChatMsgGlobal`, `PqTcpRelay`)에 DestinationItem 을 실어 보내면 580 읽기(CA `0x00580F60`, MA `0x005FA510`, TA `0x005F6F50`)가 끝 u16 을 읽지 않아 length mismatch → 그 연결 수신 정지(`followups\08`, 클라이언트가 실제로 싣는지 `미확인`). 고치려면 수신 문맥(클라이언트 연결의 디코드 구간) 판별이 먼저 필요한데 에이전트 쪽 수신 루프는 이번에 읽지 않았다. 쓰기 쪽만 넣었다.
- **E21 RUN 폭주의 TA 쪽**(patch-list `GS/TA`, 주소 미정): 명세(`features\12-night-run.md`)에 TA 가 할 일이 정의돼 있지 않다 — 폭주 중 교통 처리는 클라이언트 쪽(`0x00D03AC6`)으로 적혀 있다. 구현 없음.
- **기능 25 의 TA 데이터**(`aicarta.xml` 590 판, `GetRegionList` 의 `n1`·`d1` 행, `d1` 교통 데이터): EXE 가 아니라 데이터·SQL 이라 범위 밖. LocalDB 는 건드리지 않았다.
- **I11 UDP 수신 버퍼(CA)**: patch-list "비권장" — 하지 않음.
- **CA2·CA3, TA2·TA3**(`580server\` 의 다중 인스턴스): 같은 EXE 의 이름만 다른 사본이다(sha256 동일). 그 인스턴스를 쓰려면 패치본을 그 이름으로 복사하고 DLL 을 같이 둔다(임포트하는 DLL 이름은 같다). 시험하지 않음.
- IDA 는 쓰지 않았다(원본 EXE 바이트 + capstone, 덤프 의사코드 `pc.py MessengerAgent 0x486250` 로 충분했다). IDA DB 에 쓴 것 없음.

## 8. 파일

```
native627\src\ta\agent.h, agent.cpp, agent_wire.h   네 DLL 공용(연결 문맥, DestinationItem, 운영 패치, 아카이브 접근)
native627\src\ta\hook_table_ta.h, ta.h, dllmain.cpp, h_npc.cpp, h_guard.cpp
native627\src\ma\hook_table_ma.h, ma.h, dllmain.cpp, h_cheat.cpp
native627\src\ca\hook_table_ca.h, dllmain.cpp
native627\src\cs\hook_table_cs.h, dllmain.cpp
native627\src\codec\traffic_codec.h, traffic_codec.cpp   바이트 규칙(Win32 비의존)
native627\tests\ta_tests.cpp, agent_image_host.cpp, agent_image_test.cpp
native627\tools\check_hooks_agents.py
native627\build_agents.cmd          (build.cmd 끝에 호출 블록 추가)
native627\backup-original\Agent\{Traffic,Messenger,Chat}\, backup-original\CenterServer\   원본 사본
native627\patched\{TrafficAgent,MessengerAgent,ChatAgent,CenterServer}.exe, hashes.json(항목 4개 추가)
native627\dist\{ta,ma,ca,cs}\rc627{ta,ma,ca,cs}.dll
```
