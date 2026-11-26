# 캐릭터 610 선택 시 ForcedLogOut(ClientTcpCommunicator.cpp 2660) 원인과 수정 명세

작성 2026-11-25, re-analyst. 읽기 전용 분석(코드·DB 변경 없음, LocalDB SELECT만, 실행 없음).

## 1. 결론

캐릭터 610에는 창고(InventoryType 3) 인벤토리가 없다. 627용으로 만든 창고 테이블 `GameDB00.dbo.RC627_CharacterWarehouse`에는 627 캐릭터 생성 경로(`AddCharacter`)로 만든 캐릭터 5명의 행만 있고, 이관된 기존 캐릭터 2,563명에게는 행이 없다. 그래서 `GetCarInventoryList`가 type 3 행을 돌려주지 않고, 서버는 창고 IDX를 0으로 둔 채 `GetInventoryItem(610, 0)`을 호출한다. 이 프로시저가 `THROW 50033`으로 실패하면 PrSelectCharacter 조립 단계의 `v321[7] == 0` 검사에 걸려 2660행에서 강제 로그아웃된다.

- 고칠 곳은 SQL이다. DLL 패치는 필요 없다.
- 소지금, 차량 정의, 스킬, 빙고는 원인이 아니다.
- 같은 이유로 막히는 캐릭터는 **2,563명**이다(전체 2,568명 중 창고 행이 있는 5명만 통과). 그중 13명은 `GarageIDX = 0`이라는 별도 결함도 있다.

## 2. 증거 사슬

### 2.1 2660행 위치와 분기 조건 — 정적 확인

- 호출 위치: GS `0x0055C645`. 함수는 `0x0055B3A0`(이벤트 0x1F1F0003, 캐릭터 입장 처리)이고, 호출 대상은 ForcedLogOut `0x005A8960`이다(`analysis-v2\10-server580\GameServer\handler-details\forced-logout-lines.csv` 146행). 의사코드는 `580server2\evidence\GameServer\pseudocode.ndjson.gz`의 `0x0055B3A0`이며, 아래 줄 번호는 이 함수만 꺼낸 의사코드 기준이다.
- 조건: 2660 호출은 의사코드 714행 `if ( v321[6] != 0 && v321[7] != 0 )`의 else 쪽(1261~1265행)이다.
- `v321`은 `operator new(0x4C)` 뒤 `sub_41E840`으로 만든 **PrSelectCharacter** 객체다(vftable `PrSelectCharacter`).
  - `v321[6]`(+0x18): `sub_530F80(holder, cid, holder[1])`의 결과(679행).
  - `v321[7]`(+0x1C): `sub_530F80(holder, cid, holder[5])`의 결과(697행).
  - `holder`는 세션+0xAE0(`(int*)session + 696`)이다. `holder[1]`은 세션 dword 697, `holder[5]`는 세션 dword 701이다.
- `holder[1]`과 `holder[5]`는 `sub_532240`(GS `0x00532240`, 캐릭터 적재 `0x00532690`이 호출)에서 채운다. 이 함수는 `DbSpGetCarInventoryList`(`sub_542980`)의 결과 행을 돌면서 InventoryType에 따라 값을 넣는다.
  - type **2**: `holder[1] = InventoryIDX`
  - type **3**: `holder[5] = InventoryIDX`
  - type 10~15: `holder[type-4]`(holder[6..11])
  - 함수 첫머리에서 `holder[5] = 0`과 `holder[6..11] = 0`으로 초기화한다. 따라서 결과에 type 3 행이 없으면 `holder[5]`는 **0**으로 남는다.
- `sub_530F80`(GS `0x00530F80`)은 `DbSpGetInventoryItem(CharacterID, CarInventoryIDX)`를 실행한다. 실행이 실패하거나 오류 플래그가 서면 UserInfo 로그에 `DbSpGetInventoryItem Error - characterId[%d], CarInventoryIDX[%d]`를 남기고 null을 돌려준다. 아이템 행의 ItemID가 정의(`sub_483610`)에 없어도 null을 돌려준다.

### 2.2 실기 로그 대조 — 실기 확인(기존 로그를 다시 읽음, 새로 실행하지 않음)

