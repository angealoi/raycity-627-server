# 25차 실기 결함·이상 명세 (round25-defects)

작성 2026-11-26. 근거 = `verify-20261125/native-stage25-live.md`, 이벤트 `native-stage25-*`, 패킷 `verify-20261125/s25/*.json`, GS 로그 `server/GameServer/log/user_0001.log`, DB SELECT(`verify-20261125/q.sh`, 읽기 전용 `GetInventoryItem` 실행 포함, 쓰기 없음), 580 GS·MA 의사코드(`580server2/evidence/<모듈>/pseudocode.ndjson.gz`), 원본 `580server/GS/GameServer.exe`·`580server/MA/MessengerAgent.exe` 바이트, 627 KR 클라 의사코드(`627-original-analysis/evidence/Raycity627KR-recovered/pseudocode.ndjson.gz`), KR 캐시 행(`analysis-v2/20-client627/data-cache/cache-rows`).
서버·클라 기동, DB 쓰기, IDA 쓰기는 하지 않았다.
표기: **정적 확인** / **실기 확인** / **DB 확인** / **추론** / **미확인**.

## 0. 기존 문서와 다른 결론 (먼저 읽을 것)
1. **16차 결함 4의 원인 해석이 틀렸다.** 16차 보고는 "레전드 차가 다른 차의 장착 인벤토리(41335)를 공유해서 1836으로 끊긴다"고 적었다. 실제 원인은 공유가 아니다. 41335 안에 **아이템 정의가 없는 ItemID 3** 행이 들어 있어서다. 580 GS의 인벤토리 적재 함수 `0x530F80`은 같은 캐릭터의 인벤토리를 여러 차가 가리키는지 보지 않는다. 정의 없는 아이템이 하나라도 있으면 적재 전체를 실패로 돌린다(1절, 정적 확인). 16차에 새 빈 인벤토리를 붙이자 해결된 것도 이 설명과 맞는다. 의사코드를 직접 읽은 근거라서 16차 보고보다 강하다.
2. **"새 캐릭터 시작 차 트렁크 0"(2절)과 "정의 없는 페인트"(1절)는 서버나 클라가 만든 결함이 아니다. 시험 하니스가 주입한 패킷 값 때문이다.** `newchar.py`·`s6newchar.py`·`s7newchar.py`가 `u8(36, 0)`, `f32(40, 0.0)`을 보냈다. `gift-test.py`(vfycar8)와 `acq-test.py`(vfyacq)는 페인트로 `3`을 보냈다. `native-stage4-d1/cmd08.py`(cashcar1)는 본문이 모자란 `PqBuyCar`를 보냈다. 실제 627 UI로 만든 12585 `한글레이서`의 시작 차 34085는 트렁크 3, 연료 100, 페인트 3610이다(DB 확인). 그래도 서버 쪽 방어는 넣는다(아래 수정안).
3. **길드 스킬 강화의 결과 코드는 580과 627이 한 칸씩 다르다.** 627 클라는 6 = "획득한 스킬입니다", 7 = 강화 성공이다. 580 GS·MA는 6 = 성공, 7 = 실패를 보낸다. 그래서 16차 T19 "차량 스킬 강화 결과 6 통과"도 패킷만 맞았을 뿐, 화면에는 같은 실패 팝업이 떴을 것이다(추론).

---

## 1. (높음) 마을 "내 차고" 진입 시 12579 ForcedLogOut 1836

### 결론
차고에 들어가면 클라가 차 13대 각각에 대해 `PqGetCarInfo`(인벤토리 포함 플래그 켬)를 보낸다. 12579의 차 4대(36407, 36409, 36410, 36416)는 장착 인벤토리 칸 24~26에 아이템 정의가 없는 ItemID(3, 1153630216)를 들고 있다. GS는 이 차들의 인벤토리 적재에 실패하고 `ClientTcpCommunicator.cpp(1836)`로 접속을 끊는다. 판정은 **데이터**다(시험 하니스가 주입해 만든 차). 같은 상태인 차는 DB 전체에서 이 4대(12행)뿐이다. 다만 다른 원인으로 같은 1836 줄에 닿는 이관 차량이 10대 더 있다(1.5).

