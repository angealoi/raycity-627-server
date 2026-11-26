# 19차 실기 결함 3건 해석: 미션 미제안, 딜러 구입 ForcedLogOut, 일련번호 게이트의 창고 분류

작성 2026-11-26. 정적 분석, 로그·클라 이벤트 읽기, DB SELECT만 했다(서버·클라 기동, DB 쓰기, IDA 쓰기 없음).
표기: `정적 확인`(의사코드·바이트에서 직접 읽음), `실기 기록`(19차·18차 클라 이벤트 로그 `native-stage1x-*\client-a.ndjson`에서 직접 읽음), `추론`, `미확인`, `임의`(원본 규칙 없음).

## 0. 기존 보고와 다른 결론 (먼저 읽을 것)

1. **세 건 중 둘(미션, 딜러)의 공통 원인은 캐릭터 12579가 다른 맵에 있다는 것이다.** 19차 A1a 세션 499.9 s에 필드 32380, 506.0 s에 필드 `268730496`(`0x10048080`, 4100 마을 맵)으로 들어갔고(`PrEnterField` +8, `실기 기록`), 로그아웃 때 그 필드가 `StartPos_*`로 저장돼 이후 모든 세션(E1~E6, F1 제외)이 4100 마을 맵 `(106.25, 118.50, 0.99)`에서 시작했다. DB 현재값 `StartPos_TownCode=4100, StartPos_FieldCode=268730496`(`정적 확인`, SELECT). 18차와 19차 A1a 시작은 필드 `32638`(`0x7F7E`, 바깥 필드)이었다(`실기 기록`). 하니스 텔레포트(`tpw`)는 현재 맵 안에서 좌표만 옮기므로 4100 맵 안의 `(-69.55,-0.96)`로 갔을 뿐 미션 NPC가 있는 바깥 필드로 가지 않았다.
2. `native-stage19-live.md` D절의 "위치 문자열이 `x y z`(공백)라서 격자 집합이 비었다"는 **틀렸다.** 580의 좌표 파서는 공백 구분을 요구한다(`GS 0x7462E0` → `0x73EC50`: 숫자 뒤가 `iswspace`가 아니면 실패, `0x73F550` = `wcstod`). 쉼표를 쓰면 오히려 y·z가 기본값이 된다. 현재 공백 형식이 맞다(`정적 확인`). 590 원본 데이터(`analysis-v2\30-db590\definition-dump\GameDefinition.RC_GetDealShopPolList.csv`)도 공백이다.
3. `native-stage19-live.md` C절이 "창고 ID"로 쓴 `100001991`(`RC627_CharacterWarehouse`, InventoryType 3)은 **627 클라의 창고 창이 쓰는 인벤토리가 아니다.** 580은 type 3을 세션 `+0xAF4`(검사기 `this[5]`, 코드 5 "꺼내기 전용")에 싣고, 창고 6칸은 type 10~15(`this[6..11]`, 코드 4)다. 게이트의 거절은 580 검사기와 같은 판정이며 결함이 아니다. `char610-forced-logout.md`가 type 3을 "창고"라고 부른 것은 이름이 잘못 붙은 것이다(그 문서의 결론, 즉 type 3 행이 없으면 2660 ForcedLogOut이라는 것은 그대로 유효).
4. `native-stage14/15-live.md`의 "딜러 회귀 통과"는 **구입이 아니다.** 15차 6a는 하니스 주입 `PqTalkDealClient 14245/14586` + 딜 퀘스트 `QqStart 4015`/`QqReward`뿐이다(15차 문서 28행). `PqTalkDealClient`(`GS 0x6E4270`)에는 위치 검사가 없다(`analysis-v2\...\handlers-part3.md` 행 271). 14차는 딜러 퀘스트 미검증. 즉 `PqDealBuyItem`/`PqDealSellItem`은 한 번도 통과한 적이 없다.

---

## 1. 미션이 제안되지 않음

