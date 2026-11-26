# SQL 5차 작성·설치 (live-fixes627d): 6차 실기의 DB 결함 3건

작성: 2026-11-25. 상태: **설치됨(공유 LocalDB `RC627H231127`), 서버가 호출해 본 것은 없음 = 실기 미검증.** 직접 실행(롤백 트랜잭션)으로 서버가 보내는 인자·순서의 결과셋 모양과 반환 코드까지 확인했다. 표기: `정적 확인`(의사코드·DB 정의를 직접 읽음), `DB 확인`(직접 실행), `추론`, `미확인`.

파일 (모두 `WORK` = `runtime-627-headless-20261123-112708`): `live-fixes627d.sql`, `install-live-fixes627d.py`, `wave3_verify_live_fixes627d.py`. 설치 증거: `kr-db-recovery-batches\wave3-RC627H231127-live-fixes627d.json`. 설치 절차는 `verify-20261125\sql-install.md` 끝의 "5차 설치".

## 1. F1 레벨업 ForcedLogOut

### 원인 판정
- `정적 확인` GS `0x00532240`(로그인 때 `GetCarInventoryList(캐릭터, GarageIDX)` 결과를 UserInfo 칸에 나누는 곳)의 switch: 유형 2 → `+4`, 유형 3 → `+20`, **유형 10..15 → `this[유형-4]`**. 유형 10 은 `UserInfo+24`(= `this[6]`). 결과에 유형 10 행이 없으면 `+24` 는 0 으로 남는다(함수 첫머리에서 `this[5]`와 `this[6..11]`를 0 으로 지움).
- `정적 확인` 레벨 변경 두 경로(`0x00532B70` 의 끝, `0x005333F0`)는 `0x00534400` 을 부른다. 그 함수는 크기 `min(레벨, 30)` 을 서버에서 계산해(`*(*this+40)` = 레벨, 0x1E 상한) `SetMaxInventorySize(@CarInventoryIDX = this[6], @UpdateType = 1, @InventorySize = 그 크기)` 를 `0x0052E9B0` 로 실행한다. 프로시저가 실패하면 `false` → 호출자가 ForcedLogOut. `0x00530F80`(GetInventoryItem 적재)도 같은 `+24` 를 쓴다. **레벨별 크기 규칙은 서버 쪽**(인자로 넘어온다)이다.
- `DB 확인` 590 원본(`RC590Pristine`)과 작업 DB 모두 `RC_CarInventoryList` 에 유형 1·2·4·13 만 있고 유형 10 은 한 행도 없다. 590 의 `GetInventoryItem`·`GetCarInventoryList` 정의는 스텁이라 원본 규칙은 얻을 수 없다. 6차 실기의 대조 실험(유형 10 행을 넣으면 유지됨)과 일치한다.
- `추론` 유형 10 의 용도: 캐시 확장(11..14, `NW_BuyCashInventory` 가 이미 이 범위만 받는다)과 달리 사지 않는 기본 인벤토리이며 레벨에 따라 칸이 늘어난다(`min(레벨,30)`). 이름·UI 표시는 미확인.

### 한 일
| 프로시저 | DB | 변경 |
| --- | --- | --- |
| `AddCharacter` | GlobalAccount | 새 캐릭터에 유형 10 행을 만든다(`CarIDX = GarageIDX`, 확장 인벤토리와 같은 관례). 나머지 본문은 설치돼 있던 그대로. |
| `GetCarInventoryList` | GameDB00 | (1) 차고 IDX 로 불렀는데 유형 10 행이 없으면 만들어 넣는다(다른 경로로 생긴 캐릭터 대비; 차 IDX 로 부르면 만들지 않음). (2) 유형 10 의 Capacity = `min(레벨,30)`(1 미만은 1), 11..15 는 30. 4열 형태(`int, tinyint, tinyint, tinyint`)와 48칸 규칙(유형 1)은 그대로. |
| `GetInventoryItem` | GameDB00 | 유형 10 의 `@MaxInventorySize` = `min(레벨,30)`. 서버가 넘기는 유형 10 IDX 로 동작(이미 10..15 분기가 있었고 크기만 바뀜). |
| `SetMaxInventorySize` | GameDB00 | 인자가 유형 10..15 행의 IDX 이면 `RETURN 0`(크기는 저장하지 않고 레벨에서 구한다 — 아래). 차고 IDX 는 전과 같이 `InventorySize` 갱신(옛 호출 대비). 그 밖의 IDX 와 `@UpdateType<>1` 은 전처럼 THROW. |
| 일회성 보정 | GameDB00 | 차고(`GarageIDX>0`)가 있고 유형 10 행이 없는 캐릭터 전부에 행 추가. |