### 1.1 580 GS 경로 (정적 확인)
| 단계 | 주소 | 내용 |
| --- | --- | --- |
| 핸들러 | `GS 0x00557490` PqGetCarInfo | 본문 `+20 u32 cid`, `+24 u32 carIdx`, `+28 u8 인벤토리 포함`. `0x0052FBF0`(GetCarInfo 등)의 결과가 null이면 1826. `+28 ≠ 0`이면 `0x00530F80(session+2784, cid, CarInfo+28 = LastEquipInventoryIDX)`를 부른다(호출 `0x00557656`). 결과(PrGetCarInfo +24)가 null이면 `0x005A8960(…, 1836)`(호출 `0x0055770A`) |
| 인벤토리 적재 | `GS 0x00530F80` | `GetInventoryItem`(`DbSpGetInventoryItem`, 생성자 `0x00542160`)을 실행한다. (a) 실행 실패 또는 `@Result ≠ 0`이면 로그 `DbSpGetInventoryItem Error` 후 null. (b) **행마다 ItemID(+24)로 아이템 정의를 찾고(`0x00483610`, 호출 `0x005314D9`), 없으면 로그 없이 null.** (c) 종류 11~14에서 서비스 아이템 적재(`0x005305C0`)가 실패하면 null. 같은 인벤토리를 여러 차가 가리키는지는 보지 않는다 |
| 정의 집합 | `GetItemList`(GameDefinition) = `RC_GetItemList` 전 행 | GS가 기동할 때 적재한다(contracts-part1 16). DB 확인: 정의는 `RC_GetItemList` 전 행이다 |

실기 대조(실기 확인): 25차 A1 이벤트의 643.304 s에 `PqGetCarInfo` 13개가 나가고, `PrGetCarInfo` 1개가 들어오고, 643.318 s에 끊긴다. `user_0001.log` 20261126-065323 1836, 같은 시각 `db_*.log`에 오류 없음, `DbSpGetInventoryItem Error` 0건. 이것은 DB 실패 (a)가 아니라 (b)와 맞는다. `GetCarList`는 `ORDER BY CarIDX`이므로 두 번째 요청이 36407이다. 첫 차 34079는 통과하고 둘째에서 끊긴 것과 맞는다. 클라가 목록 순서대로 보낸다는 것은 추론이다.

### 1.2 12579 차 13대 대조 (DB 확인. `GetInventoryItem`은 쓰기가 없는 프로시저라 그대로 실행함)
| CarIDX | CarID | 이름 | 장착 inv | 장착 행 | 정의 없는 행 | 판정 |
| --- | --- | --- | --- | --- | --- | --- |
| 34079 | 182 | Thousand | 36670 | 27 | 0 | 통과 |
| 36407 | 14 | vfycar8 | 41335 | 3 (칸 24~26 = ItemID 3) | 3 | **실패** (gift-test.py가 페인트 3을 주입) |
| 36409 | 102 | vfyacq | 41340 | 3 (칸 24~26 = 3) | 3 | **실패** (acq-test.py) |
| 36410 | 802 | cashcar1 | 41342 | 3 (칸 24~26 = 1153630216 = 0x44C30008, 실수 비트로 보임) | 3 | **실패** (cmd08.py가 본문이 모자란 PqBuyCar를 보냄. 트렁크 7, 연료 149.49도 쓰레기 값) |
| 36416 | 802 | cashcar2 | 41353 | 3 (칸 24~26 = 3) | 3 | **실패** |
| 36487~36491 | 2001~2005 | s14leg1~5 | 43955~43959 | 0 | 0 | 통과 |
| 36492~36494 | 2007~2009 | s18leg* | 43966~43968 | 0 | 0 | 통과(18차 차량은 원인 아님) |

`RC_CarInfo.PaintID_0..2`도 같은 값(3, 1153630216)이다. `GetCarInfo`는 PaintID를 돌려주지 않으므로 끊김과는 무관하다. 정리 대상으로만 본다. 12669(차 1대 36408)는 장착 행 중 정의 없는 것이 0개라 정상이다.

### 1.3 DB 전체에서 같은 상태인 것 (DB 확인)
- 정의 없는 ItemID를 가진 인벤토리 행: **12행 = 12579의 위 4대뿐**(종류 1). 이관 캐릭터 중에는 0행이다.
- 정의 없는 `PaintID_0`: 12대(위 4대 포함). 끊김과는 무관하다.
- 1.5의 다른 원인: `LastEquipInventoryIDX = 0`인 이관 차 10대.