### 1.1 결론
0.20.0 회귀가 아니다. 서버의 제안 조건에 걸린 것도 아니다. **클라가 `MqTalkNpc`를 한 번도 보내지 않았다**(E6 전체 송신 목록에 Mq* 0건, `실기 기록`). 미션 NPC 241(`MissionNpcSlotList`: RegenPort 627000002, 바깥 필드 `(-69.55,-0.96)`)이 들어 있는 필드에 캐릭터가 없었기 때문이다. E6의 `PcAddNpc`는 매번 같은 15개(NPC 1016~1020, 74 …, 위치 `(101,334,1)` 부근, 키 `id<<16 | 0x0009_0000…`)였고 미션 NPC 키(`0x42Cx0001/0x9255F` 형)가 없다. 하니스의 `enter()`가 보낸 것은 `PqChangeStage` → `PrEnterField 0x10048080`(같은 마을 맵 재진입)이었다(`실기 기록`, E6 63.9 s, 83.2 s … 12회).

### 1.2 근거 표
| 항목 | 18차 g1(성공) | 19차 E6(실패) | 근거 | 상태 |
| --- | --- | --- | --- | --- |
| 로그인 직후 `PrEnterField` +8(필드 코드) | 32638 (`0x7F7E`) | 268730496 (`0x10048080`) | 각 `client-a.ndjson` | 실기 기록 |
| 첫 위치 | (-595.3,-30.2,36.1) | (106.25,118.50,0.99) | `field_world_position_write` | 실기 기록 |
| 텔레포트 후 받은 NPC | 241·242·243·6200 미션 NPC 포함 | 15개, 미션 NPC 없음 | `PcAddNpc` 본문 | 실기 기록 |
| 클라 송신 | `MqTalkNpc`(56.2 s) → `MrTalkNpc` → `MqMakeMission` → `MrMakeMission` 241 | 없음 | 같은 파일 | 실기 기록 |
| 필드가 바뀐 시점 | – | A1a 484.2 `PqChangeStage`, 499.9 `PrEnterField 32380`, 506.0 `PrEnterField 0x10048080` | `native-stage19-A1a\client-a.ndjson` | 실기 기록. 무엇이 이동을 일으켰는지는 미확인(직전 `PqOpenExteriorCell` 5회) |
| DB 현재 시작 위치 | – | Town 4100, Field 268730496, (106.250961, 118.501526, 0.988829) | `RC_CharacterInfo` 12579 | 정적 확인(SELECT) |
| 필드 코드 형식 | `gx | gy<<8 | region<<16`, `gx = floor((x+512000)/512) − 872` | 32638 ↔ (-595,-30): gx 126(0x7E), gy 127(0x7F) | 1.4 | 정적 확인(식) + 실기 기록(값 일치) |

### 1.3 580의 제안 조건(대조 결과: 이번 실패와 무관)
- `MqTalkNpc` `GS 0x6E2900` 분기 B: NPC 맵에서 키로 찾음 → `MissionNpc` 아님/없음/이미 미션 슬롯 사용 중 → `MrTalkNpc{u8 0}`. NPC가 든 미션 객체(+84)를 꺼내 멤버 추가 → `MrTalkNpc{1}`. 인벤토리 빈 칸·하루 횟수·레벨·차량·시간대 검사 없음(`analysis-v2\...\handlers-part3.md` 행 268, `정적 확인`(문서), 본문은 이번에 다시 읽지 않음).
- `MqMakeMission` `GS 0x6721C0`: 실패 코드 0(상태≠1, 멤버 아님), 3/4(전역 이벤트 상태), 1(파티 미션 중복), 7(참가비) 뿐(같은 문서 행 257).
- 이번에는 두 처리기 모두 불리지 않았다(요청 0건). DB: `RC627_MissionLog` 241 오늘 2건(01:06, 02:13, 둘 다 성공), 진행 중 미션 저장 테이블 없음(GameDB00에 `RC627_MissionLog`·`RC627_QuestLog`·`RC627_QuestObjectiveLog`뿐). garage `100001990` 97행, 트렁크 36674 0행 — 제안 경로는 이 값을 보지 않는다.
- **0.20.0의 세 패치는 미션 경로에 없다**(`정적 확인`): `0x535EB1`은 이동 검사기 `0x535D70` 안, `0x55F029`는 `PqMoveInventoryItem` 처리기 `0x55EC20` 안, `0x531EB1`은 트렁크 적재 `0x531D90` 안. 미션 처리기 `0x6E2900`/`0x6721C0`/디스패처 `0x6823D0`와 무관. 트렁크 필터는 로그인 때 돌고 로그인은 성공했다.
- garage가 가득 찬 것은 성공 보상 지급(`MrSuccess` 이후)에 영향을 줄 수 있으나 제안과는 무관(`미확인`, 시험 안 됨).

