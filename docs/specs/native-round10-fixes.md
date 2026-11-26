# native627 — round 10: 아이템 먹기 정의 키, 행 번호형 처리기의 본인 확인 (2026-11-25)

대상: `native627\` rc627gs.dll **0.13.0-round10** (`build\bin\rc627gs.dll`, SHA256 `55D436B77BEF6DA2…`, 패치 143 → 150). `dist\gs\rc627gs.dll`, `dist\pinned-*`, `WORK\server\` 는 건드리지 않았다. RA·AA·TA·MA·CA 소스 변경 없음.

표기: `정적 확인` = 원본 EXE 바이트(capstone)에서 직접 읽음, `단위 확인` = `build.cmd test`(원본 GameServer 이미지에 DLL 을 적용해 실제 주소를 호출하는 이미지 시험 포함), `DB 확인` = `RC627H231127` 읽기 전용 SELECT, `추론`, `미확인`.

**실기 상태: 이 문서의 어느 것도 실기를 돌리지 않았다.** 서버·클라이언트를 띄우지 않았고 LocalDB 에는 SELECT 만 했다(프로시저 미설치). 아래 "한다"는 코드가 그렇게 짜여 있고 시험이 통과한다는 뜻이다. 특히 2절의 차단은 **`install-ownership627.py` 를 설치하기 전에는 전혀 동작하지 않는다**(전부 통과).

`build.cmd test`: BUILD OK. gs_tests 80,536 검사 0 실패, gs_image_test 1,238 검사 0 실패, check_hooks 404 사이트 일치, pe-review 인터프리터로 디투어 프롤로그 88개 해독 통과.

## 0. 처리기별 상태

| 대상 | 상태 | 조건 |
| --- | --- | --- |
| 아이템 먹기 정의 조회 키 | 구현 | 없음 |
| PqSetMailState `0x589380` | **차단** | `RAY_RowOwner` 설치 필요 |
| PqGetAttachItem `0x5895A0` | **차단** | 같음 |
| PqSetGiftState `0x58DC60` | **차단** | 같음 |
| PqDelShortcut `0x59BD20` | **차단** | 같음 |
| PqDeleteBingoCard `0x576B00` | **차단** | 같음 |
| PqSetCarName `0x59BF60` | **로그만**(would-drop) | 같음 |
| 길드 3종(PqNominateGuildMember, PqQuitGuild 강퇴 분기, PaInvitingGuild) | 미구현 | 3절 |

## 1. 아이템 먹기 정의 조회 키 (영역 `eatitem`, 스위치 `mission_eat_item`)

문제(명세 `mission-full-flow.md` 4.2): `MissionEatItem.txt` 의 정의는 정의 미션 ID(6200 등)로 적는데 DLL 은 MqMakeMission `+20`(런타임 미션 객체 ID, 실기 로그의 56)로 찾았다 → 미션별 정의가 절대 맞지 않고 항상 기본 정의.

| 지점 | 원래 바이트 | 바꾼 내용 | 상태 |
| --- | --- | --- | --- |
| `0x00668C40` 미션 초기화, `thiscall(미션, 런타임 ID, 정의 레코드*)`, 끝 `0x668F59 ret 8`, 호출자 `0x66823D`·`0x6E0726` | `55 8B EC 81 EC 88 00 00 00` | 5바이트 jmp 디투어(9바이트 이동). 훅은 호출 동안 스레드 지역에 `*정의`(= 정의 미션 ID)를 두고 원본 실행, 끝나면(예외 포함) 복원 | 정적 확인, 단위 확인(실제 주소 호출: 인자 2개 전달·esp 균형) |
| `0x00668C63` | `8B 55 0C 8B 02 89 81 08 02 00 00` | 검사만: `미션 +520 = *정의` | 정적 확인 |
| `0x00668C71` | `8B 55 08 89 91 70 02 00 00` | 검사만: `미션 +624 = 런타임 ID` | 정적 확인 |
| `0x00668DF5` | `8B 55 F8 52 8D 45 F4 50` | 검사만: 정의의 목표 레코드마다 `call 0x6684A0` 직전 인자 | 정적 확인 |
| `0x0068BA80` 목표 기본 초기화(기존 디투어) | — | 종류 30 이고 미션 초기화 안이면 `목표 객체 → 정의 미션 ID` 표에 기록 | 호출 사슬 `0x668DFD → 0x6684A0 → 0x6688F1 call eax(슬롯 5 = 0x68D530) → 0x68D53E call 0x68BA80` 정적 확인(시험이 바이트로 고정) |
| `0x0068D580` 파라미터 객체 생성(기존 디투어) | — | `g_defs->find(표[목표], 목표 인덱스)`. 표에 없으면 예전처럼 런타임 ID(= 기본 정의) | 단위 확인(표·조회 규칙) |
| McEvent type 4 의 즉석 상태 생성(기존) | — | 미션 `+624` 대신 **`+520`** 으로 정의 조회 | 정적 확인(오프셋), 추론(경로 자체는 실기 미관찰) |

- 표: `wire_eatitem.h` `EatObjectiveMissions`(std::map, 기존 `g_lock` 아래). 목표 주소가 재사용되면 새 값으로 덮인다. 65,536개에 닿으면 비우고 로그(이후 그 전 목표는 기본 정의).
- 추가 목표(핸디캡, `0x6683AE`)는 초기화가 끝난 뒤에 만들어지고 종류 12 뿐이라 기록 대상이 아니다(정적 확인).
- 로그: `eat item: objective of kind 30 built (mode N) for mission definition 6200`, `eat item: mission 56 (definition 6200) objective 0: … (own|default definition)`. 기록이 없으면 `NOT noted, run-time id used`.
- 영향: `MissionEatItem.txt` 가 없는 지금은 동작 변화 없음(기본 정의). 파일을 두면 `mission 6200 0 …` 블록이 이제 적용된다.

## 2. 행 번호형 처리기의 본인 확인 (새 영역 `rowowner`, 스위치 `row_owner`, `row_owner_enforce`)

### 2.1 방식 결정

권장안(세션별 "본 IDX 집합")을 쓰지 않고 **요청 처리 전에 DB 에서 그 행의 소유자를 조회**한다.

- 이유: 집합 방식은 목록 응답·새 우편/선물 알림·재적재 경로를 하나라도 놓치면 정상 사용자가 막힌다(가장 나쁜 결과). 소유자 조회는 목록 프로시저가 읽는 바로 그 테이블·열을 읽으므로(아래 표) 클라이언트가 목록이나 알림으로 알게 된 행은 경로와 무관하게 항상 "자기 것"으로 나온다. 세션 상태가 없어 정리·동시성 문제도 없다.
- 수단: DLL 자체 ODBC 연결(영역 `db`, 작업 스레드 1개가 핸들을 소유, `db::call`)로 새 프로시저 `RAY_RowOwner` 호출. 대기 한도 800 ms.
- 대가: 프로시저 설치가 필요하고, 요청마다 조회 1회(이 요청들은 드물고 580 처리기도 어차피 동기 DB 호출을 한다).

### 2.2 규칙 (`wire_rowowner.h`)

| 조회 결과 | 동작 | 로그 |
| --- | --- | --- |
| 소유자 = 세션 캐릭터(`연결 +0xAA4`) | 580 처리기 실행 | 없음 |
| 그런 행 없음(`@Owner = 0`), 요청 IDX 0, 요청 null | 580 처리기 실행(프로시저가 원래대로 아무것도 안 바꿈) | 없음 |
| 소유자 = 다른 캐릭터 | 요청을 `0x401CE0` 으로 해제하고 반환, **응답 없음** | `security: PqSetMailState #n dropped (network id, character, row R of kind K belongs to character O)` (처음 5회와 1000회마다) |
| 같음, 로그 전용 관문 또는 `row_owner_enforce=0` | 580 처리기 실행 | `… would-drop (log only, handler run) …` |
| 조회 실패(DB 끊김, 800 ms 초과, 프로시저 미설치, RETURN≠0), IDX 가 31비트 초과 | **580 처리기 실행** | `security: <패킷> #n not checked, handler run (…)` (처음 3회와 1000회마다) + 안내 1줄 |