### 1.4 수정안
**SQL A: 데이터 정리 (sql-impl, 한 번 실행, 백업 포함)**
```sql
-- 백업
SELECT G.* INTO dbo.RC627_Bak_r25_UndefinedItemRows
  FROM dbo.RC_GetInventoryItem AS G
 WHERE NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id = G.ItemID);
SELECT CarIDX, PaintID_0, PaintID_1, PaintID_2 INTO dbo.RC627_Bak_r25_CarPaint
  FROM dbo.RC_CarInfo AS C
 WHERE EXISTS (SELECT 1 FROM (VALUES (C.PaintID_0),(C.PaintID_1),(C.PaintID_2)) P(v)
                WHERE P.v <> 0 AND NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList D WHERE D.id = P.v AND D.type = 101));
-- 정리 (기대 12행 / 12대)
DELETE G FROM dbo.RC_GetInventoryItem AS G JOIN dbo.RC627_Bak_r25_UndefinedItemRows AS B ON B.InventoryItemIDX = G.InventoryItemIDX;
UPDATE C SET
  PaintID_0 = CASE WHEN EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList D WHERE D.id = C.PaintID_0 AND D.type = 101) THEN C.PaintID_0 ELSE 0 END,
  PaintID_1 = CASE WHEN EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList D WHERE D.id = C.PaintID_1 AND D.type = 101) THEN C.PaintID_1 ELSE 0 END,
  PaintID_2 = CASE WHEN EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList D WHERE D.id = C.PaintID_2 AND D.type = 101) THEN C.PaintID_2 ELSE 0 END
FROM dbo.RC_CarInfo AS C JOIN dbo.RC627_Bak_r25_CarPaint AS B ON B.CarIDX = C.CarIDX;
```
36410의 `CarInventorySize = 7`과 `FuelQuantity = 149.49`도 쓰레기 값이다. 7은 3으로 바꾸고(2절 규칙), 연료는 그대로 둔다(무해).

**SQL B: 방어 (sql-impl, 재발 방지, 권고)**
- `GetInventoryItem`: 지금의 칸 범위 규칙("칸 ≥ Max인 행은 남기되 세지도 보내지도 않는다")과 같은 방식으로, `GameDefinition.dbo.RC_GetItemList`에 없는 ItemID 행도 세지 않고 보내지 않는다. `@CurrentInventorySize`의 COUNT와 결과셋 두 곳 모두 `JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id = G.ItemID`로 바꾼다. 계약(OUT 4개, 결과셋 11열 순서)은 바꾸지 않는다. 근거: GS는 정의 없는 행 하나 때문에 인벤토리 전체를 버리고 접속을 끊는다(1.1 (b)). 정의 집합은 GS가 기동할 때 읽은 `RC_GetItemList`와 같다.
- 차 생성 프로시저(`BuyCar`, `AcceptItemCar`, `AcceptGiftCashCar`)의 부품·페인트 INSERT: `WHERE P.ItemID > 0` 대신 정의가 있는 것만 넣는다(`AND EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList D WHERE D.id = P.ItemID)`. 페인트 24~26은 `D.type = 101`). `RC_CarInfo.PaintID_x`도 같은 조건으로 0으로 바꿔 저장한다. `RC627_InitializeEquippedPaint`는 이미 이렇게 하고 있다(DB 확인).

**어댑터/DLL**: 바꿀 것 없음. 대안으로 `0x005314D9`의 정의 없음 분기를 "행 건너뛰기"로 바꿀 수 있지만 권하지 않는다. 580 규칙을 바꾸는 것이고 SQL B로 충분하다.

### 1.5 추가 발견: `LastEquipInventoryIDX = 0`인 이관 차 10대 (DB 확인)
CarIDX 12578(캐릭터 724), 12736(759), 12743·12744(197), 12745(762), 12750(764), 12792(777), 24624(11080), 24852(11157), 33670(12534). 이 차들은 `0x530F80`이 `GetInventoryItem(cid, 0)`을 실행하고, 프로시저가 `THROW 50033`을 던져 실행이 실패한다. 그러면 (a) 경로로 null이 되어 차고에서 같은 1836, `PqGetCarInfoList`에서는 1870/1877이 난다(정적 확인 + 추론: THROW가 `0x764300` 실패로 이어짐). 이 중 4대(12736, 12750, 12792, 24852)는 캐릭터의 `LastUseCarIDX`다.
백필(sql-impl, 백업 후): 차마다 `RC_CarInventoryList(CharacterID, CarIDX, 1)` 행을 만들고 `LastEquipInventoryIDX`를 그 행으로 바꾼다(`s16legfix.sql`과 같은 방식). 이미 그 차의 종류 1 행이 있으면 그 행을 쓴다(12578, 12736, 12792는 inv 행이 1개 있음 → 종류를 먼저 확인).