### 1.4 수정안
코드·프로시저 수정 없음. 시험 상태를 되돌린다.
1. (SQL, 서버 정지 중, verifier 또는 sql-impl) 백업 후 12579를 바깥 필드로:
   ```sql
   -- 백업: SELECT CharacterID, StartPos_TownCode, StartPos_FieldCode, StartPos_X, StartPos_Y, StartPos_Z FROM RC_CharacterInfo WHERE CharacterID=12579
   --       현재값 (4100, 268730496, 106.250961, 118.501526, 0.988829)
   UPDATE GameDB00.dbo.RC_CharacterInfo
      SET StartPos_TownCode = 4097, StartPos_FieldCode = 32638,
          StartPos_X = -595.216736, StartPos_Y = -30.218805, StartPos_Z = 36.131493
    WHERE CharacterID = 12579;
   ```
   값은 18차 시작 위치와 같은 필드에 있는 12669의 현재 행에서 가져왔다(`정적 확인`, SELECT). TownCode 4097이 18차 당시 12579 값이었는지는 `미확인`(바깥 필드 32638 캐릭터 중 12669가 4097).
2. (하니스) 미션·딜러 시험 앞에 사전 조건: 로그인 직후 `PrEnterField` +8이 `< 0x10000`(바깥 필드, region 0)이 아니면 시험을 시작하지 않고 실패로 기록. 시험 중 `PqChangeStage`가 나오면 그 뒤 `PrEnterField` 값을 기록.

### 1.5 검증
1. 위 UPDATE 후 12579 로그인 → `PrEnterField` +8 = 32638.
2. `(-69.55,-0.96)` 텔레포트 → `PcAddNpc`에 미션 241 NPC(본문 +12 = 241) → 클라 `MqTalkNpc` → `MrMakeMission` +32 … 18차와 같은 순서.
3. 그래도 안 오면 그때 서버 쪽(미션 NPC 재생성 작업 `0x6DFF40`, NPC +84 미션 객체)을 본다.

---

## 2. 딜러 무역품 구입 → ForcedLogOut `GameSystem.cpp(1256)`

### 2.1 결론
`GS 0x6E5300`은 딜러의 "허용 칸 집합"(딜러 객체 +64, std::set<u32>)에 플레이어의 **현재 필드 코드**(`UserInfo+96` = `StartPos_FieldCode`와 같은 값)가 없으면 끊는다. 19차 E3/E4의 플레이어 필드는 4100 마을 맵(`0x10048080`, region 0x1004)이었고 딜러 집합은 모두 region 0(바깥 필드) 키라서 **데이터가 맞아도 끊긴다**(`정적 확인` 판정식 + `실기 기록` E4 `PrEnterField 0x10048080`). 1차 원인은 1절과 같다.
그 뒤에 남는 결함: 열 4·5가 0이라 쓰레기 키 `0x9898`이 하나 더 들어가고(해는 없음), 다각형이 상점 좌표 한 점뿐이라 상점이 512 m 칸 경계 근처면 이웃 칸의 플레이어가 끊긴다(2050 토림촌은 경계에서 41.9 m). 그리고 **구입·판매 프로시저가 스텁**이라 칸 검사를 통과해도 구입은 실패한다(2.5).

