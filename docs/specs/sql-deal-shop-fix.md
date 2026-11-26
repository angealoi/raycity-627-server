# 딜러(무역) 프로시저 복구 (deal-shop-fix627)

작성 2026-11-26. 파일: `deal-shop-fix627.sql`, `install-deal-shop-fix627.py`(dry-run 기본). **설치하지 않았다(서버 기동 중, SELECT·PARSEONLY만). 작성됨, 실기 미검증. 자체 시험(롤백)도 설치 때 처음 돈다 — 지금까지 돈 것은 PARSEONLY와 SELECT 조각 검산뿐.**
설치(서버 내린 뒤): `python install-deal-shop-fix627.py --apply` (한 트랜잭션, GameDefinition+GameDB00, 백업 `verify-20261125/pre-install-deal-shop-fix-<stamp>/`).

## 580 계약에서 새로 읽은 것 (GS 의사코드 직접 읽음, 정적 확인; 사본 IDB)
| 주소 | 내용 |
| --- | --- |
| `0x6E5300` 끝부분 | `BuyDealItem` `@Result`: 0 = 성공, **2 = ForcedLogOut GameSystem.cpp(1347)**, 그 밖(1 등) = 응답 1이며 소지금 < 가격이면 20. `contracts-part4` 402의 "2 = 로그만"은 틀림(U-4 해소: 2는 절대 쓰지 않는다). 성공 뒤 `GetTrunkItem` 재조회가 비면 ForcedClose 1338 |
| `0x6E5300` 인자 | 가격 = `0x6DB970(딜러, 아이템)`, `@Stacking` = 정의 +36(MaxStackCnt) |
| `0x6DB970` / `0x6DB8D0` | 가격 = `[+32 정수] + [+36 정수] × 거리km(딜러 좌표, 아이템 원점 [+20,+24])`. `GetDealItemList`(GameDefinition) 열 6 = 아이템 원점 `"x y z"`, 열 7 = 기본가, 열 8 = km당 가격. 이전 설치본은 열 6 = 이름, 열 7 = ItemID, 열 8 = 1이라 가격이 ItemID(3494 등)로 나왔다 |
| `0x6E60A0` | 판매: 출력 `@BuyDealClientID`로 `0x6DB830(상점)`을 불러 좌표를 읽는다 → 0이면 널 역참조 위험. `@Result` 0 = 성공, 그 밖 = 응답 1(로그아웃 없음). 이익 = max(0, 판매가 − `@BuyPrice`) |
| `0x55B3A0` l.1043-1075 | `GetDealInventory` 행 = (열0 ItemID → 항목 목록, 열1 DealShopID → 맵 키, 열2 날짜). 구입 시 `0x6E5300`이 같은 상점·아이템의 5일 이내 항목 수를 20에서 뺀다. 이전 설치본 (DealItemID, Amount, AcquiredAt)은 열 의미가 틀렸다 |
| `0x56FD10` | `SetDealReward_Item` `@Result` 0 = 성공, 그 밖 = 보상 실패 |
| contracts-part1 83 | `GetDealItemList(@CharacterID)`(GameDB00): 열1 버림, 열2 = 계약된 거래 아이템 ID. 이전 설치본 열2 = Amount였다 |

## 프로시저별
| 프로시저 | 근거 | 동작 |
| --- | --- | --- |
| GameDefinition `GetDealShopList` | round19 2절, GS `0x6D9AB0` | 열 3 RegionID(0), 열 4·5 = `FLOOR((x+512000)/512) − 768`. 검산(SELECT): 1677 → (232, 234), 1748 → (231, 232), 2050 → (232, 230) = 명세 값 |
| `GetDealShopPolList` | 같음 | 상점 점 + ±150 m 네 모서리, "x y z" 공백 구분(5행). 검산(SELECT): 1677 → 126.16/426.16 × 1076.37/1376.37 |
| `GetDealItemList`(Def) | 위 표 | 열 6 원점, 7 기본가, 8 km당. `RC627_DealItem`에 열 `OriginPos`, `BasePrice`, `PricePerKm` 추가, 빠진 9종(3490·3491·3498·3499·3500·3502·3503·3504·3505) 행 추가 |
| `BuyDealItem` | contracts-part4 402 | 트렁크(`@CarInventoryIDX` = 본인 `RC_CarInventoryList` 종류 2)의 `@InventoryCellNo`(< `CarInventorySize`)에 종류 3 아이템 한 행 추가, 돈 차감(`CharacterMoney >= @Price` 조건 UPDATE), 구입 기록 `RC627_DealPurchase` 추가. 빈 칸이거나 같은 아이템 행 수 < `@Stacking`일 때만. 실패는 모두 `@Result=1`(돈 부족 포함, 서버가 20으로 바꿈), RETURN 항상 0 |
| `SellDealItem` | 403 | 행 삭제(소유·칸·아이템 일치), 돈 지급(int 한도 초과 시 거절), 구입 기록에서 `@BuyDealClientID`/`@BuyPrice` 출력 + SoldAt 표시. 기록 없는 행은 판매 상점·판매가를 돌려줌(거리 0, 이익 0) |
| `SetDealReward_Item` | part2 160 | 같은 칸 규칙으로 한 행 추가(종류 3만), 돈·기록 없음 |
| `SetQuestReward_DealItem`, `AddDealItem` | part2 154, part3 212 | `RC627_DealInventory`에 계약 행(멱등). 정의 없는 ID는 RETURN 1 |
| `DelDealItem`, `AddDealClient`, `DelDealClient` | part3 213-215 | 삭제 / 멱등 추가(`RC627_DealClient`) / 삭제. RETURN 0 |
| GameDB00 `GetDealItemList`, `GetDealInventory` | 위 표 | (번호, 계약 아이템 ID) / (ItemID, DealShopID, PurchasedAt) 5일 기준 이후 |