### 1.6 검증
- SQL A 뒤 12579로 마을 (175,115)에서 Enter. 기대: `PrGetCarInfo` 13개 수신, 차고 창, `user_0001.log`에 1836 없음.
- SQL B 뒤, 시험 행(정의 없는 ItemID 99999999)을 34079 장착 칸 40에 넣고 차고 진입. 기대: 끊기지 않고 그 행이 숨겨짐. 시험 뒤 행 삭제.
- 1.5 백필 뒤: 캐릭터 197로 로그인해 차고 진입(차 8대).

---

## 2. 새 캐릭터 시작 차 트렁크 크기 0

### 결론
**판정: 시험 절차(하니스).** 580에서 트렁크 크기는 클라가 보내는 값이 그대로 DB로 간다. 크기 0인 차 2대(12687의 36417, 12690의 36420)와 이미 3으로 고친 12669의 36408은 모두 하니스가 `PqNewCharacter`에 `u8(36, 0), f32(40, 0.0)`을 넣어 주입해 만든 것이다. 실제 627 UI로 만든 12585의 시작 차는 3/100.0이다. 그래도 서버에서 0을 3으로 바로잡는 방어를 넣는다.

### 2.1 출처 (정적 확인)
| 경로 | 트렁크 크기 | 연료 | 근거 |
| --- | --- | --- | --- |
| PqNewCharacter → `AddCharacter` | 패킷 `+36 u8` | `+40 f32` | GS `0x00558480`(handlers-part1 행 54, contracts-part2 AddCharacter 67/68) |
| PqBuyCar → `BuyCar`/`*_BuyCashCar` | 패킷 `+36 u8`(NY는 +0x24) | `+40 f32` | GS `0x0060D820`, contracts-part4 316 |
| PqAcceptGiftCar → `AcceptGiftCashCar` | 패킷 `+40 u8` | `+44 f32` | handlers-part2 251/258 |
| PqAcquireCar(아이템 차) → `AcceptItemCar` | 패킷 값(이름으로 추론) | | contracts-part3 1551 |
| 차량 정의 | GameDefinition에 트렁크 열 없음(round21 1절), KR 캐시 `StockCarDef` 원소에도 트렁크로 보이는 열 없음(`u16 +4 CarID, +6, +8, u32×48, u16 +204`) | | 정적 확인 |

627 클라가 이 값을 채우는 곳(정적 확인): `CL 0x00D0C068`(PqNewCharacter 생성)이 `+36 = 인자 a7`, `+40 = a9`를 쓴다. 호출 `CL 0x007201E1`은 a7에 UI 객체 `+442` 바이트, a9에 `+444` float를 넘긴다. `+442`를 쓰는 곳은 의사코드에서 찾지 못했다(미확인. 구조체 복사로 추정). 실제 값은 DB로 확인했다: 12585 `한글레이서`(kr-input-e2e, 실제 UI 입력)의 34085 = 3 / 100.0 / 페인트 3610. 12585의 36485(UI 캐시 구입, 802) = 3.

### 2.2 분포 (DB 확인, `SELECT CarInventorySize, COUNT(*) FROM RC_CarInfo`)
| 크기 | 대수 | 내용 |
| --- | --- | --- |
| 3 | 13,886 | 이관 차 전부, UI로 만든 차, 12669 36408(25차에 0 → 3) |
| 7 | 1 | 36410 cashcar1(본문이 모자란 주입, 쓰레기 값) |
| 0 | 2 | 36417(12687), 36420(12690). 둘 다 하니스 주입 |
결론: KR의 기본 트렁크는 모든 차종 3칸이다(추론, 강함). 늘어나는 경로는 퀘스트 보상 `SetQuestReward_InventorySize`뿐이다. 차종별 값 표는 필요 없다.