### 2.2 580의 판정 (`정적 확인`)
| 단계 | 주소 | 내용 |
| --- | --- | --- |
| 차량 상태 | `0x6E5300` 앞부분 `sub_573680==0` | `PrDealBuyItem{result 1}` |
| 딜러 찾기 | `sub_6D93E0(GameSystem+304, pkt+20)` | 없으면 칸 검사 없이 결과 처리로 |
| 플레이어 키 | `sub_5A8030(session)` = `*( *(session+0xAE0) + 0x60 )` | `UserInfo+96`. 이 필드는 `SetCharacterInfo`/`GetCharacterInfo`의 `@StartPos_FieldCode`(`contracts-part1` 59·72행) |
| 집합 검색 | `sub_49D0F0(dealer+64, &key)` == end | |
| 끊기 | `0x6E55A2 push 4E8h` → `sub_5A8960(session, "GameSystem.cpp", 1256)` | 직전 `test ecx,ecx / jz` (바이트 `85 C9 74 39`, `0x6E559E`) |
| 이후 | `sub_5A8390` 세션 위치를 딜러 좌표로 갱신, 판매 목록(+88)에 아이템, 가격(특가 +100 → `sub_6DB970`), 남은 수량 20 − 5일 이력(세션 +2480), 아이템 정의 → `BuyDealItem` | |

딜러 집합을 만드는 곳(기동, `GS 0x6D9AB0` l.345-415, `정적 확인`):
```
dealer+32 (u16) = GetDealShopList 열3 RegionID
dealer+34 (u8)  = 열4 − 104        dealer+35 (u8) = 열5 − 104
key0 = byte34 | byte35<<8 | RegionID<<16            → set(+64)
dealer+40..48 (f32×3) = 열6 파싱(공백 구분 x y z)  → 딜러 좌표(판매 거리 계산, sub_5A8390)
GetDealShopPolList 행마다: (x,y,z) = 파싱(공백 구분)
   gx = (int64)((x + 512000.0)/512.0) − 872 ; gy = (int64)((y + 512000.0)/512.0) − 872
   key = gx | gy<<8 | RegionID<<16                    → set(+64)   (gx, gy는 마스킹 없음)
```
플레이어 필드 코드도 같은 식이다(32638 ↔ (-595,-30), 32380 ↔ (-1695,-632) 모두 일치, `실기 기록`).

### 2.3 DB 계약과 현재값 대조
| 프로시저 | 계약(열 순서·형식) | 현재 설치본 | 판정 |
| --- | --- | --- | --- |
| `GameDefinition.GetDealShopList` | 인자 없음. 1 int ID, 2 nvarchar 이름(+0x14), 3 smallint RegionID, 4 int 칸X(+104), 5 int 칸Y(+104), 6 nvarchar `"x y z"` 딜러 좌표, 7 nvarchar(+0x18), 8 nvarchar(+0x1C) | 1 ID, 2 이름, 3 `RegionCode`(전부 0), **4·5 = 0**, 6 `Position`(공백 형식, 맞음), 7 이름, 8 빈 문자열 | 4·5만 틀림. 0이면 key0 = `0x9898`(무해한 쓰레기 키). 7·8의 원래 의미 `미확인`(PrTalkDealClient 문자열 2·3으로 나감) |
| `GameDefinition.GetDealShopPolList(@DealShopID int)` | 1 nvarchar 다각형 꼭짓점 `"x y z"`, 0..N행 | 상점당 1행(상점 좌표) | 형식 맞음. 한 점이라 상점 칸 하나만 허용 |
| `RC_GetDealShopPolList` 데이터 | – | 72행, `RegionCode` 전부 0 | 627 KR 캐시 `DealClientDef`(data02, 72행) `u16 +20` 전부 0, 좌표 일치 → region 0이 맞다(`정적 확인`(캐시 값), 의미는 추론) |
| `GetDealSellItemList(@DealShopID)` | 1 int ItemID | 216행, 서로 다른 아이템 12개(3490~3508) | 형식 맞음 |
| `GetDealQuestList(@DealShopID, @CountryCode nvarchar)` | 1 int QuestID | 2021 원본, 국가코드 `'k'`(nvarchar(1) 잘림과 맞음) | 동작함(15차 퀘스트 통과) |
| `GameDefinition.GetDealItemList` | 1 int ID, 2~5 real(→[2],[1],[4],[3]), **6 nvarchar `"x y z"` → [5..7]**, 7 int → [8], 8 int → [9] | `RC627_DealItem` **3행**(3494·3496·3508), 열 6 = `DealItemName`(한글 이름 → 파싱 실패 → 기본값), 7 ItemID, 8 DealKind | 9개 아이템(3490·3491·3505 등) 정의 없음 → 딜러 1748의 판매 3종 가격 0 → 결과 1(끊기지는 않음). 열 6·7·8 의미 `미확인`(590 원본은 `SELECT 0,1,1,1,1` 스텁) |
| `GetDealItemReward(@DealItemID)` | 1 int ItemID, 2 smallint 수량 | 모든 아이템에 `RC_GetDealItemReward` 1행(1,1) | `미확인`(원본 데이터 없음) |