세션 캐릭터가 0(캐릭터 미선택)인데 소유자가 있는 행 → "남의 행"으로 처리. GM 비트는 예외가 아니다.

### 2.3 패치 지점 (전부 `thiscall(ecx = 연결, 패킷) ret 4`, 참조 1곳 = 등록의 `push 처리기`; 5바이트 jmp 디투어)

| 패킷 | 처리기 | 원래 바이트(이동되는 프롤로그) | 끝 | 요청의 행 번호 | `@Kind` → 소유자 열 | 모드 | 상태 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| PqSetMailState | `0x00589380` | `55 8B EC 81 EC 54 01 00 00` | `0x58959A ret 4` | `+20` u32 MailIDX | 1 → `RC627_Mail.CharacterID` | 차단 | 정적 확인, 단위 확인 |
| PqGetAttachItem | `0x005895A0` | `55 8B EC 81 EC 88 01 00 00` | `0x5898D2` | `+20` u32 MailIDX | 1 | 차단 | 같음 |
| PqSetGiftState | `0x0058DC60` | `55 8B EC 81 EC 18 01 00 00` | `0x58DE66` | `+20` u32 GiftIDX | 2 → `RC627_StockGift.CharacterID` | 차단 | 같음 |
| PqDelShortcut | `0x0059BD20` | `55 8B EC 83 EC 2C` | `0x59BDA6` | `+20` u32 ShortcutIDX | 3 → `RC_Shortcut.CharacterId` | 차단 | 같음 |
| PqDeleteBingoCard | `0x00576B00` | `55 8B EC 81 EC 14 01 00 00` | `0x576CB0` | `+20` u32 카드 IDX | 4 → `RC627_PlayerBingoCard.CharacterID`(없으면 `BingoCardList`) | 차단 | 같음 |
| PqSetCarName | `0x0059BF60` | `55 8B EC 81 EC D0 02 00 00` | `0x59C4C4` | `+24` u64 아이템 | 5 → `RC_GetInventoryItem.CharacterID`(키 `InventoryItemIDX`) | **로그만** | 정적 확인(처리기), 열 대응은 추론 |