### 2.3 수정안
**SQL (sql-impl)**
- 규칙(임의, 문서화): 생성·구입·지급 때 들어온 `@CarInventorySize`가 0 또는 NULL이면 3으로 저장한다. 3 초과(7 등)는 3으로 내린다. 기본 크기는 늘 3이고, 늘리는 것은 퀘스트 보상만 한다. `@CarFuelQuantity`가 0 이하이면 100.0으로 저장한다(UI 값 100과 같게).
  - 고칠 곳: `AddCharacter`(`character-creation-body.sql`의 `RC_CarInfo` INSERT), `BuyCar`(모든 `*_BuyCashCar`, `SetUseCoupon`이 이것을 부름), `AcceptItemCar`, `AcceptGiftCashCar`. 뒤의 세 개는 `IF @CarInventorySize>0` 조건으로 트렁크(종류 2) 행을 건너뛰고 있다. 바로잡은 값을 쓰면 트렁크 행이 항상 생긴다.
- 백필(백업 `SELECT CarIDX, CarInventorySize INTO dbo.RC627_Bak_r25_TrunkSize ...` 후):
  `UPDATE dbo.RC_CarInfo SET CarInventorySize = 3 WHERE CarInventorySize = 0 OR CarIDX = 36410;`(기대 3행)
- 추가 발견(DB 확인): 차 13,871대(캐릭터 2,493명)에 트렁크(종류 2) `RC_CarInventoryList` 행이 없다. 예를 들어 12561의 33833은 종류 1만 있다. 이관 캐릭터는 무역품을 살 트렁크가 없을 가능성이 높다(미확인: 트렁크 행이 없을 때 GS `PqDealBuyItem`의 동작은 읽지 않았다). 권고: `GetCarInventoryList`에서 `@CarIDX`가 차일 때 종류 2 행이 없으면 만든다. 종류 10과 창고에 쓰는 지연 생성과 같은 방식이고, `UPDLOCK, HOLDLOCK`으로 감싼다.

**하니스(verifier 소유 파일)**: `verify-20261125/newchar.py`, `s6newchar.py`, `s7newchar.py`의 `u8(36, 0), f32(40, 0.0)`을 `u8(36, 3), f32(40, 100.0)`으로, 페인트 칸 24~26을 3610으로 바꾼다. `gift-test*.py`·`acq-test.py`의 페인트 `3`은 3610으로 바꾼다.

### 2.4 검증
새 계정에서 **실제 UI**로 캐릭터를 만든다. DB에서 `CarInventorySize = 3`, 종류 2 행 있음, 연료 100. LG텔레콤에서 무역품 구입 → `PrDealBuyItem` 결과 0. 주입 경로로 0을 보내도 DB가 3인지 확인한다.

---

## 3. 길드 스킬 강화 성공 뒤 "스킬 배우기 실패 / 획득한 스킬입니다"

### 결론
**판정: 서버(결과 코드 번호 차이).** 627 클라는 `PrImproveSkill +22`의 7을 강화 성공으로 본다. 580 MA·GS는 성공에 6을 보낸다. 627에서 6은 "획득한 스킬입니다"(`stLearnedSkill`)이고, 제목은 6 이하일 때 `wrAcquireSkill` + `wrFail` = "스킬 배우기 실패"가 된다. 25차 패킷 `PrImproveSkill` words[0] = 0x00060002 = (레벨 2, 코드 6)과 정확히 맞는다.

### 3.1 레이아웃 (PrImproveSkill 0x298105A3, 580·627 같음)
| 필드 | 타입·폭 | 580 MA | 580 GS | 627 클라 | 근거 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| +20 | u16 | `@RetImproveLevel`(길드 스킬 새 레벨) | `@RetImprovePoint` | 코드 7일 때만 `[mgr+280]+20`에 저장(`0x4B5A4C`) | MA `0x00481D20`, GS `0x006533D0`, CL `0x0057E071` | 확인 |
| +22 | u8 결과 | 기본 7, 스킬 없음 4, 직위 < 0xFE 8, GP 부족 9, 성공 = `0x495A80`의 반환(찾지 못하면 7, 그 외 성공 6) | 4 잘못된 스킬, 6 성공, 7 실패 | 0 습득됨, 1 돈, 2 레벨, 3 스킬 레벨, 4 잘못된 스킬, 5 습득 실패, **6 이미 획득**, **7 강화 성공**, 8 강화 실패, 9 `stNoPower`, 10 `stShowMeTheGP` | CL `0x00BA034F`(코드 → 문구 switch), `0x0057E071`(`== 7`일 때만 값 반영·UI 갱신) | 확인 |