### 2.4 올바른 값을 만드는 방법
원본 590/580 DB에는 값이 없다: `analysis-v2\30-db590\sql\GameDefinition\dbo.GetDealShopList.sql`은 `SELECT 1,'test',1,1,1,...`, `GetDealShopPolList`는 `SELECT 1`, 데이터 덤프는 1677 한 행뿐(`정적 확인`). 쓸 수 있는 원천은 **627 KR 캐시 `DealClientDef`의 상점 좌표**(이미 `RC_GetDealShopPolList.Position`에 들어 있음)와 위 칸 식이다.

SQL 수정(sql-impl, GameDefinition, `임의` 표시 포함):
1. `GetDealShopList` 열 4·5를 상점 칸으로:
   ```sql
   CONVERT(int, FLOOR((X + 512000.0) / 512.0)) - 768   -- 열4  (= gx + 104)
   CONVERT(int, FLOOR((Y + 512000.0) / 512.0)) - 768   -- 열5  (= gy + 104)
   ```
   X, Y는 `Position`의 첫·둘째 공백 구분 값(`PARSENAME(REPLACE(...))`는 소수점 때문에 못 쓰니 `CHARINDEX`로 자른다). 예: 1677 (276.16, 1226.37) → 232, 234, key `0x8280`=33408. 1748 (-196.88, 290.21) → 231, 232, key `0x807F`=32895. 2050 (220.17, -553.90) → 232, 230, key `0x7E80`.
2. `GetDealShopPolList`: 상점 좌표에 더해 상점 둘레 4점(`x±R, y±R`, R = 150 m, `임의`)을 돌려준다(행 5개). 경계 근처 상점에서 이웃 칸 플레이어가 끊기지 않게 하는 것이다. 원본 다각형은 없으므로 R은 임의값이고, 상점 자체 칸은 1번으로 이미 들어간다. 좌표 형식은 반드시 공백 구분 `N'%.6f %.6f %.6f'`.
3. `RegionCode`는 0 유지(캐시와 일치).
4. `RC627_DealItem`에 빠진 9개 무역품(3490·3491·3492…3508 중 `RC_GetDealSellItemList`에 있고 표에 없는 것) 행 추가. 가격 계수는 기존 3행과 같은 값(0.8/1.2/0.5/0.9, `임의`). 열 6은 의미 미확인이므로 `N'0 0 0'`(파싱 성공하는 공백 형식)으로 바꾸는 것을 권한다(`임의`).

