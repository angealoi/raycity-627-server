# 네이티브 4단계 실기 결함 수정: 캐시 차 가격 · 강화 변경 클라 크래시 · 퀘스트 충전 아이템 검사

작성 2026-11-25. 대상 `native627\`(rc627gs.dll 소스)와 `ray-cash627.sql`. 근거 실기 보고: `verify-20261125\native-stage4-live.md`(F4, H1, E1).
상태 표기: `정적 확인`(원본 EXE 바이트·의사코드에서 직접 읽음) / `DB 확인`(LocalDB SELECT) / `단위`(build.cmd test) / `실기 확인` / `추론` / `미확인`.

## 0. 먼저: 확인된 것과 남은 것

- **실기 확인: 없음.** 서버·클라이언트·Frida 를 띄우지 않았다. 아래 수정은 어느 것도 "고쳐졌다"가 아니다. 원인 판정은 정적 확인 + DB 조회다.
- `build.cmd test` 통과(로그 `native627\build\build_stage4_fixes.log`): 골든 2267건 0 불일치, `gs_tests` 5272 검사 0 실패, `gs_image_test` 161 검사 0 실패, `check_hooks` 28표 241곳 일치. capstone 있는 인터프리터(pe-review venv)로 디투어 프롤로그 46곳 해독 통과.
- `dist\`, `WORK\server\`, LocalDB(쓰기)는 건드리지 않았다. 빌드 산출물은 `native627\build\bin\rc627gs.dll`(SHA256 CD26BB8C…E346)에만 있다. **dist 반영·배치는 하지 않았다.**
- SQL 은 dry-run(PARSEONLY·머리 대조)만 했다. 설치하지 않았다.

| 결함 | 판정 | 조치 |
| --- | --- | --- |
| 1a. 캐시 차 0 캐시 지급 | 서버 결함(580 이 캐시 차 가격을 **클라이언트 패킷**에서 읽음) + 하니스가 그 칸에 0 을 보냄 | EXE 9바이트 패치(DLL) |
| 1b. 새 차 장비 ItemID 쓰레기 | 인자 어긋남 **아님**. 하니스가 PqBuyCar 의 도색 칸(+44)을 채우지 않음 | 수정 없음(보고) |
| 1c. NW_BuyCashItem 금액 | 정상(가격을 상품 정의에서 읽음, 로그 −500 / −3600) | 수정 없음 |
| 2. 강화 변경 후 클라 크래시 | **(a) 하니스 탓.** 결과 창 객체는 클라이언트가 아이템을 "사용"할 때만 만들어진다 | 서버 수정 없음. 창 여는 법 3절 |
| 3. 퀘스트 충전 아이템 무검사 | 서버 결함 | 범주 1 / 값 13 검사 추가 |

## 1. 캐시 차 구매 (F4)

### 1.1 가격이 0 으로 간 이유 — 정적 확인

- `NW_BuyCashCar` 래퍼(생성자 0x61F4F0)를 채우는 곳은 게시자 칸 21 = `0x6150B0`. 인자 n 의 값 = 래퍼 `+0x70 + 0x28×n`, 래퍼는 `[ebp-0B48h]`.
- 인자 순서·타입·개수: `contracts-gs-params.csv` 271번(70개: IN 67, OUTPUT 3)과 `ray-cash627.sql` 선언이 **같다**(dry-run 의 "header matches the caller"도 같은 결과). 선언은 틀리지 않았다.
- 채우는 값(0x6150B0 의사코드와 디스어셈블):
  - 0 @CharacterID = 연결 `+0xAA4`, 1 @CharacterLevel, 2 @NWTID, 3 @NWSaleID, 4 @NWCashBalance = 0, 5 @StockID = 요청 `+0x18`
  - **6 @Price = 요청 `+0x1C`** — `0x61555C: mov eax,[ebp-0B4Ch] / mov ecx,[eax+1Ch] / mov [ebp-9E8h],ecx`. 요청 = 보류해 둔 PqBuyCar 객체. 즉 **클라이언트가 패킷에 적어 보낸 가격**이다(판독기 0x43F080: u16 `+20`, u32 `+24`, u32 `+28`, 이름 `+32`, u8 `+36`, u32 `+40`, u32 `+44`, u16 `+48`).
  - 7 @CarID = 차 상점 정의 `+12`, 8 @CarName = 요청 `+32`, 9 @CarLevel, 10 @CarExp, 11~34 부품·데칼 24개 = 차 상점 원소(184바이트)의 `+12+4k`, **35~37 @PaintID_0..2 = 요청 `+44`(같은 값 3번)**, 38~64 내구도, 65 @CarInventorySize = 요청 `+36`, 66 @CarFuelQuantity = 요청 `+40`.
- 같은 처리기의 게임머니 분기는 가격을 **상품 정의 `+0x50`** 에서 읽는다(`0x60ECEA: mov eax,[상품] / add eax,50h` → BuyCar 인자 1). 아이템 쪽 칸 18(0x613DD0)도 `@Price = 상품 정의[20]`(= `+0x50`)이다. 캐시 차 분기만 요청의 값을 쓴다 — KR 원본에서는 빌링 서버가 실제 금액을 처리하므로 드러나지 않던 것으로 보인다(추론).
- 하니스가 보낸 요청: `native-stage4-d1\cmd08.py` — `send(a, "PqBuyCar", [u16(20, 5267), u32(24, 5267), u32(28, 0), sstr(32, "cashcar1")])`. `+28` 에 0 을 명시했다. → @Price 0 → `RAY_SpendCash` 0 차감, `RAY_CashLog` 금액 0 (DB 확인: LogIDX 20).
- "상품표의 캐시 가격 열이 0" 가설: 해당 없음. 프로시저는 상품표를 보지 않고, 서버 메모리의 상품 정의 `+0x50` 은 이 경로에서 읽히지도 않았다. 참고로 `GameDefinition.RC_GetStockList`/`RC_GetStockReleaseList` 에는 5267·2991·25092 행이 없다(DB 확인) — 서버가 쓰는 상점 정의의 출처는 이 표가 아니다(어디인지는 이번에 보지 않음, 미확인). 5267 의 정의 가격이 4500 인지는 실기 보고서의 값이며 내가 확인한 것이 아니다(미확인).

### 1.2 수정 — EXE 패치 1곳(DLL 이 기동 때 적용)

`0x61555C` 9바이트: `8B 85 B4 F4 FF FF 8B 48 1C` → `8B 85 00 F4 FF FF 8B 48 50`
(`mov eax,[ebp-0B4Ch] / mov ecx,[eax+1Ch]` → `mov eax,[ebp-0C00h] / mov ecx,[eax+50h]`). 명령 길이 동일, 변위 2개만 바뀐다. 뒤따르는 저장 `mov [ebp-9E8h],ecx` 는 그대로.

- `[ebp-0C00h]` = 이 함수가 앞에서 찾은 상품 정의(차 상점 원소의 첫 포인터를 0x6D4680 로 옮겨 받은 참조). 래퍼를 만들기 전에 `0x615456: cmp dword [ebp-0C00h],0` 로 0 이 아님을 검사한다(정적 확인). 처리기의 게임머니 분기가 `+0x50` 을 읽는 객체와 같은 방식으로 얻은 객체다(같은 클래스라는 것은 두 함수의 같은 루프 구조에서 본 추론).
- 스위치 `cash_shop` 에 묶었다(구매 완료 자체가 그 스위치다). 기동 로그: `patch ok cash_car_price(request+0x1C -> product+0x50)`.
- 선물 경로(PqGiftCar → 0x6253A0)는 보지 않았다(원래 미구현).

### 1.3 장비 3행 ItemID 1153630216 — 인자 어긋남이 아니다

- DB 확인: `RC_CarInfo` 36410 의 `PaintID_0..2 = 1153630216`(0x44C30008), `FuelQuantity = 149.495651`, `CarInventorySize = 7`. 같은 계정의 게임머니 차 36407 은 PaintID 3,3,3 / 연료 10 / 크기 3.
- 세 값 모두 요청에서 그대로 오는 칸이다: 도색 = 요청 `+44`(3번 반복), 연료 = `+40`, 인벤토리 크기 = `+36`. 하니스는 `+20/+24/+28/+32` 만 썼고 나머지는 클라이언트가 만든 패킷 객체에 남아 있던 값이다. 장비 3행(칸 24~26)은 `BuyCar` 가 @PaintID_0..2 로 만드는 행이다.
- 게임머니 분기도 같은 세 칸을 요청에서 읽는다(0x60D820 의사코드: `+36`, `+40`, `+44`). 580 서버는 이 값들을 검사하지 않는다. 검사를 넣지 않았다(실제 클라이언트는 UI 에서 고른 값을 넣는다. 허용 범위의 원본 규칙을 모른다).
- **차 36410 의 행은 건드리지 않았다.** 남아 있는 것: `RC_CarInfo` 36410(PaintID 3개 쓰레기, 연료 149.49, 인벤토리 크기 7), 인벤토리 41342 의 장비 3행(InventoryItemIDX 1272987~89, ItemID 1153630216). 정의에 없는 ItemID 가 든 캐릭터는 선택 때 강제 로그아웃된 전례(G1 의 20752)가 있으므로 testuser(12579)의 다음 로그인에 영향을 줄 수 있다(추론). 정리 여부는 사용자 판단(테스트 계정 데이터).

### 1.4 NW_BuyCashItem

- 0x613DD0: 6 @Price = `상품 정의[20]`(`+0x50`), 5 @StockID = `상품 정의[6]`(`+0x18`). 클라이언트 값이 아니다(정적 확인).
- `RAY_CashLog`(DB 확인): LogIDX 17·19 = −500(상품 2991), 21 = −3600(상품 25092). 실기 보고서의 상품 가격·잔액 변화(500→0, 4500→900)와 맞는다.
- 함께 보인 것: NWTID 가 끝에 NUL 이 붙어 저장된다(`'RAY795547001005\x00'`). 580 서버가 nvarchar 인자를 종료 문자까지 묶는다(차 이름 `'cashcar1\x00'` 도 같다). `RAY_SpendCash` 의 INSERT 에서 NUL 을 빼도록 고쳤다(`REPLACE(... COLLATE Latin1_General_BIN2, NCHAR(0), N'')`; 같은 식을 SELECT 로 돌려 12→10바이트 확인).

## 2. 차량 강화 변경 후 클라이언트 크래시 (H1) — 판정 (a): 하니스

627 클라이언트(`par\cl-a\Raycity627KR.pe.i64`, 읽기 전용) 정적 확인:

- `0xEA3657` 은 `sub_EA364D(this, a2)` 안이다: `if (this[83]) …; if (a2) …; this[83] = a2`. `this` 가 NULL 이면 `read 0x14C` — 실기의 주소와 같다.
- PcGetCarUpgradeInfo 처리기 `0x5B196B`: 패킷 `+20` u8 notifyType, `+24` 차량 객체, `+28` 단계 정의. 먼저 차량 `+116` 의 강화 값 구조체를 현재 차 정보에 복사하고(notifyType 과 무관), notifyType 2 면 `unk_118BEE0` 창이 있을 때 메시지 상자, **notifyType 3 이면 L"Inventory" 창(`off_1084A04`)을 `sub_BCDF2E` 로 찾아 있으면 `sub_ACFDC1(창, 0)`**.
- `sub_ACFDC1(창, a2)`(0xACFDC1, thiscall retn 4):
  - `a2 != 0`: `new(0x250)` → 생성자 `0x78006E` → **`창+0x240` 에 저장**(`0xACFE01: add ecx,240h / call sub_E43F52`) → `sub_EA364D(창[+0x240], 창+0x1C)` → 표시 → `sub_782321(1)`(문구 `stCarUpgradeChangeText`, 현재 값 표시).
  - `a2 == 0`: 만들지 않고 바로 `sub_EA364D(창[+0x240], 창+0x1C)` — **NULL 검사 없음** → `sub_782321(0)`(문구 `stCarUpgradeChangeResultText`, 새 값과 이전 값 비교 색).
- `창+0x240` 에 쓰는 곳은 위 `a2 != 0` 분기뿐이고, 그 호출자는 아이템 사용 함수 `0x7F5525` 의 한 곳(`0x7F5E04`)이다: 아이템 정의 `+22 == 1` 이고 `+24 == 99`(변경권)일 때 `sub_ACFDC1(Inventory 창, 1)`.

따라서 정상 UI 흐름(변경권을 사용 → 확인 대화상자 → 확인 → PqCarUpgradeChange → notifyType 3)에서는 대화상자 객체가 이미 있고, 하니스처럼 **아이템 사용을 거치지 않고 PqCarUpgradeChange 만 보내면** 그 클라이언트 실행에서 대화상자가 한 번도 만들어지지 않아 NULL 을 읽는다. 크래시는 필드 값과 무관한 지점이고(차량·정의 객체를 읽는 앞부분은 통과), 서버 패킷의 배치를 고칠 근거는 없다. `h_upgrade.cpp`·`h_car.cpp` 는 **바꾸지 않았다.**

notifyType 2(되돌리기)는 Inventory 창의 `+0x240` 을 쓰지 않는다(메시지 상자만) — 같은 크래시는 나지 않는다(정적 확인).

미확인: 대화상자의 확인 버튼이 PqCarUpgradeChange 를 보내는 함수(읽지 않음), 결과 화면의 수치가 맞게 나오는지(화면).

### 실기 검증자가 쓸 방법

클라이언트 UI 스레드에서(다른 스레드에서 불러도 되는지는 미확인) 요청 전에 대화상자를 만든다. 둘 중 하나:

1. 자연스러운 길: 변경권(예: 20099, 정의 범주 1 / 값 99)을 인벤토리에서 **사용**(더블클릭에 해당하는 가상 함수 `0x7F5525(this=인벤토리 UI, 아이템)`; vtable 참조 2곳 `0x109D8F0`, `0x10CBBA0`). 확인 대화상자가 뜨고, 확인을 누르면 클라이언트가 PqCarUpgradeChange 를 보낸다.
2. 직접 호출:
   - `slot` = 스택의 4바이트. `thiscall 0x45710D(ecx=&slot, (wchar_t*)0x1084A04)` — L"Inventory" 로 클라이언트 문자열을 만든다.
   - `win = cdecl 0xBCDF2E(slot 값)` — 창 찾기(문자열은 이 함수가 해제한다). 0 이면 Inventory 창이 없는 스테이지다.
   - `thiscall 0xACFDC1(ecx=win, 1)` (retn 4) — 대화상자 생성 + 확인 화면.
   - 그 뒤에 PqCarUpgradeChange 송신(또는 대화상자의 확인). notifyType 3 이 오면 처리기가 `0xACFDC1(win, 0)` 으로 결과 화면을 띄운다.

통과 기준: notifyType 3 수신 후 클라이언트 예외 0, 결과 화면(`stCarUpgradeChangeResultText`)의 8개 수치가 DB `RC_Enchant` 의 새 값과 같음.

## 3. 덤

### 3.1 퀘스트 자동완료 충전 아이템 — 수정함

- 클라이언트 조건(0x7F5525 의사코드 1734~1873행, 정적 확인): 아이템 정의 `+22`(u16 범주) `== 1`(`switch(--범주)` 의 case 0) 이고 `+24 == 13` 이며 설정 `QuestAutoComplete` 가 참일 때만 PqQuestAutoCompletePointAdd 를 보낸다. 같은 case 의 `+24 == 99` 가 강화 변경권이다.
- 서버 정의의 같은 오프셋: 580 이 `+22`/`+24` 를 u16 으로 읽는다(0x56FB67 / 0x56FB76, `gs_tests_playalone.cpp` 가 바이트 고정). 실기에서 20099 가 (범주 1, 값 99)로 변경권으로 인식됐으므로 두 칸의 의미가 클라이언트와 같다는 것은 실기 확인된 셈이다(20099 한 건). DB 열로는 `GameDefinition.RC_GetItemList.type` 과 `unknow6` 이다(20099: type 1, unknow6 99 — DB 확인; 열↔오프셋 대응은 이 한 건으로 본 추론).
- 서버: `wire_questauto.h` 에 `qa_is_charge_item(범주, 값)` = (1, 13) 과 결과 `kQaNotChargeItem` 추가. 정의는 있으나 충전 아이템이 아니면 **삭제하지 않고** `PcQuestAutoCompletePoint{0, 현재 잔액}`. 로그: `… the item is not a charge item (category 1, value 13): kept (item N, category C, value V)`.
- 충전량: 클라이언트의 요청 쪽 코드에는 양이 없다(잔액은 서버가 PcQuestAutoCompletePoint 로 알려 줌). 아이템 정의의 어느 칸이 양인지 찾지 못했다(미확인) → 고정 5 유지(임의 규칙 그대로).
- **데이터 공백(DB 확인)**: `RC_GetItemList` 에 type 1 은 25개인데 unknow6 = 13 인 것이 **없다**(13·99 중 20099 의 99 뿐). 즉 지금 서버 아이템 정의에는 충전 아이템이 없어, 이 수정 뒤에는 어떤 아이템도 충전되지 않는다. 627 클라이언트 아이템 표에서 (범주 1, 값 13) 아이템 id 를 찾아 서버 정의(type 1, unknow6 13)에 넣는 일이 남는다 — 이번 범위 밖(정의 데이터).

### 3.2 `RAY_BonusCapsule` 을 DB 로 직접 고치면 무시되는 것 — 고치지 않음(보고)

실기 관찰 그대로다: 같은 프로세스가 이미 메모리에 값을 가진 캐릭터는 DB 를 다시 읽지 않는다. 서버 재기동 전의 DB 직접 수정이 반영되지 않는 것은 메모리 우선 설계의 결과이며 게임 동작의 결함으로 보지 않았다(판단). 시험에서 점수를 넣으려면 서버 기동 전에 넣거나 재기동한다. 담당 파일이 아니라 소스는 읽지 않았다.

## 4. 바뀐 파일

| 파일 | 변경 |
| --- | --- |
| `native627\src\gs\hook_table_cash.h` | 사이트 4개 추가: `kCashCarPriceRead`(0x61555C, 패치 대상), `kCashCarPriceStore`(0x615565), `kCashCarProductTest`(0x615456), `kBuyCarMoneyPrice`(0x60ECEA) |
| `native627\src\gs\wire_cash.h` | `kCashCarPricePatch[9]` |
| `native627\src\gs\h_cash.cpp` | `install_cash`: expect 3개 + `patch_bytes("cash_car_price…")`, 머리 주석 |
| `native627\src\gs\wire_questauto.h` | `kQaNotChargeItem`, `kQaChargeCategory/Value`, `qa_is_charge_item`, Env 에 `charge_item(item_id)`(known_item 다음에 호출) |
| `native627\src\gs\h_questauto.cpp` | 정의 `+24` 읽기, `charge_item`, 로그 문구, 머리 주석 |
| `native627\tests\gs_tests_cash.cpp` | `cash_exe_bytes` 에 패치 지점 검사(원본 바이트, 길이·변위, 래퍼 인자 6 위치, `+0x50` 근거) |
| `native627\tests\gs_tests_questauto.cpp` | FakeEnv `charge_item`, 충전 아이템이 아닌 경우·규칙 검사 |
| `native627\tests\gs_image_test.cpp` | cash 블록에 1검사: DLL 을 올린 이미지의 0x61555C 15바이트가 패치된 모양 |
| `native627\README.md` | cash·questauto·upgrade 행에 한 문장씩 |
| `ray-cash627.sql` | `RAY_SpendCash`: 로그의 NWTID 에서 NUL 제거. 머리 주석에 @Price 출처. 이전본 `verify-20261125\ray-cash627.sql.before-stage4-fixes` |

바꾸지 않은 것: `h_upgrade.cpp`, `h_car.cpp`, `install-ray-cash627.py`, `dllmain.cpp`(버전 문자열 포함), `dist\`.

## 5. 설치할 것

1. **DLL**: 새로 빌드한 `rc627gs.dll` 을 배치해야 1.2 와 3.1 이 들어간다(dist 갱신·배치는 지휘 세션/담당).
2. **SQL(선택)**: `python install-ray-cash627.py --apply --servers-stopped` — 바뀐 것은 `RAY_SpendCash` 의 NUL 제거뿐이다(나머지 프로시저는 본문 동일, 같은 스크립트가 ALTER 로 다시 넣는다). **F4 의 가격 수정에는 SQL 설치가 필요 없다.** 2026-11-25 dry-run: 8개 배치 PARSEONLY 통과, 프로시저 6개 머리 일치, 대상 객체 모두 present(will be altered), 전제 BuyItem 14 / BuyCar 65 인자 확인. 다른 묶음 설치가 끝나고 서버가 내려가 있을 때 한다.

## 6. 실기에서 다시 볼 지점

| # | 조건 | 통과 기준 |
| --- | --- | --- |
| 1 | 기동 | `rc627_gs.log` 에 `patch ok cash_car_price(request+0x1C -> product+0x50)`, 패치 수 +1, 실패 줄 0 |
| 2 | 캐시 차 구매, 요청 `+28` 에 0(이전 하니스 그대로) | `RAY_CashLog` 금액 = −(상품 정의 가격), 잔액 감소, PrBuyCar 0. 잔액이 가격보다 적으면 PrBuyCar 4, 차 없음, 바로 다음 구매 처리됨 |
| 3 | 같은 구매에서 요청의 `+36`(인벤토리 크기)·`+40`(연료 float)·`+44`(도색)·`+48`(레벨)을 실제 클라이언트가 보내는 값으로 채움(게임머니 차 구매 하니스가 쓰던 값) | 새 차의 `PaintID_0..2`, 장비 3행 ItemID, 연료, 인벤토리 크기가 채운 값과 같음 |
| 4 | 게임머니 차 구매(회귀) | 이전과 같음 |
| 5 | 강화 변경: 2절의 방법으로 대화상자를 만든 뒤 요청 | 클라이언트 예외 0, 결과 화면 수치 = DB |
| 6 | 퀘스트 충전에 임의 아이템(예: 11204) | 로그 `not a charge item … kept`, 아이템 유지, rx PcQuestAutoCompletePoint{0, 잔액}, PcRemoveInvenItem 없음 |
| 7 | 퀘스트 충전에 (type 1, unknow6 13) 아이템 — 서버 정의에 추가한 뒤에만 가능 | `charged`, +5 |
| 8 | (SQL 을 다시 설치했다면) 캐시 구매 후 `RAY_CashLog.NWTID` | 15자, 끝 NUL 없음 |

## 7. 알아 둘 것

- 1.2 의 패치 뒤에는 클라이언트가 보낸 PqBuyCar `+28` 이 캐시 경로에서 쓰이지 않는다. 627 클라이언트가 그 칸에 무엇을 넣는지는 보지 않았다(미확인, 이제 영향 없음).
- 캐시 차의 인벤토리 크기·연료·도색은 여전히 클라이언트 값이다(580 원래 동작, 게임머니 차와 같음).
- 차 36410 과 그 장비 3행, `RAY_CashLog` LogIDX 20(금액 0) 은 그대로 남아 있다.