번호 대응(580 → 627): 4 → 4, **6 → 7, 7 → 8, 8 → 9, 9 → 10**. 0~3, 5는 서버가 보내지 않는다. 627 클라의 9·10 문구(직위 없음, GP 부족)가 MA 8·9의 의미와 맞는다. 그러므로 627에 "6 = 이미 획득"이 끼어들어 뒤 번호가 하나씩 밀린 것으로 본다(추론, 강함. 590 클라 표와 직접 대조하지 않음).

### 3.2 메울 위치: DLL (adapter-impl)
- **MA**: `MA 0x00422320`(PrImproveSkill write, 이 패킷 전용, 프롤로그 `55 8B EC 83 EC 08`)를 디투어한다. 원래 함수를 부르기 전에 `this+22` 바이트를 표(4 → 4, 6 → 7, 7 → 8, 8 → 9, 9 → 10, 그 밖은 그대로)로 바꾸고, 부른 뒤 되돌린다. 위치: `native627/src/ma/`. 스위치 `[features] improve_skill_codes`(기본 on).
- **GS**: `GS 0x00435400`(PrImproveSkill write, 전용, 프롤로그 같음)에 같은 디투어를 건다. 위치: `native627/src/gs/h_resultcodes.cpp`. 차량 스킬 강화(`0x006533D0`)가 보내는 6과 7도 같은 문제다.
- SQL: 없음.

### 3.3 부수 효과 (미확인)
코드 7이면 클라가 `+20`을 `[스킬관리자+280]+20`에 저장한다. GS 경로에서는 차량 강화 포인트라 맞다. MA 경로에서는 길드 스킬의 새 레벨(2, 3 …)이 같은 칸에 들어간다. 그 칸이 강화 포인트 표시라면 길드 강화 뒤 차량 강화 포인트 표시가 잠깐 틀릴 수 있다. 실기에서 볼 것: 길드 강화 직후 K 창 차량 탭의 강화 포인트, 재로그인 뒤 값.

### 3.4 검증
1. 길드 버프 강화 1회 → 팝업 "강화 성공"(`stSucceedToImproveSkill`, 제목 `wrImproveSkill`), rx `PrImproveSkill` +22 = 7, MA 로그에 6 → 7 변환 줄.
2. K 창 차량 501 강화 → +22 = 7, 성공 팝업, `PcUpdateCarSkill`·`PcUpdateSkillPoint`.
3. GP 부족 길드에서 강화 → +22 = 10, "GP" 문구.

---

## 4. 캐시 상점 VIP 탭 상품 0개

### 결론
**판정: 데이터(KR 원본에 VIP 상품이 없음).** 클라는 `VIPSystem` 키가 켜져 있으면 VIP 탭을 **항상** 만들고, 범주 412의 상품을 넣는다. KR 캐시와 서버 상품 DB 모두에 범주 412 상품이 0개다. VIP 카드 20071·20072를 파는 상품도 없다.

### 4.1 근거
| 항목 | 내용 | 상태 |
| --- | --- | --- |
| 탭 구성 | `CL 0x00C3C99C`: `VIPSystem` → `sub_C4B378(412, "wdVIP")`(상품 수 검사 없음). 잡화 = 범주 {406, 401, 402, 403}, 캡슐 405·411(상품이 있을 때만), 인벤 {301, 302, 303}, 엠블럼 `EquipEmblem` → 410, 황소 404 | 정적 확인(탭 번호). 탭 안 목록이 `StockDef.w28 == 범주`로 걸러진다는 것은 추론(엠블럼 410의 10건이 이 탭에 나온 것과 맞음) |
| KR 캐시 08 `StockDef.w28` | 410 = 10, 411 = 26, **412 = 0** | DB/캐시 확인 |
| 서버 상품 `RC627_StockStageProduct.StockType` | 410 = 10, 411 = 26, **412 = 0** (GS가 이것으로 캐시 08을 만들어 보냄, D01 `stock_cache`) | DB 확인 |
| 20071 `[VIP]골드카드`, 20072 `[VIP]프리미엄카드` | 아이템 정의는 있다(type 10). 이것을 주는 상품(`RC627_StockStageItem`, 캐시 triples)은 없다 | DB/캐시 확인 |