### 2.5 구입·판매·시세 경로의 프로시저 복구 상태 (GameDB00, `정적 확인`)
| 프로시저 | 호출 지점 | 상태 | 영향 |
| --- | --- | --- | --- |
| `BuyDealItem` | `PqDealBuyItem` `0x6E5300` | **스텁**("Not recovered", `@Result=1`) | 칸 검사 통과 뒤에도 구입 불가. `@Result`가 0·2가 아니면 `ForcedLogOut GameSystem.cpp(1347)`이라는 해석(`handlers-part3.md` 행 274)과 "응답 1"이라는 해석(`contracts-part4` 402)이 갈림 — `unresolved-part3.md` U-4, `미확인` |
| `SellDealItem` | `PqDealSellItem` `0x6E60A0` | **스텁**(`@Result=1`) | 판매 불가 |
| `SetDealReward_Item` | 딜 보상 | **스텁**(`@Result=1`) | |
| `SetQuestReward_DealItem` | 퀘스트 보상 | **스텁**(`@DealItemIDX=0`) | |
| `AddDealItem` | 치트 경로 `0x58E2A0` | **스텁**(`0`) | |
| `AddDealClient` | 거래처 계약 | **스텁**(`@DealClientIDX=0`, 저장 안 함) | `RC627_DealClient` 12579 0행 |
| `DelDealClient`, `DelDealItem` | | **빈 본문** | |
| `GetDealClientList`, `GetDealInventory`, `GameDB00.GetDealItemList` | 로그인 적재 | 복구(RC627_ 표 조회), 표 0행 | |
| `SetQuestReward_DealClient` | 딜 퀘스트 | 복구(15차 통과) | |
| `GetTrunkItem`, `MoveDealInventoryItem`, `MergeDealInventoryItem`, `ReplaceDealInventoryItem` | 트렁크 | 19차 재작성(2026-11-26 02:19) | 실기 미검증(구입이 막혀서) |
| 시세 | `dealEvent.xml`(기동 `0x6D9AB0` l.578~) + `sub_6DB970`(정의 가격) | 프로시저 없음 | `GetDealItemList` 3행뿐이라 9종 가격 0 |

`BuyDealItem`·`SellDealItem` 본문은 계약(`contracts-part4` 402·403: 인자 순서, RETURN 0 필수, 결과셋 없음)대로 sql-impl이 새로 써야 한다: 트렁크(`@CarInventoryIDX`=type 2) 칸에 `RC_GetInventoryItem` 행 추가·`@Stacking` 합치기, `CharacterMoney -= @Price`, 구입 딜러·가격 저장(판매 때 `@BuyDealClientID`/`@BuyPrice` OUT으로 돌려줄 표 필요, 예 `RC627_DealPurchase(InventoryItemIDX, BuyDealClientID, BuyPrice)`), 돈 부족 → 0이 아닌 값(어느 값이 1347을 피하는지는 U-4 확인 후). 이 명세의 범위 밖이므로 별도 명세로 넘긴다.

### 2.6 검증
1. 1.4 UPDATE 후(바깥 필드) 딜러 1677 좌표로 텔레포트 → `PqDealBuyItem` → 끊기지 않고 `PrDealBuyItem{result 1}`(스텁이므로)이면 칸 검사 통과 확인. 끊기면 아래 3번.
2. 2.4 적용 후 기동 로그에서 딜러 72개 적재 확인, 경계 상점 2050 근처(이웃 칸 `0x7F80` 쪽, y > -512) 플레이어로 같은 시험.
3. 가를 관찰: GS `0x6E55A2`(1256 분기)에 DLL 진단 로그 또는 디버거로 `*( *(session+0xAE0)+0x60 )`(플레이어 필드 코드)와 딜러 ID를 기록. 바깥 필드에서 텔레포트(450 m 단위)만 했을 때 이 값이 상점 칸으로 바뀌는지가 `미확인`이다. 18차 g1에서는 여러 칸을 텔레포트로 건넜는데 `PqEnterField`가 0건이었다(`실기 기록`). 값이 로그인 필드로 고정돼 있으면 하니스는 상점 칸까지 실제 주행해야 하거나, 서버가 위치 패킷에서 칸을 갱신하는 경로를 찾아야 한다.

---

## 3. 일련번호 이동 게이트의 창고 분류

### 3.1 결론
게이트(`h_invmove.cpp` `move_serial_gate`)는 580 검사기 `0x535D70`과 같은 분류를 하고 있고, **정상 클라의 창고 넣기는 게이트를 통과한다**(추론, 근거 강함). 하니스가 쓴 `100001991`은 창고가 아니라 type 3 인벤토리라 거절된 것이다. DLL 수정 불필요. 하니스·명세의 창고 ID를 고친다.