새 표 `GameDB00.dbo.RC627_DealPurchase`(구입 기록: PurchaseID, CharacterID, DealShopID, ItemID, InventoryItemIDX, Price, PurchasedAt, SoldAt). 기존 표에 같은 정보가 없어 추가(구입 상점·가격·5일 이력).

## 임의로 정한 값 (원본 없음)
- 다각형 반경 150 m. 지역 코드 0 유지.
- 9종 행: 이름 = 아이템 정의 이름, 계수 4개 = 기존 3행과 같은 (0.8, 1.2, 0.5, 0.9) — 이 값들은 경험치 계수 `[2],[1],[4],[3]`으로 쓰인다(가격 배율이 아님).
- 원점 = 그 아이템을 파는 가장 작은 번호 상점의 좌표, 기본가 = 아이템 정의 `BuyPrice`(100), km당 20. (KR 캐시 `data02`에는 `DealClientDef`뿐이고 아이템 가격 정의는 찾지 못함.) 시세 변동(`dealEvent.xml`)은 건드리지 않음.
- 구입 행: `ItemIDX 0`, 내구 0, 만료 2079-06-06, 스택 = 같은 칸에 같은 ItemID 행 여러 개(`@Stacking` 0이면 1). `SetDealReward_Item`의 `@Duration`은 무시.
- 구입 기록 없는 행 판매 시 `@BuyDealClientID` = 판매 상점, `@BuyPrice` = 판매가.
- `GetDealItemReward`(전 아이템 (1,1)), `GetDealShopList` 열 7·8 의미는 여전히 미확인 — 바꾸지 않았다.

## 딜 관련 정의 프로시저 점검 (4번)
| 프로시저 | 판정 |
| --- | --- |
| GameDB00 `GetDealItemList` | 열 2 의미 틀림 → 수정 |
| GameDB00 `GetDealInventory` | 열 의미 틀림 → 수정 |
| GameDB00 `GetDealClientList` | 맞음(열 1 IDX, 열 2 ID) |
| GameDB00 `SetQuestReward_DealClient` | 맞음 |
| GameDefinition `GetDealSellItemList`, `GetDealQuestList` | 맞음 |
| GameDefinition `GetDealItemReward` | 인자 무시(미확인), 그대로 |
| `GetDealItemList2`(Def) | 호출 안 됨(590 잔재), 그대로 |
| `GetTrunkItem`, Move/Merge/ReplaceDealInventoryItem | 이전 명세(sql-deal-trunk-fix)대로, 설치돼 있음 |

## verifier가 실기에서 볼 절차
1. 서버 정지 → dry-run 확인 → `--apply`(자체 시험 출력 확인) → 서버 기동. 기동 로그에 딜러 72개 적재, GS가 죽지 않음.
2. 12579를 바깥 필드로 되돌린 뒤(round19 1.4) 딜러 1677로 텔레포트 → `PqDealBuyItem`(예 3490): 끊기지 않고 `PrDealBuyItem` result 0, 가격 = 100 + 20×거리, 트렁크에 보임(`PcUpdateInventory`), 소지금 감소, DB `RC_GetInventoryItem`에 InventoryType 2 행, `RC627_DealPurchase` 1행.
3. 같은 칸에 5개 넘게 구입 → 응답 1. 돈 부족 → 20. 둘 다 로그아웃 없음.
4. 다른 딜러(예 1748)에서 `PqDealSellItem`: result 0, 소지금 증가, 경험치 지급(거리 기반), 트렁크에서 사라짐.
5. 미확인: 칸 검사(`GameSystem.cpp(1256)`)는 플레이어 필드 코드가 상점 칸 집합에 있어야 통과(round19 2.6의 필드 갱신 문제는 이 작업 밖). `dealEvent.xml` 시세와 고정 가격의 관계.