근거(오탐 검토):

- 목록 프로시저가 모두 같은 열로 거른다(`DB 확인`): `GetMailList`·`GetGift`·`GetShortcut`·`GetBingoCardList` 는 `WHERE CharacterID = @CharacterID`. 따라서 정상 클라이언트가 가진 IDX 의 소유자는 항상 세션 캐릭터다. 새로 받은 우편·선물은 행이 INSERT 된 시점부터 조회에 나오므로 알림만 받고 목록을 다시 안 읽은 경우도 통과한다(집합 방식의 약점이 없다).
- 서버 자신의 호출은 영향 없음(`정적 확인`, 조사 문서): 우편 재적재 `0x5723C0` 의 반송용 `SetMailState`, CenterServer `retmail` 은 처리기를 거치지 않고 프로시저를 직접 부른다.
- 샤드: 조회는 세션 캐릭터의 게임 DB 로 간다(580 처리기의 프로시저가 도는 DB 와 같다). 다른 샤드의 행은 "없음" → 통과 → 원래 프로시저도 그 행을 못 찾는다.
- PqSetCarName 을 로그만으로 둔 이유: (1) `SetCarName` 은 `@CarInventoryItemIDX` 를 쓰지 않고 세션의 현재 차량 이름만 바꾼다(`DB 확인`: 본문) → 남의 행은 바뀌지 않는다. (2) 요청 `+24` 가 `RC_GetInventoryItem.InventoryItemIDX` 인지 `ItemIDX` 인지 실기로 본 적이 없다(표본 행은 두 값이 같다). 잘못 짚으면 정상 이름 변경이 막히므로 차단하지 않는다. 이 처리기의 실제 결함은 "아이템 없이도 이름이 바뀐다"(프로시저가 아이템을 확인·소모하지 않음)이며 SQL 쪽 일이다.
- 의도된 동작 차이: 남의 행을 지정한 요청은 무응답(580 은 `PrSetMailState` 등으로 응답). PqGetAttachItem 은 580 이면 빈 목록 응답.