### 4.2 수정안 (sql-impl, 임의 규칙. 원본 데이터가 없음)
엠블럼 24180의 열 패턴을 복사해 VIP 상품 2개를 추가한다. StockID는 기존 최대 27698보다 큰 값을 쓴다.
```sql
INSERT GameDefinition.dbo.RC627_StockStageProduct
 (StockID, StockType, StockName, Description, ReleaseType, ReleaseBegin, ReleaseEnd, MoneyType, BasePrice, DiscountPrice,
  ResolvedStockParam, ShopCode, ReleaseFlag, StockParam, QuestID, Label1, Label2, Label3)
VALUES
 (27701, 412, N'[VIP]골드카드', N'…', 0, '19000101', '20790606 23:59', 2, 3000, 0, 627701, 0, 1, 627701, 0, '', '', ''),
 (27702, 412, N'[VIP]프리미엄카드', N'…', 0, '19000101', '20790606 23:59', 2, 6000, 0, 627702, 0, 1, 627702, 0, '', '', '');
INSERT GameDefinition.dbo.RC627_StockStageItem (StockID, Position, ItemID, Quantity, Duration, HasDefinition)
VALUES (27701, 0, 20071, 1, 30, 1), (27702, 0, 20072, 1, 30, 1);
```
- 가격과 기간(30일)은 임의다. MoneyType 2(캐시), ReleaseFlag 1, StockParam은 고유한 0이 아닌 값이다(출시된 상품 157건 중 120건이 고유 값을 씀). 이름과 설명은 `RC627_KoreanStockText`에도 넣는다(GetStock*가 이 표를 쓴다면).
- 반영하려면 GS를 다시 띄워야 한다(캐시 08은 기동할 때 만든다). 클라는 해시가 다르면 갱신본을 받는다.

### 4.3 검증
GS 재기동 → 캐시샵 → VIP 탭에 2종 표시 → 캐시를 충전한 캐릭터로 구입 → `PrBuyStock` 성공, 인벤토리에 20071. 엠블럼·잡화 탭 개수가 그대로인지 회귀 확인.

---

## 5. 확성기 (채팅 종류 목록에 없음)

### 결론
**판정: 클라 사양 + 시험 절차.** 627 클라는 확성기를 채팅 종류 콤보에 넣지 않는다. 확성기를 쓰는 길은 두 가지다. (1) 인벤토리에서 확성기 아이템을 더블클릭(아이템 사용). (2) 채팅 입력 중 **Alt+H**. 둘 다 "확성기로 하고 싶은 말을 입력하세요" 창을 연다. 12579의 11154 ×3(차고 칸 29, 종류 7)은 조건에 맞는다. 서버 처리기도 있다.

### 5.1 근거 (정적 확인)
| 항목 | 주소 | 내용 |
| --- | --- | --- |
| 확성기 창 | `CL 0x00A7295A` | 아이템 정의 `+22`(종류) → `0x00A73801`: 7 → 1(채널), 8 → 2(전체), 그 밖은 0(창 안 엶). 창 문구 `stTaltToShout`, 창 안 콤보 `ChangeMicType`이 보유 종류 1·2 사이를 고른다 |
| 보유 검사 | `CL 0x00A738B1` | 인벤토리 `dword_118E8DC`(행 64바이트) 안의 아이템 중 종류 7/8을 찾는다. 없으면 `stNoShout` "사용할 수 있는 확성기가 없습니다" |
| Alt+H | `CL 0x00A6D1D6` | 메시지 260(WM_SYSKEYDOWN), 키 'H'/'h', `lParam & 0x20000000`(Alt) → `sub_A7295A(255, 0)` |
| 아이템 사용 | `CL 0x007F5525` | 아이템 사용 분기에서 `sub_A7295A(셀(+532), 아이템)` |
| 레벨·콘텐츠 키 | 이 경로에는 없음 | 서버 쪽 사용 가능 검사 `GS 0x005AD530`은 읽지 않음(미확인) |
| 패킷 | `PqConfirmUseItemMic`(u32 seq, u8 셀, u32 ItemID) → `PrConfirmUseItemMic`(티켓, 종류, seq, 셀, ItemID) → 채팅 → `PcUseItemMic`(u32 티켓, u8 취소, u8, u32) | 580 GS `0x0059A630`, `0x0059ACE0`. 580과 627 레이아웃이 같다(diff-auto) |

