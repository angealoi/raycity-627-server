# 네이티브: 유나의 보너스 캡슐 — 레시피 보상(아이템 포함)

작성 2026-11-25, DLL 구현 담당. 대상 `native627\` (`rc627gs.dll`). 명세 `bonus-capsule-and-lucky-rain.md` 과제 1 + 2.5 의 DLL 권장 사항.
상태 표기: `정적 확인`(원본 EXE 바이트·의사코드에서 직접 읽음) / `단위`(단위·이미지 시험 통과) / `실기 확인` / `추론` / `미확인`.

## 0. 먼저: 확인된 것과 남은 것

- **실기 확인: 없음.** 서버·클라이언트를 띄우지 않았다. 캡슐이 열리는지, 아이템이 들어오는지는 전부 검증 담당 몫이다.
- 빌드·시험: `native627\build.cmd test` 통과 — 골든 2267, `gs_tests` 5253 검사 0 실패, `gs_image_test` 160 검사 0 실패(새 EXPECT 11곳이 원본 이미지에 맞음), `check_hooks` 28표 237곳 일치. 로그 `native627\build\build_bonus_items.log`. capstone 프롤로그 해독은 돌리지 않았다(새 디투어 없음, EXPECT 만 추가).
- `dist\` DLL 은 갱신하지 않았다. `WORK\server\`, LocalDB, `.sql` 파일은 건드리지 않았다.
- 동작 조건(SQL 담당 범위, 미설치면 아래처럼 된다):
  - 레시피 6615/6616 미설치 → 클라이언트가 요청을 보내지 않는다(명세 D1). 요청이 오더라도 DLL 은 `PrBonusCapsule{1}`, 점수 미차감.
  - `RAY_GiveItemCount` 미설치 → 레인 당첨은 지급되고, 아이템 당첨은 `PrBonusCapsule{1}`(점수 미차감).

## 1. 명세와 다르게 한 것 (2건)

| # | 명세 | 구현 | 이유 |
|---|---|---|---|
| A | 1.7-1 "기동 시 `GetTransformProcess` 를 6615/6616 으로 직접 불러 표를 만든다(권장)" | **서버가 메모리에 적재해 둔 레시피 맵을 첫 요청 때 읽는다**(DB 호출 없음) | DLL 의 ODBC 연결은 게임 DB(`GameDB00`)인데 `GetTransformProcess` 는 GameDefinition 에 있고, `db.h` 결과는 64칸(26행×3열에 모자람)이라 공용 파일(`wire_db.h`)과 새 SQL 계약이 필요했다. 메모리 맵은 서버가 캐시 12 를 만드는 바로 그 자료라 "출처 하나"라는 명세의 목적을 그대로 만족하고, 키(6615/6616)가 아니라 **종류 3 + 입력 = 캡슐**로 찾으므로 클라이언트의 검색(`0x48B9BF`)·580 추첨 처리기(`0x4842C0`)와 같은 기준이다 |
| B | (기존 구현) 04:00 에 "당일 획득 수"만 0, 보유 상한 50 | **04:00 에 점수도 0**, 보유 상한 삭제 | 창 규칙 ④ "캡슐 점수는 매일 새벽 4시에 초기화 됩니다"(사용자 화면 `user-shots\bonus-capsule-ui.png`). 하루 최대 10점 + 매일 초기화이므로 50 상한은 의미가 없다. 규칙 문구 해석이므로 `추론` |

## 2. 바뀐 파일

| 파일 | 변경 |
|---|---|
| `native627\src\codec\bonus_codec.h`, `.cpp` | 임의 레인 표(`bonus_rain`)·`bonus_open`·`kBonusHoldCap` 삭제. `bonus_roll_day` 가 점수도 0 으로. 추가: `bonus_check`(검사만), `bonus_take`(차감), `BonusReward`/`BonusRewardTable`, `bonus_table_add`(서버 적재기와 같은 u16 누적), `bonus_draw_index`(= GS `0x5F7B40`), `bonus_draw` |
| `native627\src\gs\wire_bonus.h` | 추가: 레시피 맵 판독 `bonus_recipe_find`(메모리 읽기만, Win32 없음), 처리 논리 `bonus_handle_request` 교체(레인/아이템 분기, 결과 2, 응답 1회 보장), `BonusOutcome` |
| `native627\src\gs\h_bonus.cpp` | `LiveEnv`: `table`(레시피 맵 → 캡슐별 표, 1회 읽고 보관, try/catch), `own_inventory`, `give`(`RAY_GiveItemCount`, 대기 3초), `reload`(`0x55E950`). 틱에서 04:00 넘김 처리(저장 + `PcUpdateBonusPoint` mode 2), 입장 때 날짜가 바뀌었으면 저장. 기동 검사에 EXPECT 13곳 추가 |
| `native627\src\gs\hook_table_bonus.h` | EXPECT 11곳 추가(레시피 맵 배치 10 + `0x55E950` 호출자 1). 패치·디투어 없음 |
| `native627\src\gs\h_time.cpp` | opcode 선택기를 **먼저** 설치하고, 성공했을 때만 시간 타이머(`0x566870` 디투어)를 설치. `g_sel_time/play/jewel` 는 선택기가 설치된 경우에만 참. `on_timer` 첫 줄에 `g_sel_time` 검사 |
| `native627\tests\gs_tests_bonus.cpp` | 전면 갱신(5절) |
| `native627\README.md` | 표의 bonus 행 1줄 |
| `specs-20261125\bonus-capsule-contract.md` | 새 파일: SQL 담당에게 알리는 조건(새 계약 없음, 3절) |

`dllmain.cpp`, `gs.h`, `db.*`, `build.cmd`, `rc627.ini.sample`, 다른 영역 파일은 건드리지 않았다. `hook_table_playalone.h` 는 읽기 전용으로 include(`kInventoryReload`).

## 3. 지점별 근거

### 3.1 요청 처리 흐름 (`bonus_handle_request`)

1. 상태 없음(캐릭터 미선택·미입장) → `{1}`.
2. `bonus_check`: 날짜 넘김 → cost 1↔19985 / 5↔19984 → 점수 ≥ cost. 아니면 `{1}`.
3. 표 = 캡슐의 레시피(3.2). 없으면 `{1}`.
4. 추첨 `r = rand_s() % 마지막 누적값`, 첫 `r < 누적[i]` (GS `0x5F7B40` 과 같은 규칙, `정적 확인`). 수량 0 행 → `{1}`.
5. 레인(ItemID 0): `[GS.money]` `0x533B80`(MoneyType 12, 기존 경로) 실패 → `{1}`. 성공 → 점수 차감·저장 → `PrBonusCapsule{0, inv, cell, 0, 레인}` → `PcUpdateBonusPoint`(mode 2).
6. 아이템: 요청 인벤토리 ≠ 연결 +0xAE4 → `{1}`. `RAY_GiveItemCount(character, inv, cell, item, count, @Result OUT)`: `@Result ≠ 0` → **`{2}`**, 무응답·시간 초과 → `{1}`(둘 다 점수 미차감). 성공 → 점수 차감·저장 → `0x55E950`(인벤토리 재조회 + `PcUpdateInventory`) → `PrBonusCapsule{0, inv, cell, item, count}` → `PcUpdateBonusPoint`(mode 2).
7. 모든 경로에서 응답 정확히 1번, 요청 패킷 해제 1번(`단위`).

### 3.2 레시피 맵 (읽기만, 호출·패치 없음) — 전부 `정적 확인`, 바이트는 `hook_table_bonus.h` + `bonus_exe_bytes`

| 사실 | 근거(580 GameServer.exe) |
|---|---|
| 아이템 매니저 객체 = 주소 `0x9649A8` | 추첨 처리기 `0x5F8074: B9 A8 49 96 00`(mov ecx) 직후 `0x5F8079: call 0x4842C0`; 직전 `0x5F8072: 6A 03`(종류 3) |
| 맵 헤더 = 매니저 +0x78, 첫 노드 = +0x80 | 검색 `0x4842D9: 8B 91 80 00 00 00`, `0x4842FD: 83 C2 78`; 적재기 `0x6C234A: 83 C1 78`(insert 직전) |
| 노드 +16 키, +20 레시피 | `0x484334: 83 C1 14`, `0x48442F add ecx,10h`(의사코드) |
| 레시피: +0 종류, +8 입력 `vector<{u32,u32}>`, +32 그룹 `vector<28B>` | `0x4843B2: 8B 42 08`, `0x4843C4: 8B 0C CA 3B 0C C6`; `0x5F8280: 8B 42 20`; 결과 벡터 원소 44B(`0x5F8085 mov ecx,2Ch`) |
| 그룹 28B: +0 행 `vector<{ItemID, 수량}>`, +12 누적 가중치 `vector<u16>`, +24 ProcessKind | `0x5F828F: 6B C9 1C`, `0x5F82A4: 83 C2 0C`(추첨 `0x5F7B40` 에 넘김), 적재기 `0x6C1ED0` 의사코드(`v67[28*k+24]`, `v53+12`) |
| ItemID 0 = 금액 | 추첨 처리기 의사코드: `if (v493 != 0) 보상목록 else 금액 += 수량` |
| 추첨 `0x5F7B40` = cdecl(random, sums*), `r % 마지막 u16`, 첫 `r < sum[i]`, 빈 표·합 0 → −1 | `0x5F7B88: 0F B7 4A FE … F7 F1`, `0x5F7BDB: 8B E5 5D C3` |
| 입력/출력 경계 ProcessKind 3 | `0x6C213A: 83 F8 03 7D` |

- 트리 순회는 STLport `_Rb_tree` 노드 배치(색 +0, 부모 +4, 왼쪽 +8, 오른쪽 +12)를 가정한다: 헤더 +8 = 첫 노드(`0x4842D9`)와 값 +16(`0x484334` −4)은 `정적 확인`, 헤더 +4 = 루트·자식 없음 = 널은 STLport 5.1 원본 구조 기준 `추론`. 잘못됐을 때를 대비해 노드 수 상한(100만)·헤더 재진입 검사·try/catch(/EHa)로 막았다(실패 시 `{1}` + 로그).
- 기동 뒤 맵이 바뀌지 않는다는 것(스레드 안전)은 `추론`(적재기 `0x6C1ED0` 외에 insert 호출자를 찾지 않았다).
- 서버 세션 RNG(`0x528A20`, 연결 +0xF98) 대신 `rand_s` 를 썼다(새 호출 대상을 늘리지 않으려고).

### 3.3 새로 부르는 서버 함수: `0x55E950` 하나 — `정적 확인`

- `thiscall(ecx = 연결, inventory** out, u32 인벤토리 idx) retn 8`. 피호출자: 프롤로그 `55 8B EC 83 EC 78 89 4D 88`, 끝 `0x55EB4F: 8B E5 5D C2 08 00`. 호출자(추첨 처리기 `0x5FABEB`): `mov ecx,[eax+14h] / push ecx`(인벤토리 idx) `/ lea edx,[out] / push edx / mov ecx,[연결] / call`, 뒤에 `add esp` 없음(`0x5FAC01: 89 85 …`). `*out` 은 참조 1 보유 → `reg::release`(PlayAlone 과 같은 처리).
- 현재 인벤토리 = 연결 +0xAE4: `0x58767C: 8B 91 E4 0A 00 00`.
- `[GS.money] 0x533B80` 은 기존 그대로.

### 3.4 창 규칙 점검

| 규칙 | 구현 | 상태 |
|---|---|---|
| ① 접속 20분마다 1점, 채널 변경 시 리셋 | 연결별 1200초(`h_play.h` 틱), 새 연결·세션 종료 시 구간 시작점 초기화. 변경 없음 | `단위`(상수) / 채널 변경 = 새 연결은 기존 로그 근거(명세 1.1), 실기 미확인 |
| ② 실버 1점, 골드 5점 | `bonus_check` / `bonus_take`. 지급 성공 후에만 차감 | `단위` |
| ③ 하루 최대 10점 | `earned_today < 10`. 써도 당일 한도는 돌아오지 않음 | `단위` |
| ④ 매일 04:00 초기화 | **변경**: 캡슐 날짜(현지 04:00 기준)가 바뀌면 점수·당일 획득 수 모두 0. 접속 중이면 다음 틱(≤1초)에 저장 + `PcUpdateBonusPoint{0, …, mode 2}`, 미접속이면 다음 입장 때 | `단위`(규칙 해석은 `추론`) |

### 3.5 시간 패킷 위험(명세 2.5) — `h_time.cpp`

- 전: 타이머 디투어를 먼저 걸고 `g_sel_time = time_change` 로 두어, 선택기 `call_replace` 가 실패해도 타이머는 살아 있었다(다만 `install_time` 이 false 를 돌려 기동은 0x627 로 끝난다).
- 후: 선택기 설치가 성공해야만 타이머 디투어를 설치하고, `on_timer` 도 `g_sel_time` 이 거짓이면 아무것도 보내지 않는다. 선택기 실패는 여전히 기동 중단(false 반환). 즉 "기동 중단" + "타이머 끔" 둘 다다.
- 시험: 이미지 시험(모든 패치가 원본 이미지에 적용됨)까지. 실패 경로 자체를 일으키는 시험은 없다(`미확인`).

## 4. 임의 규칙

| 항목 | 값 | 비고 |
|---|---|---|
| 보상 가중치 | DB(`RC627_TransformSteps` Weight), 명세 1.6 의 합 1000 | KR 원본 확률 모름. DLL 에는 표가 없다(시험 파일에만 명세 표를 고정) |
| 출력 그룹이 여럿일 때 | 첫 그룹만 사용(로그에 표시) | 580 추첨 처리기는 그룹마다 1개씩 뽑지만 `PrBonusCapsule` 은 보상 1개만 싣는다 |
| 레시피가 0개/2개 이상 | `{1}` | 클라이언트·580 처리기와 같은 "정확히 1개" |
| 수량 0 행 | `{1}`(오류) | |
| 요청 인벤토리 ≠ 현재 인벤토리(+0xAE4) | `{1}`, 지급 안 함 | 580 `PqBindItem`/`PqLotteryItem` 은 강제 로그아웃, 여기서는 오류 응답만 |
| DB 무응답·3초 초과 | `{1}`, 점수 미차감 | `{2}`(가방 가득)와 구분 |
| MoneyType 12, 적립 시점(1200초 뒤 첫 패킷) | 기존 그대로 | |
| 04:00 에 점수 0 | 1절 B | |

## 5. 단위 시험 (`tests\gs_tests_bonus.cpp`)

- `bonus_rules`: 10점 상한, 04:00 초기화, 검사/차감 분리, 어제 점수로 요청 → 거절.
- `bonus_draw`: `0x5F7B40` 규칙(경계, 가중치 0, 빈 표, 합 0, modulo), 명세 6616/6615 표의 가중치 합 1000·행 수 26/28, 한 주기에서 행마다 정확히 가중치만큼 뽑힘, 아이템/레인 경계(실버 509↔510, 골드 539↔540), 레인 범위가 창 문구(100~1,000,000 / 600~6,000,000) 안, u16 누적 넘침.
- `bonus_recipe_map`: 시험 메모리에 서버와 같은 배치의 트리(구조체 오프셋을 `static_assert` 로 고정)를 만들어 판독 — 실버/골드 찾기, 종류 다름·수량 2·입력 없음 제외, 2개 일치 거절, 그룹 2개, 그룹 없음·합 0·행/합 개수 불일치·헤더로 되돌아오는 트리.
- `bonus_request_paths`: 레인/아이템(순서: give → store → reload → reply → points), 골드 수량 6, 가방 가득 `{2}`, DB 무응답, 남의 인벤토리, 표 없음, 수량 0, 점수 부족, 어제 점수, 지급 거절, 상태 없음, 엉터리 요청 — 전부 응답 1회·해제 1회.
- `bonus_bodies`: 아이템 응답 본문 바이트 추가.
- `bonus_exe_bytes`: 3.2·3.3 의 바이트 전부.

## 6. 실기에서 볼 지점 (로그 `log\rc627_gs.log`)

1. 기동: `bonus_capsule` 초기화가 실패 없이 끝남(EXPECT 가 하나라도 다르면 서버가 0x627 로 끝난다).
2. 첫 캡슐 요청 때 한 번: `bonus: reward pool of capsule item 19985 = recipe 6616: 26 row(s) (16 item(s), 10 rain), weights add up to 1000` (골드: `recipe 6615: 28 row(s) (18 item(s), 10 rain)`). `no reward pool …` 이 찍히면 이유가 같이 나온다(레시피 미설치·2개 일치·`reading the server's recipe map faulted` = 배치 가정 오류).
3. 요청마다: `bonus: PqBonusCapsule{cost, inventory, cell, item} character N: result R, reward item I x C (given | rain, paid | not given): 이유`.
4. 아이템 당첨: `PcUpdateInventory` 가 `PrBonusCapsule` **앞에** 나가는지, 해당 칸에 수량대로 들어왔는지, 채팅 "[아이템]을 얻었습니다", `RAY_BonusCapsule.Points` 감소.
5. **`the request names inventory X, the racer's current inventory is Y`** 가 찍히면 명세 1.9-3 의 해석(요청 inventory = CarInventoryIDX = 연결 +0xAE4)이 틀린 것이다 → 아이템은 전부 `{1}` 이 된다. 가장 먼저 확인할 불확실점.
6. 가방 가득: 클라이언트는 빈 칸이 없으면 요청을 안 보내므로, 요청한 칸을 DB 에서 미리 채워 `{2}`(`stPrLotteryItemFull`)와 점수 유지를 본다.
7. 04:00 넘김: `bonus: capsule day YYYYMMDD began, character N: points reset`, 대화상자를 다시 열면 0점.
8. 점수를 DB 에 직접 넣어 시험할 때: `DayKey` = 오늘의 캡슐 날짜(04:00 전이면 어제 날짜), `EarnedToday ≥ Points`, `Points ≤ 10`. 날짜가 다르면 입장 때 0 이 된다.
9. 시간: 레인 시간대 밖에서 시간대가 바뀔 때 `0x40FE06EB` 만 나가고 `0x61B408AA` 가 없는지(명세 2.6-4, 이번 변경의 회귀 확인).