### 2.4 필요한 DB 변경 — `WORK\install-ownership627.py` (작성만, **미설치**)

`GameDB00.dbo.RAY_RowOwner(@Kind tinyint, @RowIDX int, @Owner int OUTPUT)`, `RETURN 0`, 읽기 전용(테이블·열·행·기존 프로시저 변경 없음). 서버 로그인 `RC627GameLocal` 은 `db_owner`(`DB 확인`)라 권한 부여 불필요.

- 인자 없이 실행: 보고만(SELECT 만). 지금 결과: `not installed`.
- 설치: 서버 7종 정지 후 `python install-ownership627.py --apply --servers-stopped`(pyodbc 있는 인터프리터). 기존 정의가 있으면 `verify-20261125\pre-install-ownership\<시각>\` 에 백업, 생성 뒤 종류별로 실제 테이블 행 최대 200개와 프로시저 답을 대조(읽기만)하고 커밋.
- 프로시저 본문은 서버에서 한 번도 실행·파싱되지 않았다(설치 금지). 본문의 SELECT 다섯 개는 같은 조건으로 따로 실행해 봤다(`DB 확인`: 우편 66→12579, 선물 122→12585, 단축 11824→12579, 아이템 1273064→12579; 빙고 두 테이블은 0행).

## 3. 못 한 것 / 남긴 것

- **실기 전부**(4절).
- `RAY_RowOwner` 설치(지시: 설치 금지). 설치 전에는 2절 전체가 "통과 + not checked 로그".
- 이미지 시험은 DB 가 없는 프로세스라 "조회 실패 → 통과" 경로만 실제 주소로 돌렸다. 차단 경로(해제 1회, 처리기 미실행)는 단위 시험(`round10_row_owner_rule`)에서 가짜 조회로 확인했을 뿐 실제 DB 응답으로 본 적이 없다.
- 길드 3종(round 8 문서 3.2 마지막 행): 프로시저 본문·길드 표가 재설계 중이라 소유 열을 정할 수 없어 손대지 않았다.
- PqSetCarName 차단(위 이유), `SetCarName` 의 아이템 미확인·미소모(SQL).
- round 8 문서 3.3 의 `미확인` 항목(PqAcceptGift 의 GiftIDX 소유 등)은 범위 밖으로 그대로다.
- 조회 결과 캐시 없음: 같은 행에 대한 요청마다 DB 왕복 1회.

## 4. 실기에서 볼 것 (통과 기준)

기동: `log\rc627_gs.log` 에 `rc627gs ready: 150 patches applied`, `rowowner: 6 handlers ask RAY_RowOwner before they run (another character's row: dropped; PqSetCarName: log only)`, `switches:` 줄에 `row_owner`·`row_owner_enforce`. `expect FAIL`·종료 코드 0x627 없음.

1. **설치 전 회귀**(프로시저 없이 배치한 경우): 우편 읽기·삭제, 선물 목록 열기가 전과 같고 로그는 `security: PqSetMailState #1 not checked, handler run (… no answer from the database)` + `db: call failed (RAY_RowOwner)`. 응답 지연이 체감되지 않는지.
2. **정상 사용(가장 중요, 설치 후)**: 12585 로 우편 읽기(`PqSetMailState` 1)·삭제(0)·첨부 조회/수령, 선물 목록 열기(`PqSetGiftState` 2 자동 전송)·삭제, 단축키 지정 후 삭제, 빙고 카드 삭제, 차량 이름 변경. **`security: … dropped` 가 한 줄도 없어야 한다.** 접속 중에 다른 캐릭터가 보낸 새 우편·선물을 목록 재조회 없이 바로 읽기/확인했을 때도 없어야 한다. `would-drop` 이 PqSetCarName 에 찍히면 열 대응(2.3)이 틀린 것이다.
3. **차단**: 12579 연결로 `PqSetMailState{+20 = 12585 의 MailIDX, +24 = 0}` → `PrSetMailState` 없음, `RC627_Mail.MailState` 불변, 로그 `security: PqSetMailState #1 dropped (… row N of kind 1 belongs to character 12585)`. 같은 식으로 `PqSetGiftState{남의 GiftIDX, 0}`(상태 불변), `PqGetAttachItem{남의 MailIDX}`(응답 없음), `PqDelShortcut{남의 Id}`(행 유지), `PqDeleteBingoCard`.
4. 없는 IDX(예: 2,000,000,000) → 580 과 같은 응답(`PrSetMailState +25 = 0`), 로그 없음.
5. `row_owner_enforce=0` 으로 3 을 반복 → `would-drop (log only, handler run)` 이고 580 대로 처리.
6. **아이템 먹기**: 6200 미션 NPC 대화 → 로그 `eat item: objective of kind 30 built (mode N) for mission definition 6200`, 수락 시 `eat item: mission <런타임> (definition 6200) objective 0: … (default definition)`. `MissionEatItem.txt` 에 `mission 6200 0 target 120` 블록을 두면 `(own definition)`, target 120 이 클라이언트 표시와 맞는지. `NOT noted` 가 찍히면 목표가 미션 초기화 밖에서 만들어진 것이다(추가 조사 필요).

## 5. 바뀐 파일

```
native627\src\gs\hook_table_eatitem.h    kMissionInit (HOOK) + 검사 3곳
native627\src\gs\h_eatitem.cpp           hook_mission_init, 목표→정의 ID 표, 조회 키 변경, McEvent 즉석 상태는 미션 +520
native627\src\gs\wire_eatitem.h          EatObjectiveMissions, eat_def_mission
native627\src\gs\hook_table_rowowner.h   (새 파일) 처리기 6개
native627\src\gs\h_rowowner.cpp          (새 파일) 관문, RAY_RowOwner 호출, 로그
native627\src\gs\wire_rowowner.h         (새 파일) 규칙(판정·동작), row_handle
native627\src\gs\dllmain.cpp             버전 0.13.0-round10, 영역 rowowner
native627\tests\gs_tests_round10.cpp     (새 파일) 표·규칙, 원본 바이트(프롤로그, ret N, 단일 참조, 호출 사슬)
native627\tests\gs_image_round10.inc     (새 파일) 0x668C40 실제 주소 호출(인자 2, esp), 처리기 6개 통과 경로
native627\tests\gs_image_test.cpp        include + 호출 한 줄씩
native627\dist\gs\rc627.ini.sample, native627\README.md, native627\RESUME.md
install-ownership627.py                  (새 파일, 미설치) RAY_RowOwner
specs-20261125\native-round10-fixes.md   이 문서
```

부작용 기록: `build.cmd test` 가 끝에서 `dist\ta`·`dist\ma`·`dist\ca`·`dist\cs` 를 같은 소스로 다시 복사했다(빌드 스크립트의 기존 동작). `build\bin\rc627gs.dll` 이 0.13.0 으로 바뀌었다(0.12.0 은 `dist\pinned-0.12.0`). `install-ownership627.py` 를 보고 모드로 한 번 실행했다(카탈로그 SELECT 만). IDA 는 열지 않았다.