`stTipTextItemSpeaker`(KR 문자열): "확성기 아이템을 사용해 … 외치기"와 "확성기 외치기는 채팅창 위에 표시". 즉 아이템 사용이 원래 UI다.

### 5.2 시험 절차 (verifier)
12579로 물품창 칸 29의 일반확성기(11154) 더블클릭 → 입력 창 → 문장 입력 → 확인. 기대: tx `PqConfirmUseItemMic{seq, 29, 11154}`, rx 티켓 ≠ 0 / 종류 1, 이어서 채팅 송신과 `PcUseItemMic`, `PcRemoveInvenItem`, DB 11154 3 → 2, 12585 화면 채팅창 위 표시. Alt+H로도 한 번 연다. 서버·SQL 수정은 실기 결과를 보고 정한다.

---

## 6. T-파츠(칸 47) 재장착을 클라가 보내지 않음

### 결론
**판정: 클라 사양(데이터대로 정상) + 시험 데이터.** 20620 "Vega의 데시벨"은 KR 클라 아이템 정의에서 CarID 161(Vega) 전용이다. 12579가 탄 차 34079는 CarID 182(speedray)라 클라가 장착을 막는다. 12579에게는 Vega 차가 없다.

### 6.1 근거
| 항목 | 값 | 상태 |
| --- | --- | --- |
| KR 캐시 04 `ItemDefEquip` 20620 | w22 = 130(T-파츠), **w70 = 161**(차종 제한), w78 = 3(EquipID), 설명 "Vega의 투명파츠세트(T-파츠)" | 캐시 확인. 20621 Oldmapsi → 160, 20968 Point → 175로 이름과 CarID가 맞으므로 w70 = 장착 가능 CarID(추론, 강함) |
| T-파츠 36종 중 차종 제한이 있는 것 | 34종. **182(speedray) 전용은 없음** | 캐시 확인 |
| 서버 정의 `RC_GetItemList.CarID` | 20620 포함 type 130 전부 0 | DB 확인: 서버에는 차종 제한이 없다(정의 동기화 차이. 서버가 장착을 막지 않음) |

### 6.2 조치
- 시험: Vega(161) 차를 12579에게 주고(테스트 데이터, `RC_CarInfo` + 종류 1·2 인벤토리, 1.4의 정의 조건 지킴) 그 차로 재장착하거나, 칸 47 시험을 해당 차종의 T-파츠로 바꾼다.
- 선택(sql-impl, 낮음): `RC_GetItemList.CarID`를 KR 캐시 w70과 맞춘다(type 130의 34건). 서버도 차종 제한을 알게 된다. 단 GS가 이 열로 장착을 막는지는 읽지 않았다(미확인).

---

## 7. 남은 불확실성 (영향 큰 순)
1. 3절 번호 대응 6 → 7 … 9 → 10의 근거는 627 표 하나와 의미 일치다. 590 클라 `0xBA034F` 상당 함수와 직접 대조하지 않았다. 실기 3.4의 1~3으로 확정한다.
2. 1.5 THROW → 실행 실패 → 1836 경로는 `0x764300`의 예외 처리를 읽지 않았다(추론). 캐릭터 197로 차고에 들어가 보면 갈린다.
3. 2.3 트렁크(종류 2) 행이 없는 이관 차 13,871대에서 무역품 구입이 막히는지(미확인). 12561 같은 이관 캐릭터로 LG텔레콤 구입을 시험한다.
4. 4절: VIP 탭 목록이 `w28 == 412`로 걸러진다는 것은 추론이다. 상품을 넣은 뒤 탭에 보이지 않으면 `CL 0x00C4B378`과 `sub_CC39D3`의 필터(출시 플래그·기간·MoneyType)를 읽어야 한다.
5. 627 UI의 PqNewCharacter `+36`(UI 객체 +442)을 쓰는 곳은 찾지 못했다. 실제 UI 값 3은 DB로 확인했다.
6. 5절: 서버의 확성기 사용 가능 검사 `0x005AD530`(레벨 등)은 읽지 않았다.