## 7. 못 한 것 · 알아 둘 것

- 실기 전부.
- `RAY_GiveItemCount` 가 3초 안에 답하지 못했는데 DB 에서는 끝까지 실행된 경우: 아이템은 들어가고 점수는 그대로다(클라이언트에는 오류 응답). 반대 방향(점수만 깎임)은 없다. 프로시저가 `BuyItem` 을 최대 6번 부르는 정도라 드물 것으로 본다(`추론`).
- 아이템이 `BuyItem` 으로 들어간 뒤 `0x55E950` 재조회가 실패해도(널 반환) 응답은 `{0}` 이다. 그때는 클라이언트 가방이 재접속 전까지 갱신되지 않는다.
- 5289(보석 조각 ×6)는 서버 정의의 MaxStackCnt 가 2 면 한 칸에 6개가 안 들어간다(명세 1.5) — SQL 쪽 정의 수정 또는 `RAY_GiveItemCount` 의 `@MaxStack` 처리에 달렸다. DLL 은 `@Result` 만 본다.
- 세션 RNG 미사용, 출력 그룹 첫 개만 사용(4절).
- `gs_image_test` 에 캡슐 처리기를 실제 서버 코드로 돌리는 경우는 없다(레시피 맵은 기동 때 DB 로 채워지고 등록기는 STLport 맵이 필요). 이미지 시험은 EXPECT 가 원본 바이트와 맞는 것까지다.
- 레시피 맵이 기동 뒤 불변이라는 가정, STLport 노드의 부모/자식 오프셋은 3.2 에 적은 대로 `추론`.