로그 위치는 `WORK\server\GameServer\log\`이다.

| 시각 | 파일 | 내용 |
| --- | --- | --- |
| 20261125-214103 / 214411 | `db_0003.log` | `EXECUTE {rpc dbo.GetInventoryItem} @RETURN_VALUE 610 0 ...` → `HRESULT 0X80040E14`, Native Error **50033**, `The inventory does not belong to the selected character.` |
| 같은 시각 | `workmanager_0001.log` | `UserInfo ... DbSpGetInventoryItem Error - characterId[610], CarInventoryIDX[0]` |
| 같은 시각 | `user_0001.log` 573·574행 | `[ForcedLogOut:…] ClientTcpCommunicator.cpp(2660) [nid=775 aid=775 cid=610 …]` |

두 번의 시도마다 `GetInventoryItem` 오류가 한 건씩만 있고, 인자는 `CarInventoryIDX = 0`이다. 610의 `GarageIDX`는 100611이므로 0인 쪽은 `holder[1]`이 아니라 `holder[5]`(창고)다. 즉 `v321[7] == 0` 쪽으로 2660에 갔다(정적 사슬과 로그를 맞춰 본 결론).

`rc627_gs.log`에서 `time change queued` 다음에 `check title` 줄이 없는 것도 같은 지점에서 처리가 끊겼기 때문이다(추론).

### 2.3 입장 처리(`0x0055B3A0`) 순서와 각 단계의 강제 로그아웃 줄 — 정적 확인

1. 세션 캐릭터 ID(세션 dword 681)가 0이면 **2505**.
2. `0x532690`: 캐릭터를 적재한다(`GetCharacterInfo`, `GetCarInventoryList` → holder[1], holder[5], holder[6..11]). 실패하면 **2515**.
3. `0x534590(holder, *(char+92))`: 현재 차량을 적재한다(`GetCarInventoryList`를 차량 IDX로 호출). 실패하면 **2520**.
4. `0x53E1D0` 실패 → **2526**. `0x53D4D0(…, -1, 255)` 실패 → **2532**.
5. 필드 코드를 검사한다(`0x6920F0`). 실패하면 268533888로 고치기만 하고 로그아웃하지 않는다. 이어서 EnterGame 디버그 문자열을 남기고, 첫 설치 보너스(PcEventBonus)와 PcExpiredItem을 처리한다.
6. PrSelectCharacter를 조립한다.
   - [5]: 캐릭터
   - [6]: 차고 인벤토리(holder[1])
   - [7]: **창고 인벤토리(holder[5])**
   - [6]과 [7] 중 하나라도 null이면 **2660** ← 610은 여기서 끊긴다.
7. holder[6..11](type 10~15)마다 `sub_530F80`을 실행한다. null이면 **2680**. 첫 칸이면 `SetMaxInventorySize`(`0x534400`)를 호출한다.
8. 조립을 이어 간다.
   - [14]: 현재 차량
   - [15]: 그 차량 인벤토리(`car+28`)
   - [16]: `sub_531D90(session dword 714)`
   - [17]: 차급 표 조회 `sub_6C58B0(CarID, byte car+116 + 1)`
   - 이 중 하나라도 null이면 **2699**.
9. 이후 단계의 **2779**, **2815**를 지나면 패킷을 송신한다.

빙고 카드 목록 전송은 이 함수보다 앞선 단계(PqSelectCharacter 처리기 `0x0055A450` 이후)의 일이다. 클라이언트가 `PcSetBingoCardList`까지 받은 것과 모순되지 않는다(추론: 송신 순서를 실측하지는 않음).

## 3. DB 비교 (SELECT만)

| 항목 | 610 | 12579(정상) | 상태 |
| --- | --- | --- | --- |
| `RC_CharacterInfo.GarageIDX` | 100611 | 100001990 | 정적 확인(SELECT) |
| `RC627_CharacterWarehouse` 행 | **없음** | 100001991 | 정적 확인 |
| `RC_CarInventoryList` type 10 | 41951 | 43908 | 정적 확인 |
| `RC_CarInventoryList` type 3 | 없음(DB 전체에 type 3 행 0개) | 없음 | 정적 확인 |
| `RC_CarInventoryList` type 2 | 12721(CarIDX=100611, `RC_CarInfo`에 없는 CarIDX라 프로시저가 무시하는 이관 잔재) | 차량별 5행 | 정적 확인 |
| `RC_GetInventoryItem` 행 | 0 | — | 정적 확인 |
| LastUseCarIDX → CarID | 33918 → 2001(Escarabajo, CarClass 9, CarLevel 120) | 34079 → 182(CarClass 6, CarLevel 200) | 정적 확인 |

- `GetCarInventoryList`(현재 정의)는 type 3 행을 `RC627_CharacterWarehouse`에서만 만든다.
- `GetInventoryItem`은 IDX를 다음 순서로 찾고, 모두 실패하면 `THROW 50033`을 낸다.
  1. GarageIDX
  2. 창고 테이블
  3. type 10~15
  4. 차량 인벤토리
- 610은 IDX 0으로 호출되므로 어느 곳에도 맞지 않는다(정적 확인: `OBJECT_DEFINITION`).

### 영향 범위 집계 (SELECT, 2026-11-25 현재)

| 집합 | 수 |
| --- | --- |
| 전체 캐릭터 | 2,568 |
| 창고 행 없음 → 선택하면 2660 | **2,563** |
| 그중 GarageIDX > 0 | 2,550 |
| 그중 GarageIDX = 0 | 13 |
| 창고 행 있음(12579, 12585, 12669, 12687, 12690) | 5 |

창고 행이 있는 5명은 모두 627 생성 경로로 만든 캐릭터다. 실기에서 통과한 12579, 12585, 12669, 12690과 일치한다.

## 4. 수정안 — SQL (DLL 변경 없음)

### 4.1 필수: 영구 규칙 — `GetCarInventoryList`가 창고를 늦게 만든다

이 프로시저는 이미 type 10 행이 없으면 만들어 주는 늦은 생성을 하고 있다. 창고에도 같은 규칙을 둔다.

- 대상: `GameDB00.dbo.GetCarInventoryList`. 기존 정의는 설치 전에 `verify-20261125\pre-install-defs-*\`와 같은 방식으로 남긴다.
- 위치: 기존 type 10 생성 블록 바로 뒤, `WITH OwnedInventories` 앞.
- 조건: `@CarIDX`가 그 캐릭터의 `GarageIDX`이고 `GarageIDX > 0`이며, `RC627_CharacterWarehouse`에 그 캐릭터 행이 없을 때. 같은 프로시저가 차량 IDX로 불리는 경로(`0x534590`)에서는 만들지 않는다.
- IDX 발급: 627 생성 경로(`character-creation-body.sql` 22~23행)와 같은 `GlobalAccount.dbo.SEQ_NEXTVAL @SEQ_NAME = N'SEQ_INVENTORY_ID'`를 쓴다(GameDB00에서는 세 부분 이름으로 부른다). 현재 `Sequence.current_val`은 100001999다. 100002000~100005000 범위에서 GarageIDX, `RC_CarInventoryList.InventoryItemIDX`(최대 43939), `RC_GetInventoryItem.CarInventoryIDX`(최대 100001994)와 겹치는 값은 0건이다(정적 확인).
- 동시성: `INSERT … WHERE NOT EXISTS (SELECT 1 FROM RC627_CharacterWarehouse WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID=@CharacterID)`로 넣는다. 시퀀스 번호가 하나 버려지는 것은 허용한다. 테이블에 `PRIMARY KEY(CharacterID)`와 `UNIQUE(InventoryIDX)`가 있다(`character-warehouse.sql`).
- 효과: 캐릭터 적재(`0x532690` → `0x532240`)는 2660 검사보다 먼저 실행된다(의사코드 359행, 정적 확인). 그래서 처음 선택할 때 행이 생기고, 같은 요청 안의 `GetInventoryItem(cid, 창고IDX)`가 branch 2로 성공한다. 창고 아이템이 0개면 결과셋이 0행이어도 `sub_530F80`은 객체를 돌려준다(아이템 루프만 돌지 않음, 정적 확인).
- 의사 T-SQL 예시(구현은 sql-impl이 한다):

```sql
IF EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID AND GarageIDX=@CarIDX AND GarageIDX>0)
   AND NOT EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse WHERE CharacterID=@CharacterID)