### 3.2 580: 인벤토리 종류 → 세션 칸 → 검사기 코드 (`정적 확인`)
`GS 0x532240`(this = session+0xAE0, `GetCarInventoryList(@CharacterID, @CarIDX=GarageIDX)` 결과 열 2 tinyint 종류):
| DB InventoryType | 세션 칸 | 검사기 `0x535D70` 코드(`wire_invmove.h` 표기) | 12579 IDX(SELECT) |
| --- | --- | --- | --- |
| 2 garage | `this[1]` +0xAE4 | 2 | 100001990 |
| 3 (`RC627_CharacterWarehouse`) | `this[5]` +0xAF4 | **5** (목적지로는 허용 조합 없음, 출발지로는 garage로만) | 100001991 (85행 들어 있음) |
| 10~15 | `this[type−4]` = `this[6..11]` +0xAF8~ | **4 창고** | 10 → 43908, 13 → 41334, 15 → 43972 (11·12·14 없음) |
| 1 장착 / 2 트렁크(차량) | `0x534590`에서 `this[17]`/`this[18]` | 1 / 3 | 36670 / 36674 |

- 창고 확장 아이템(종류 302~305 → type 11~14, 321 패키지 → 11~14 전부; `handlers-part2.md` 행 119 `AcceptGiftInventory`)과 KR 캐시 아이템명 `창고1(서비스)` 10944(301), `창고2~5`(10945~10947, 12023)가 type 10~15 = 창고 1~6임을 뒷받침한다(`추론`, 강함).
- 게이트 로그 `from 100001990 (code 5) ... to 100001991 (code 0)`: `move_codes`가 580의 버그(`0x535E57`, 목적지가 `this[5]`이면 **출발** 변수에 5를 씀)를 그대로 재현한 결과다. 출발 2가 5로 덮이고 목적지 0 → 조합표에 없음 → 거절. 일련번호 없는 경로(580 원래 검사)도 같은 요청을 거절한다(`정적 확인`). 반대로 `100001991 → garage`는 출발 5 → 목적지 2 허용이라 통과(19차 관찰과 일치).

### 3.3 627 클라의 창고 조작 (`정적 확인`, 클라 `pseudocode.ndjson.gz`)
- 넣기(창고 창에 놓기) `CL627 0x00BAA9E6`: 창고 창의 **6개 칸 창(`this[10..15]`)** 을 돌며 놓인 위치의 칸을 찾고, 출발이 garage(`dword_118E8DC+16`의 인벤토리와 같은 IDX)이거나 같은 창고일 때만 요청 객체(`sub_434726`, 76바이트 = `PqMoveInventoryItem`, 19차 명세 기준)를 만든다. 목적 IDX = 대상 칸 `+528`(칸 창이 들고 있는 인벤토리 IDX), 겹침이면 일련번호 목록을 채운다. 6개 칸 창 ↔ 580의 `this[6..11]` 6칸 → 목적지는 type 10~15 IDX, 코드 4.
- 꺼내기 `CL627 0x00AC4DD1`: 별도 요청(`sub_434B7C`, 68바이트 = `PqDrawStorageItem`, 처리기 `GS 0x561BB0`, 수수료). 게이트와 무관(일련번호 이동 경로가 아님).
- 창고 창 열기: 인벤토리 창 "창고1" → "마을의 [내 차고]에서만 열 수 있습니다"(19차 화면). 어느 건물/스테이지에서 열리는지와 여는 패킷은 이번에 읽지 못했다(`미확인`).

### 3.4 판정표
| 정상 클라 조작 | 요청 | 게이트 코드 | 결과 |
| --- | --- | --- | --- |
| garage → 창고 n (일련번호 있음/없음) | `PqMoveInventoryItem` to = type 10~15 | 2 → 4 | 통과 |
| 창고 n ↔ 창고 m / 같은 창고 겹치기 | 같음 | 4 → 4 | 통과 |
| 창고 → garage | `PqDrawStorageItem` | 게이트 안 탐 | – |
| (하니스) garage → 100001991 | to = type 3 | 5(덮임) → 0 | 거절(580과 동일) |