**계약 밖이라 스스로 정한 지점**
- 크기를 저장하지 않고 `CharacterLevel` 에서 구한다(새 열·표를 만들지 않으려고. 스키마 변경은 호출자 확인 대상). 서버가 `SetMaxInventorySize` 로 보내는 값은 서버가 방금 저장한 레벨에서 계산한 `min(레벨,30)` 이므로 구한 값과 같다. 따라서 `SetMaxInventorySize` 는 "행을 찾았는가"만 검사한다. `추론`: 레벨을 DB 에 쓴 뒤 크기를 부르는 순서(0x00532B70, 0x005333F0 모두 그렇다 — `정적 확인`)에 기대고 있다. 레벨 반영 전에 크기를 부르는 경로(0x00534400 의 다른 호출자: `PcPlayCarMove`, `QqReward` 등)가 있으면 그 호출 안에서는 이전 레벨 크기가 보이고, 다음 적재에서 맞는다.
- 유형 10 행의 `CarIDX` = `GarageIDX`(확장 인벤토리 11..14 와 같은 관례: `GetCarInventoryList` 의 기존 조건이 `C.GarageIDX = @CarIDX AND 유형 10..15` 였다).

### 보정한 행
- 추가 2,554행(`InventoryItemIDX` 41358–43911, 유형 10, `CarIDX = GarageIDX`). 적용 전 `RC_CarInventoryList` 16,384행, 후 18,938행.
- 테스트 캐릭터: 12579 → IDX 43908, 12585 → 43909, 12669 → 43910, 12687 → 43911. 그 밖의 테스트 계정 데이터는 바꾸지 않았다.
- 남긴 것: `GarageIDX = 0` 인 590 가져오기 캐릭터 13명(76, 77, 731, 762, 764, 777, 804, 914, 11080, 11157, 11226, 12534, 12568)은 차고가 없어 로그인 자체가 안 되므로 건드리지 않았다.
- 되돌리기: 백업 `verify-20261125\pre-install-defs-live-fixes-d\` — `RC_CarInventoryList.before.csv`(전 행), `type10-repair-targets.json`(대상 2,554명·레벨, 시험 캐릭터의 이전 행, 적용 전 identity 41357, 되돌리는 문장), 바뀐 프로시저 8개의 이전 정의 `live-fixes627d.<DB>.<이름>.sql`. 설치기의 롤백 시험으로 identity 가 43918 까지 올라가 있다(값이 비는 것은 무해).

### DB 확인 (설치기 자체 검증 + 설치 뒤 직접 실행, 모두 롤백)
- 새 캐릭터(AddCharacter) → 유형 10 행 정확히 1개, `CarIDX` = 차고.
- 서버 순서 재현: `SetCharacterLevelInfo`(+5) → `SetMaxInventorySize(유형 10 IDX, 1, 6)` RETURN 0 → `GetInventoryItem` (유형 10, Max 6, Cur 0, Result 0) → `GetCarInventoryList` Capacity 6. 레벨 30·50 에서 30. 이 순서를 실제 테스트 캐릭터 12579 에서도 한 번(롤백).
- 행을 지운 캐릭터는 차고 목록 한 번에 행이 복구되고, 차 IDX 목록은 만들지 않는다. IDX 0 은 THROW(전과 같음).
- 모든 차고 있는 캐릭터에 유형 10 이 정확히 1개, 두 개 가진 캐릭터 0.
- 테스트 캐릭터 4명 로그인 경로(`GetCharacterList`, `EnterGame`, `GetCharacterInfo`, `GetCarInventoryList`, `GetInventoryItem`(목록의 모든 IDX), `GetCarList`): 전부 RC 0, `GetCarInventoryList` 12579 = `(100001990,2,30,7) (100001991,3,30,0) (43908,10,1,0) (41334,13,30,0)`.

## 2. F2 KR 상품 선물 실패

- `DB 확인` 6개 DB 의 모듈 정의 전수 검색: `RC_GetStockList` 를 직접 읽는 프로시저 8개. 서버가 상점에 내려 주는 원천(`GetStockList`)은 `GameDefinition.dbo.RC627_StockPurchasable`(7,242행)이고 그중 4,885개가 `RC_GetStockList`(580 표 12,303행)에 없다.
- 고친 4개: `GiftItem`·`SetSystemGiftItem`·`SetLoginEventGift`(GameDB00; 존재 검사를 `RC627_StockPurchasable` 로), `GetCashItemAmount`(GlobalAccount; 상품 이름을 `RC627_StockStageProduct` 에서 — 이름 표시용이라 구성 아이템 정의 여부와 무관). `NW_GiftCashItem` 은 `GiftItem` 을 부르므로 그대로 고쳐진다. `BuyItem`·`BuyCar`·`NW_Buy*`·`AcceptGift*` 는 `RC_GetStockList` 를 읽지 않는다(상품 → 아이템 변환은 서버가 하고 `AcceptGift*` 는 `RC627_StockStage*` 를 읽는다). 가격·화폐는 서버가 인자로 넘기고 이 프로시저들은 가격을 상품표와 대조하지 않는다(전과 같음; 계약에 없어 새 검사를 만들지 않았다).
- 안 고친 것: `GameDefinition.Admin_ADDITEM`, `GameDefinition.SetMoneyWithType`(580 상품표를 직접 편집하는 운영 도구, 서버 계약에 없음). 그 밖에 `GetStockList` 에 없는 "구성 아이템 정의가 없는 상품"(`RC627_StockStageProduct` 중 `RC627_StockPurchasable` 이 아닌 것)은 선물도 거절한다(상점에 보이지 않는 상품이므로 의도).
- `DB 확인`(롤백): KR 에만 있는 상품 40개를 `GiftItem` 에 → 전부 Result 0; 없는 StockID 와 상점에 없는 상품 → Result 1; `SetSystemGiftItem` 은 KR 전용 상품을 받음; `NW_GiftCashItem`(상품 25092, 가격 3,600, 캐시 10,000) → Result 0, 잔액 6,400, 선물 행 1개. (6차 실기에서는 25092 → 1, 1404 → 0 이었다.)

## 3. F3 상품 26921 `PrBuyStock 0x160001`

### 원인 판정: DB·정의·설정 파일의 결함이 아니다. 정당한 거절이다 (RP 부족)
- `정적 확인` 결과 `0x160001` = `0x00439340(0x16)` = `(0x16<<16)|1`. 일반 구매 `0x006109D0` 에서 상품 `+76`(= MoneyType) == 3 이면 `0x00612DB0` 로 간다. 그 안에서: `0x59D1A0` 실패 → 0x14, `0x551300`(DB 호출) 실행 실패 → 0x15, **실행은 됐고 `@Result ≠ 0` → 0x16**. 호출하는 프로시저는 `0x0061B980` 의 `DbSpBuyRpItem`, 곧 `BuyRpItem`(`@UseRp`)이다. **MoneyType 3 = RP 로 사는 상품.** 계약 행 266 에도 "@Result≠0→0x16, H1 실패→0x15, 사전 실패→0x14" 로 적혀 있다.
- `DB 확인` 26921 = "크래쉬 타임 Easy", MoneyType 3, 가격 7,500(RP). 구성 아이템 20752 정의 있음(`HasDefinition = 1`). 테스트 캐릭터의 RP: 12579 = 2,968, 12585 = 1,664, 12669 = 0, 12687 = 0 — 모두 7,500 미만. `BuyRpItem` 은 RP 가 모자라면 `@Result = 1` 을 돌려준다(설치돼 있던 본문 그대로).
- `DB 확인` 롤백으로 12669 의 RP 를 100,000 으로 올리고 `BuyRpItem(12669, 차고, 칸 15, 1, 7500, 20752, …)` → `@Result 0`, `@RetCurrentRP 92,500`. 검증기(설치기)에서도 RP 7,499 → Result 1, 7,500 → Result 0. 실기의 "캐시·소지금·마일리지를 충분히 줘도" 에는 RP 가 들어 있지 않았을 것으로 본다(`추론`: 실기 때의 RP 값은 기록이 없다. 6차 실기 보고서는 RP 를 올렸다고 쓰지 않았고 12669·12687 은 지금도 0).
- 같은 종류(MoneyType 3): 26919(10,000)·26920(12,500)·27466(12,500; `ReleaseType 0`), 26921(7,500). 같은 이유로 RP 가 모자라면 같은 결과.
- 서버 설정 파일(`stockgrouprelease.xml`)·판매 기간·레벨 제한·구성 정의는 이 코드(0x16)와 무관하다(판매 기간 → 5, 상품 없음 → 0x20001, 구성 불일치 → 4/5/6/7). 파일은 건드리지 않았다. EXE 패치 필요 없음.

## 4. 실기에서 다시 볼 지점 (verifier)
1. 새 캐릭터 만들기 → 레벨 1 완주 → 레벨업 뒤에도 세션 유지(`user_0001.log` 에 `ForcedLogOut` 없음, `db_0002.log` 에 `SetMaxInventorySize` 가 성공, `GetInventoryItem` 인자가 0 이 아닌 유형 10 IDX). 기존 캐릭터(12579·12585·12669·12687)도 같은 방식. 새 캐릭터의 `EquipInventoryIDX` 반환값이 전과 같은지(바꾸지 않음).
2. **클라이언트 화면**: 로그인 때 인벤토리 유형 10(레벨 1 = 1칸)이 새로 내려온다. UI 에 이상하게 보이거나 유형 10 에 아이템을 옮기려 할 때 오류가 나는지. **알려진 한계**: `BuyItem`·`RC627_GrantInventoryReward`·`BuyPersonalShopItem` 은 인벤토리 용량을 차고·창고·"차량에 딸린 인벤토리"에서만 찾는다. 유형 10..15 의 IDX 는 차량 조인(`RC_CarInfo`)에 걸리지 않아 그 인벤토리로 직접 구매·보상·개인상점 이전이 가면 용량 미확인으로 거절된다(11..15 도 전부터 그랬다). 서버가 유형 10 칸에 아이템을 넣는 흐름이 있는지는 미확인.
3. 선물: 캐시 선물을 KR 전용 상품(25092 등 4,885개 중)으로 → `PrGiftStock 0`, 받는 쪽 `AcceptGift*` 로 실제 수령(수령 쪽은 이번에 바꾸지 않았고 수령 시험은 안 했다).
4. 26921: 구매자 RP ≥ 7,500 으로 만든 뒤(로그인 전 `RC_CharacterInfo.CurrentRP`) 구매 → `PrBuyStock 0`, RP 감소, 아이템 20752 가 빈 칸에. RP 부족이면 `0x160001` 이 정상.
5. 레벨업 때 캐시 보너스(+2,000 `RAY_CashLog`)는 이번에 안 바뀜.

## 5. 못 한 것
- 서버가 이 프로시저를 실제로 호출하는 시험(서버 기동 금지). 유형 10 의 클라이언트 쪽 의미·표시.
- 레벨 변경 전 크기 호출 경로(위 `추론`)의 확인.
- 차고 없는 캐릭터 13명의 복구.
- `RC590Pristine` 인스턴스는 정지 상태였고 읽기 확인을 위해 시작했다(SELECT 만). 켜 둔 채다.