BEGIN
    DECLARE @WarehouseIDX int;
    EXEC @WarehouseIDX = GlobalAccount.dbo.SEQ_NEXTVAL @SEQ_NAME = N'SEQ_INVENTORY_ID';
    INSERT dbo.RC627_CharacterWarehouse (CharacterID, InventoryIDX)
    SELECT @CharacterID, @WarehouseIDX
     WHERE @WarehouseIDX > 0 AND @WarehouseIDX <> @CarIDX
       AND NOT EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID=@CharacterID);
END
```

- 권한: GS의 DB 연결 계정이 `GlobalAccount.dbo.SEQ_NEXTVAL`을 EXEC할 수 있어야 한다(미확인). GS는 `tcp:127.0.0.1,14330`으로 붙고, 접속 계정은 확인하지 않았다. 권한이 없으면 아래 4.2의 일괄 채우기만으로도 기존 캐릭터는 해결된다.

### 4.2 선택(권장): 기존 캐릭터 일괄 채우기

- 대상: `GameDB00.RC_CharacterInfo` 중 `GarageIDX > 0`이고 창고 행이 없는 2,550명.
- 방법: GlobalAccount에서 한 트랜잭션으로 처리한다.
  1. `UPDATE Sequence SET current_val += @n WHERE seq_name='SEQ_INVENTORY_ID'`로 번호 묶음을 예약한다.
  2. `ROW_NUMBER()`로 IDX를 나눠 `INSERT`한다.
- 백업:
  - `SELECT * FROM GameDB00.dbo.RC627_CharacterWarehouse`(현재 5행)
  - `SELECT * FROM GlobalAccount.dbo.Sequence WHERE seq_name='SEQ_INVENTORY_ID'`(100001999)
  - 이 둘을 파일로 남긴다.
- 되돌리기: 백업에 없는 CharacterID 행을 DELETE하고 `current_val`을 복원한다.
- 4.1만 설치해도 610은 고쳐진다. 4.2는 늦은 생성이 실패할 경로(권한 등)를 없애고 상태를 미리 고정하려는 것이다.

### 4.3 별도 결함(이번 증상과 별개, 기록만): GarageIDX = 0인 13명

- 대상: CharacterID 76, 77 등 13명.
- 4.1의 조건(`GarageIDX > 0`) 때문에 창고가 생기지 않으므로 이 13명은 여전히 2660에 걸린다.
- 이들에게는 GarageIDX도 새로 발급해야 한다. 이 경우 `CarInventoryIDX = 0`에 있던 기존 아이템을 옮길지 판단해야 하므로 따로 맡긴다. 해당 아이템 수를 세는 SELECT는 이 문서를 쓸 때 끝나지 않았다(미확인).

### 4.4 하지 않을 것

- 2660 검사를 DLL로 우회하지 않는다. PrSelectCharacter의 +0x1C(창고)가 null이면 직렬화와 이후 창고 처리에서 더 나쁜 결과가 날 수 있다(추론).
- 610의 소지금, 차량, 스킬 행은 고치지 않는다(원인 아님).

## 5. 검증 방법 (verifier)

1. 4.1 설치 후 서버를 기동하고 `mymem`/610으로 캐릭터를 선택한다.
   - `RC627_CharacterWarehouse`에 `CharacterID=610` 행이 생겨야 한다.
   - `db_0003.log`에 `GetInventoryItem 610 0` 오류가 없어야 한다.
   - `user_0001.log`에 2660이 없어야 한다.
   - 클라이언트가 `PrSelectCharacter`를 받아야 한다.
2. 같은 시도에서 ForcedLogOut이 **2680, 2699, 2779, 2815** 중 하나로 옮겨 가는지 본다. 다음 검사들이 610에서 통과할지는 정적으로 다 갈리지 않았다(6절).
3. 12579로 회귀를 확인한다. 창고 IDX가 100001991 그대로여야 한다(새 행이 생기면 안 됨).
4. 창고 UI에서 아이템 보관과 꺼내기를 한 번 해서 새 IDX가 `GetInventoryItem` branch 2로 정상 처리되는지 본다.

## 6. 남은 불확실성 (영향이 큰 순서)

1. **2660 다음 검사(2699)에서 610이 다시 막힐 수 있다.**
   - `v321[17] = sub_6C58B0(CarID, byte car+116 + 1)`는 `sub_6BF980(CarID)`로 차급을 구한다. 610의 현재 차 2001은 DB상 CarClass 9이고, 이는 내부 값 5로 바뀐다.
   - 이 값이 서버의 차급 표(`this+167` 맵)에 없거나, 두 번째 인자(차 객체 +116 바이트 + 1)가 1~15 범위인데 그 목록의 길이가 짧으면 null이 된다.
   - 표를 어느 파일·DB가 채우는지, 객체 +116이 무엇인지는 확인하지 않았다(미확인).
   - 실기 관찰: 4.1 적용 후 로그아웃 줄 번호가 2699로 바뀌는지 본다. 바뀌면 LastUseCarIDX를 정의된 일반 차로 바꿔 갈라 본다.
2. **`v321[16] = sub_531D90(session dword 714)`의 의미(장착 인벤토리로 추론)와 610의 값이 확인되지 않았다.** 이 함수 안에는 아이템 정의의 +22 워드가 3이 아니면 `__debugbreak`하는 경로가 있다(정적 확인). 610은 `RC_GetInventoryItem` 행이 0개라 걸릴 아이템이 없다(추론).
3. **GS 연결 계정의 GlobalAccount 교차 DB EXEC 권한(4.1)이 미확인이다.** 권한이 없으면 4.1은 실패하고 4.2로 대신한다.
4. **창고 IDX와 GarageIDX의 공간 분리.** `GetInventoryItem`은 GarageIDX를 먼저 맞춰 본다. 새 창고 IDX가 다른 캐릭터의 GarageIDX와 같아도 CharacterID 조건으로 갈리므로 문제는 없다(정적 확인: 두 branch 모두 `CharacterID = @CharacterID`).