### 3.5 수정안
1. DLL(`h_invmove.cpp`, `wire_invmove.h`): 코드 변경 없음. 로그 문구의 "5 box"를 "5 type-3 inventory (session +0xAF4, take-out only)"로 바꾸는 것은 선택.
2. 하니스(verifier): 창고 시험의 목적 IDX를 `GetCarInventoryList` 결과의 type 10 행(12579: **43908**)으로. 시험 4번 기대값: garage → 43908 결과 1, `passes the gate`(code 2 → 4).
3. 명세 정정: `inventory-move-failures.md` 4절 5번·`native-round17-saber-unequip-gate.md` 3절 4번의 "창고"는 type 10~15다. `char610-forced-logout.md`·`GetCarInventoryList` 주석의 "warehouse (type 3)"은 "type 3 inventory"로 정정(동작 변경 없음).
4. 부수 발견: 19차 트렁크 정리로 옮긴 행 중 일부가 `100001991`(type 3)에 들어갔을 수 있다(현재 85행). 이 인벤토리를 627 클라가 어떤 창으로 보여 주는지 `미확인`. 플레이어가 꺼낼 수 없는 칸이면 garage/창고1(43908)로 옮겨야 한다. 이동 시각 기록이 없어 어느 행이 옮겨진 것인지 SELECT로는 가를 수 없다.

### 3.6 검증
1. 창고 창을 연 상태에서 garage 아이템을 창고1 칸에 놓기 → 클라 송신 `PqMoveInventoryItem` +0x38(to) = 43908, 결과 1, GS 로그 `passes the gate`(to code 4) 또는 일련번호 없는 경로.
2. 창고에서 꺼내기 → `PqDrawStorageItem` 송신, 수수료 차감.
3. 정상 조작 중 `refused` 로그 0건.

---

## 4. 남은 불확실성 (영향 큰 순)
1. 바깥 필드에서 텔레포트만으로 `UserInfo+96`이 상점 칸으로 바뀌는지(2.6-3). 안 바뀌면 딜러 시험 방식 자체를 바꿔야 한다.
2. `BuyDealItem` `@Result` ≠ 0 일 때 1347 ForcedLogOut인지 응답 1인지(U-4). 스텁 상태로 1.4 실기를 하면 이것도 함께 갈린다.
3. 12579가 4100 마을로 들어간 계기(A1a 471~506 s의 `PqOpenExteriorCell` 5회·`PqChangeStage`). 하니스가 같은 일을 다시 일으키지 않게 하려면 필요.
4. `GetDealItemList` 열 6~8, `GetDealShopList` 열 7·8, `GetDealItemReward`의 원래 의미(원본 데이터 없음).
5. type 3 인벤토리(`100001991`)의 627 클라 표시 위치.

## 5. 근거 파일
- 580 GS 의사코드: `580server2\evidence\GameServer\pseudocode.ndjson.gz` — `0x532240`, `0x534590`, `0x535D70`, `0x6E5300`, `0x5A8030`, `0x6D9AB0`, `0x7464E0`/`0x7462E0`/`0x73EC50`/`0x73F550`. 바이트: `580server\GS\GameServer.exe` `0x6E559E..0x6E55A6`.
- 627 클라: `627-original-analysis\evidence\Raycity627KR-recovered\pseudocode.ndjson.gz` — `0x00BAA9E6`, `0x00AC4DD1`.
- 실기 로그: `native-stage18-g1\`, `native-stage19-A1a\`, `-E1\`, `-E4\`, `-E6\` (`client-a.ndjson`), `server\GameServer\log\user_0001.log`.
- 문서: `analysis-v2\10-server580\GameServer\db\contracts-part4.md` 396~403, `contracts-part1.md`(StartPos_FieldCode → +96), `handler-details\handlers-part3.md` 행 257·268·271~275, `handlers-part2.md` 행 119, `analysis-v2\20-client627\data-cache\cache-rows\data02.map.obj_at_DealClientDef.csv`.
