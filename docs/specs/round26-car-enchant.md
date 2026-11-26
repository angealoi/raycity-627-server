# 26차 N2: 차량 강화(PqCarUpgrade) 이중 차감·음수 소지금·강화 미저장 — 원인과 수정 명세

작성 2026-11-26, re-analyst. 코드·DB 변경 없음(명세만). 상태 표기: `정적 확인`(580 GS 의사코드·DB 정의에서 직접 읽음), `실기 확인`(26차 로그), `추론`, `미확인`, `임의`(원본 규칙이 없어 정한 값).

근거 파일: 580 GS 의사코드 `580server2\evidence\GameServer\pseudocode.ndjson.gz`의 `0x005B7CC0`(PqCarUpgrade 처리기), `0x00533B80`(UserInfo::updateMoney), `0x00551270/0x00551300`(gameDb 실행 도우미), `0x005D8160`(DbSpSetCarEnchant 생성자), `0x005417E0`(DbSpGetCarEnchant), `0x0052FBF0`(차량 적재), `0x006C58B0`(CarUpgradeInfo 조회), `0x0058E2A0`(치트), 파라미터 생성자 `0x007638F0`(TinyintIn)·`0x00763940`(TinyintOut)·`0x00763990`(SmallintIn)·`0x00763A30`(IntIn)·`0x00763B70`(RealIn). 기존 문서 `analysis-v2\10-server580\GameServer\handler-details\handlers-part3.md` 행 226, `db\contracts-part1.md` §61·63·74, `db\contracts-part3.md` §217. 실기 `verify-20261125\native-stage26-live.md` 10·11·84·91행.

## 0. 기존 문서와 다른 점 (먼저 읽을 것)

1. `contracts-part3.md` §217은 `@EnchantCharacterMoney`의 의미를 "이름 추론"으로만 두었다. 이번에 확정: **이미 GS가 `SetCharacterMoney`로 빼고 난 비용(양수)을 기록용으로 넘기는 값이며, 프로시저가 다시 빼면 안 된다.** 근거는 1.2절(정적 확인, 호출자 3곳 모두). 기존 문서보다 이 결론이 강하다(호출자 전수 + 실패 시 환불 경로).
2. `money-types627.sql` 머리말의 "The server checks the balance in memory before it spends"는 PqCarUpgrade에는 맞지 않는다. `0x005B7CC0` 172행은 메모리 잔액 확인 없이 바로 `updateMoney(15, -비용)`을 부른다(정적 확인). 그래서 현재의 "0으로 고정(clamp)" 규칙이 PqCarUpgrade에서는 **잔액 부족 강화를 공짜로 통과**시킨다(4절).
3. `CarUpgradeInfo.xml.md` 4절의 미확인 G-4(627 차급 1–9와 XML `carClass type` 축)는 `0x006C58B0`에서 이미 대응표가 있다: 차급 1·2→type 1, 3·4·7·8→type 2, 5→type 3, 6→type 4, 9→type 5, 그 밖 → 없음(정적 확인, `0x006C58B0` switch). 이번 결함과 직접 관계는 없지만 G-4는 닫아도 된다.

## 1. 원인

### 1.1 PqCarUpgrade 처리 흐름 (GS `0x005B7CC0`, 정적 확인)

| 순서 | 의사코드 줄 | 동작 |
| --- | --- | --- |
| 1 | 164–165 | `0x0052FBF0`로 차량 적재(GetCarInfo → GetCarEnchant …). `차량+116(u8 강화 단계)+1 ≠ 요청 u16@+24` 또는 적재 실패 → ForcedLogOut 17094 |
| 2 | 168–169 | `0x006C58B0(차량정의 ID, 목표 단계)` → CarUpgradeInfo 단계 레코드. 없음 → ForcedLogOut 17102. 목표 단계 n은 XML `carClass` 안 n번째 `grade`(1부터)다 |
| 3 | 171–172 | `비용 v152 = 레코드+16`(XML `rain`). **`updateMoney(kind 15, −비용)` = `SetCharacterMoney(@MoneyType 15, @MoneyAmount −비용)`** → 성공 시 메모리 소지금(캐릭터+48) = `@RetCharacterMoney`, `PcUpdateMoney` 송신(`0x00533E50`). 실패 → 로그 `updateMoney Failed in ClientTcpCommunicator::onPqCarUpgrade` + ForcedLogOut 17112. **잔액 사전 검사 없음** |
| 4 | 174–216 | 보호 옵션(+26≠0)이면 아이템 19149 `SetItemUsing`(@UsingSource 1). 실패 → `updateMoney(15, +비용)` 환불 + ForcedLogOut 17134. 성공 → 확률 ×1.2 |
| 5 | 221–256 | 판정: `rand()%100 < 레코드+13(probUp)` → 성공(result 0, 응답+24 = 목표). 아니면 실패(result 2), 하락 횟수 n(목표 ≤6:1, 7–9: rand%2+1, 10–12: rand%3+1, 13–15: rand%2+2, 16↑: 1). 확률표 출처 = `CarUpgradeInfo.xml`(`CarUpgradeInfo@kr.xml` 우선) |
| 6 | 257–372 | 증분 계산(handlers-part3 행 226 그대로) |
| 7 | 373–376 | `GetCarEnchant(@CharacterID, @CarIDX)`를 `0x00551300`으로 실행(RETURN 0 필수). 실패 → 환불 + ForcedLogOut 17198 |
| 8 | 378–476 | `SetCarEnchant` 채움(1.3절) → `0x00551300` 실행. **실패(exec 실패 또는 RETURN≠0) → `updateMoney(15, +비용)` 환불 + ForcedLogOut 17254** (586–603행) |
| 9 | 478 | `0x0053EA80(UserInfo, 새 값)` 현재 차량 메모리 갱신 |
| 10 | 479–492 | `0x0052FBF0`로 차량 재적재(GetCarEnchant 다시 읽음) → 응답 +68에 CarInfo, `0x006C58B0(차량, 새 단계+1)` → +72에 다음 단계 CarUpgradeInfo. 실패 → ForcedLogOut 17265 / 17273 |
| 11 | 494–539 | 실패면 위로 아이템 19072 m개 지급 |
| 12 | 541 | `PrCarUpgrade` 1회 송신 |

`@Result`(SetCarEnchant 마지막 OUTPUT, 래퍼 +0x408)는 `0x005B7CC0`이 읽지 않는다(정적 확인: 래퍼 기준 +0x408 = ebp−0x38에 접근하는 줄 없음). 판정은 `0x00551270`의 `exec 성공 && @RETURN_VALUE == 0`뿐이다. GetCarEnchant·SetCarEnchant 결과셋은 래퍼 rowset 플래그 0이라 읽지 않는다(정적 확인, `sub_764010(…, 0)`).

### 1.2 이중 차감 (정적 확인 + 실기 수치 일치)

- GS가 3단계에서 `SetCharacterMoney(15, −비용)`으로 **이미 한 번** 뺀다.
- 8단계 `SetCarEnchant`의 `@EnchantCharacterMoney`에는 같은 비용 `v152`(양수)가 들어간다(376–388행 `v121 = v152`, 래퍼 +0x110 = 5번째 인자).
- 설치된 `dbo.SetCarEnchant`는 `UPDATE RC_CharacterInfo SET CharacterMoney = CharacterMoney - @EnchantCharacterMoney`를 한다 → **DB에서 두 번째 차감**. GS 메모리는 1차 차감 뒤의 `@RetCharacterMoney`만 알고 있어서 클라 표시와 DB가 어긋난다.
- 프로시저가 두 번 불리는 것도, 저장 프로시저가 메모리 값을 되쓰는 것도 아니다: 실기 수치가 정확히 "회당 SetCharacterMoney 64,000 + SetCarEnchant 64,000"으로 맞는다(추론이지만 수치 완전 일치):
  - 1회: DB 233,000 → SetCharacterMoney 169,000(=PcUpdateMoney 169,000, 실기 확인) → SetCarEnchant 105,000(실기 확인).
  - 2회: 단계가 저장되지 않아 다시 1→2, 비용 64,000. SetCharacterMoney 105,000→41,000(=클라 41,000, 실기 확인) → SetCarEnchant 41,000→**−23,000**(실기 확인). 클라가 2회째 "128,000 차감"으로 보인 것은 1회째 DB 쪽 추가 차감이 2회째 OUTPUT으로 따라온 것.
  - 비용 64,000 = `CarUpgradeInfo.xml` `carClass type="4"`의 2번째 grade `rain='64000'` (차 34085 CarID 182의 차급이 6이면 type 4 — 추론, 차급 값은 미확인).
- 호출자 전수(정적 확인): PqCarUpgrade `0x005B7CC0` = 이미 뺀 비용, 치트 `0x0058E2A0` case 0x35 = 상수 0(4841·5033행 `v574 = 0`/`v559 = 0`), 네이티브 `native627\src\gs\h_upgrade.cpp` 190행 = 0. 또 SetCarEnchant 실패 시 GS가 **비용 전액을 환불**한다(588행) — 프로시저가 돈을 뺐다면 환불 후에도 빠진 채로 남는다. 따라서 `@EnchantCharacterMoney`는 "차감액(기록용)"이며 프로시저는 돈을 건드리지 않아야 한다(정적 확인). "차감 후 잔액"도 아니고 OUTPUT으로 돌려받는 값도 없다(바인딩이 `DbIntIn`, `0x00763A30`).

### 1.3 강화 미저장 (정적 확인 + DB 확인)

- `RC_Enchant`에는 PK·유니크 인덱스가 없고, 전체 차 13,889대 중 13,810대가 행이 없다(DB 조회). 차 34085도 없다.
- 행을 만드는 곳은 `BuyCar`·`AcceptItemCar`·`AcceptGiftCashCar`의 `INSERT dbo.RC_Enchant (… EnchantLevel 1, 나머지 0 …)`뿐이다. 그 외 경로(시드·신규 캐릭 기본 차 등)로 생긴 차는 행이 없다.
- `SetCarEnchant`는 `UPDATE … WHERE CharacterID=@CharacterID AND CarIDX=@CarIDX`만 해서 0행 → 저장 안 됨. GS는 RETURN 0이라 성공으로 보고 10단계 재적재에서 `GetCarEnchant` 기본값(단계 1)을 읽어 응답 +68 CarInfo에 단계 1을 싣는다 → 클라는 결과창에 "+24 = 2단"을 보여 주지만 차 정보는 1단으로 되돌아가 다음 클릭도 1→2가 된다(추론, 2회째 비용 64,000과 일치).

### 1.4 강화 수치 읽기 경로 (정적 확인)

- 로그인·차 선택·차 목록·차 정보: 모두 `0x0052FBF0`이 `GetCarInfo` → (`@CarType`=3이면 `GetRentCarInfo`, 아니면) `GetCarEnchant` → `GetCarExtState` 순으로 읽는다. 호출자: `0x00534590`(←`0x0055B3A0` 입장, `0x0055E0D0` PqSelectCar, `0x00608F30` PqAcquireCar), PqGetCarInfo `0x00557490`, PqGetCarInfoList `0x005577D0`, 치트, PqCarUpgrade. RC_Enchant를 읽는 GS 쪽 프로시저는 `GetCarEnchant` 하나다(`GetCarInfo` 정의의 RC_Enchant는 주석 안). `NotkinG`는 GS가 부르지 않는다(GS 래퍼 목록에 없음 — `analysis-v2\30-db590\exe-dbsp-wrappers.csv`, 미확인 수준의 부재 확인).
- `0x0052FBF0`은 GetCarEnchant의 RETURN을 보지 않고 exec 실패만 본다. OUT 값 → 차량 객체: 단계 BYTE+116, RedRPM WORD+118, MaxRPM WORD+120, Torque WORD+122, BtOverRPM f32+124, BtPower f32+128, StPower f32+132, TireMu f32+136, Special f32+140(contracts-part1 §63, 정적 확인).
- 행이 없을 때 GS 자체 기본값은 없다(OUT 변수는 프로시저가 채운 값 그대로). 현재 `GetCarEnchant`가 행 없으면 단계 1·나머지 0을 돌려준다. **단계 1이 기본**인 것은 XML 각 `carClass`의 1번째 grade가 `rain='0' probUp='100'` 증분 0인 "기본 단계"라는 점, 구매 프로시저들이 1로 INSERT한다는 점과 맞는다(추론). 이 기본값은 유지한다.
- 재로그인 뒤 유지 조건: `RC_Enchant`에 (CarIDX) 행이 있고 `GetCarEnchant`가 그 행을 읽을 것. 즉 SetCarEnchant의 upsert만 있으면 된다.

### 1.5 타입 대응

GS 바인딩(정적 확인, `0x005D8160`·`0x005417E0`)과 테이블·설치 프로시저:

| 값 | GS SetCarEnchant 바인딩 | GS GetCarEnchant 바인딩 | 설치 SetCarEnchant 선언 | RC_Enchant 열 | 판정 |
| --- | --- | --- | --- | --- | --- |
| CharacterID | int In | int In | int | CharacterID int | 맞음 |
| CharacterLevel | tinyint In | — | int | — | 암묵 변환, 무해 |
| CarID | smallint In | — | int | — | 무해 |
| CarIDX | int In | int In | int | CarIDX int | 맞음 |
| EnchantCharacterMoney | int In | — | int OUTPUT | — | OUTPUT 선언 무해, 의미가 틀림(1.2) |
| CarEnchantLevel | tinyint In | tinyint Out | tinyint OUTPUT | EnchantLevel int | 맞음 |
| RedRPM / MaxRPM / Torque | smallint In | smallint Out | smallint OUTPUT | int | 맞음 |
| **BtOverRPM / BtPower** | **real In** | real Out | real OUTPUT | **int** | **소수 잘림**: 증분이 `(min..max)/10`(예 type 4 2단: btOverRPM 0.7–0.9, btPower 1.7–2.2)이라 int 열에 넣으면 매 단계 0~1씩 손실 |
| TireMu / Special / StPower | real In | real Out | real OUTPUT | float | 맞음 |
| Old* 9개 | tinyint/smallint/real In | — | int | — | 기록용, 저장 안 함 |
| @Result | **tinyint Out**(`0x00763940`) | — | int OUTPUT | — | GS가 읽지 않음. tinyint로 맞춘다 |

참고(미확인, 이번 수정 범위 밖): `0x005B7CC0`이 Old* 슬롯에 넣는 값 일부가 엇갈려 있다(OldBtOverRPM ← (float)옛 Torque, OldTorque ← (int)옛 TireMu 등, 459–475행). 기록용이라 영향 없다. `0x0053EA80`이 쓰는 대상 객체(`UserInfo+16`)의 필드 배치가 `0x0052FBF0` 차량 객체 배치와 한 칸씩 어긋나 보이는데, 같은 종류 객체인지 확인하지 못했다.

### 1.6 627 클라이언트 쪽 (정적 확인 + 실기)

- `PqCarUpgrade`(0x1D40049F) `u32 CarIDX, u16 목표 단계, u8 보호` / `PrCarUpgrade`(0x1D4B04A0) 고유 필드 `u8 result, u8 단계, u8 차급, u16×3, u32(f32)×6` + 객체 2개(handlers-part3 표기 `u8 u8 u8 u16 u16 u16 u32×6 lb4 obj obj`) — GS read/write `0x00443430`/`0x004434F0`와 627 `0x00437777`/`0x0043781C`가 같다(`analysis-v2\50-diff-580-627\auto\diff-auto.csv` "own fields same", 76/76). 중첩 `CarInfo`·`CarUpgradeInfo` 와이어도 같다(`50-diff-580-627\login\README.md` 5항). 26차에서 클라가 응답을 받아 "강화성공 2단"을 표시했다(실기 확인).
- 따라서 패킷 변환·DLL 패치는 필요 없다. 네이티브 `h_upgrade.cpp`(PqCarUpgradeChange/Undo)는 `@EnchantCharacterMoney = 0`으로 같은 프로시저를 쓰므로 새 계약과 맞는다(정적 확인; 그 파일 14·178행 주석 "what the procedure takes from the racer"는 새 계약에서는 "기록용"이 맞다 — 동작 영향 없음).

## 2. DB 계약 (수정 후)

### 2.1 `dbo.SetCarEnchant` (GameDB00)

인자 순서·이름은 GS가 `{rpc dbo.SetCarEnchant}`에 바인딩하는 순서 그대로(이름 바인딩 여부와 무관하게 순서를 지킬 것):

```
@CharacterID int, @CharacterLevel tinyint, @CarID smallint, @CarIDX int,
@EnchantCharacterMoney int,
@CarEnchantLevel tinyint, @CarRedRPM smallint, @CarMaxRPM smallint,
@CarBtOverRPM real, @CarBtPower real, @CarTireMu real, @CarSpecial real, @CarStPower real, @CarTorque smallint,
@OldCarEnchantLevel tinyint, @OldCarRedRPM smallint, @OldCarMaxRPM smallint,
@OldCarBtOverRPM real, @OldCarBtPower real, @OldCarTireMu real, @OldCarSpecial real, @OldCarStPower real, @OldCarTorque smallint,
@Result tinyint OUTPUT
```

동작 요구사항:

1. `SET NOCOUNT ON`. **결과셋을 내지 않는다**(현재의 `SELECT CharacterMoney …`, `SELECT EnchantLevel …` 두 개 삭제). 정적 확인: GS가 안 읽음. OLE DB는 결과셋이 남아 있으면 RETURN·OUTPUT이 늦게 채워질 수 있으므로 없애는 쪽이 안전(추론).
2. **소지금을 건드리지 않는다.** `@EnchantCharacterMoney`는 무시(기록 테이블이 없으므로). 정적 확인(1.2).
3. 소유 확인(임의): `RC_CarInfo`에 `CarIDX=@CarIDX AND CharacterID=@CharacterID` 행이 없으면 `@Result=1`, `RETURN 1`(GS: 환불 + ForcedLogOut 17254).
4. upsert(정적 확인된 필요, 방식은 임의): 한 트랜잭션 안에서 `RC_Enchant`를 **CarIDX만으로** 찾아(`WITH (UPDLOCK, HOLDLOCK)`) 있으면 `EnchantLevel, RedRPM, MaxRPM, BtOverRPM, BtPower, TireMu, Special, StPower, Torque, CharacterID` 전부 새 값으로 UPDATE, 없으면 같은 열로 INSERT(`CarIDX=@CarIDX, CharacterID=@CharacterID`). 키를 CarIDX만으로 하는 이유: `GetCarEnchant`가 SELECT를 CarIDX만으로 하고, CharacterID가 다른 옛 행이 있으면 지금 UPDATE가 0행이 되어 중복 INSERT가 생길 수 있다.
5. 값 범위: GS는 0 미만을 0으로 자른 값을 보낸다(394–433행). 프로시저는 그대로 저장. NULL 인자는 0으로(방어, 임의).
6. 성공: `@Result=0`, `RETURN 0`. 오류(TRY/CATCH): ROLLBACK, `@Result=1`, `RETURN 1` → GS가 비용을 환불하고 강제 로그아웃(원본 경로, 정적 확인).

### 2.2 `RC_Enchant` 스키마 (권장, 임의)

- `BtOverRPM`, `BtPower`를 `int` → `real`(또는 `float`)로 바꾼다. 이 두 열에는 기본값 제약(`DF__RC_Enchan__BtOve__1EE485AA`, `DF__RC_Enchan__BtPow__1FD8A9E3`, 값 0)이 걸려 있으므로 제약 DROP → `ALTER COLUMN` → 같은 기본값 0으로 다시 ADD. 바꾸기 전 테이블 정의·80행 백업.
- `CarIDX`에 유니크 인덱스(현재 중복 0건, DB 조회). upsert 경합 방지. NULL CarIDX 행이 없는지 먼저 확인(열이 NULL 허용).
- 읽는 쪽 영향: `GetCarEnchant`의 OUTPUT은 이미 real, `NotkinG`는 GS가 안 부름. `BuyCar`·`AcceptItemCar`·`AcceptGiftCashCar`의 INSERT는 0을 넣으므로 그대로 동작.

### 2.3 `dbo.GetCarEnchant` (작은 정리, 권장)

- 계약은 그대로(인자 `@CharacterID int, @CarIDX int`, OUTPUT `tinyint, smallint, smallint, real×5(순서 BtOverRPM, BtPower, TireMu, Special, StPower), smallint`), 결과셋 없음, `RETURN 0` 명시(PqCarUpgrade·치트는 `0x00551300` 경유라 RETURN 0 필수, 정적 확인).
- 존재 확인과 SELECT를 같은 조건(`CarIDX = @CarIDX`, `TOP 1`)으로 통일. 행이 없으면 기존과 같이 단계 1·나머지 0(유지). NULL 열은 ISNULL로 0(단계는 1).

### 2.4 `dbo.SetCharacterMoney` — 잔액 부족 거절 (PqCarUpgrade 한정, 임의)

- 지금 규칙(결과가 0 미만이면 0으로 고정, 항상 RETURN 0) 때문에 잔액이 비용보다 적어도 강화가 진행되고 소지금만 0이 된다(추론, 계산상 확실).
- 추가: `@MoneyType = 15 AND @MoneyAmount < 0 AND 현재 잔액 + @MoneyAmount < 0`이면 **UPDATE하지 않고** `@RetCharacterMoney = 현재 잔액`, `RETURN 1`.
  - GS 결과(정적 확인): `0x00533B80` → false, 메모리 소지금 변경 없음 → `0x005B7CC0` 로그 "updateMoney Failed in ClientTcpCommunicator::onPqCarUpgrade" + ForcedLogOut 17112. 차량·RC_Enchant 변경 없음. 원본 서버가 거절할 때 쓰는 유일한 경로다(오류 결과 응답은 없음).
  - kind 15는 GS 안에서 `0x005B7CC0`만 쓴다(정적 확인: 의사코드 전체에서 `sub_533B80(…, 15, …)` 4곳 모두 이 함수, 음수는 1곳). 양수(환불)는 영향 없음.
  - 다른 종류(5·8·9·142 등)는 이번에 바꾸지 않는다. 같은 문제가 있는지는 각 처리기가 메모리 잔액을 먼저 보는지 확인한 뒤 따로 정한다(미확인).
- 그 밖의 동작(델타 적용, 상한 2147483647, 없는 캐릭터 RETURN 0)은 `money-types627.sql` 그대로.

## 3. 메울 위치

| 위치 | 바꿀 것 | 담당 |
| --- | --- | --- |
| SQL | `dbo.SetCarEnchant` 재작성(2.1) | sql-impl |
| SQL | `RC_Enchant` BtOverRPM·BtPower → real, CarIDX 유니크 인덱스(2.2) | sql-impl |
| SQL | `dbo.GetCarEnchant` 조건 통일·RETURN 0(2.3) | sql-impl |
| SQL | `dbo.SetCharacterMoney`에 kind 15 잔액 부족 거절(2.4). `money-types627.sql`의 정의를 고치거나 새 웨이브 파일에서 `CREATE OR ALTER` — 둘 중 나중에 설치되는 쪽이 이기므로 원천 파일을 한 곳으로 둘 것 | sql-impl |
| DLL/EXE | **없음.** 580 GS 흐름(`0x005B7CC0`)은 올바르고 결함은 전부 프로시저에 있다. 후킹 주소 불필요 | — |
| 네이티브 주석(선택) | `native627\src\gs\h_upgrade.cpp` 14행, `wire_upgrade.h` 178행 "what the procedure takes" → "logged only" | adapter-impl(선택, 동작 무관) |

기존 데이터 보정:
- 12585 소지금: 26차 이후 `s26setup1.py`가 이미 100,000,000으로 바꿨다(DB 조회 확인). 추가 보정 불필요.
- RC_Enchant 행 없는 차: 보정 불필요. 기본값(단계 1, 0)이 GetCarEnchant 기본값과 같고, 첫 강화 때 upsert가 만든다. 일괄 INSERT는 하지 않는다(임의 — 하더라도 결과 동일).
- int 열에 잘려 저장된 기존 값은 되살릴 수 없다(그대로 둠).
- 설치는 서버가 내려간 상태에서, 설치 전 세 프로시저 정의와 RC_Enchant 80행을 백업.

## 4. 실기 확인 절차 (verifier)

준비: 12585, 차 34085(행 없음, 단계 1). 시작 전 `SELECT CharacterMoney FROM RC_CharacterInfo WHERE CharacterID=12585` = M0, `SELECT * FROM RC_Enchant WHERE CarIDX=34085` = 0행.

1. 우부 → 차량 강화 → "1단→2단" 클릭.
   - 통과: `PcUpdateMoney` 값 = M0 − 64,000 = DB `CharacterMoney`(차이 0). `RC_Enchant`에 CarIDX 34085 행 1개, `EnchantLevel` = `PrCarUpgrade`+24 (성공 2), 스탯 = 응답 증분(RedRPM 8–11, MaxRPM 7–9, Torque 5–7, BtOverRPM 0.7–0.9, BtPower 1.7–2.2, StPower·TireMu 0.006–0.007 범위; type 4 기준), `CharacterID`=12585. GS 로그에 `DbSp`/`Execution Failed`/ForcedLogOut 없음.
2. 창을 다시 열면 "2단→3단", 클릭 → 비용 128,000(type 4 3번째 grade). DB 차감 = 클라 차감 = 128,000. `EnchantLevel` 3(성공 시). BtOverRPM·BtPower에 소수점이 남아 있을 것(스키마 변경 확인).
3. 로그아웃 → 재로그인 → 차 정보(성능 탭)에서 강화 단계가 3단으로 유지, 강화 창도 "3단→4단".
4. 잔액 부족: 서버 내린 상태에서 12585 소지금을 다음 비용 −1로 설정 → 로그인 → 강화 클릭. 둘 중 하나면 통과, 어느 쪽인지 기록:
   - (a) 클라가 로컬로 거절(패킷 `PqCarUpgrade` 없음) — 627 클라의 사전 검사 여부는 미확인.
   - (b) 서버 거절: GS 로그 "updateMoney Failed in ClientTcpCommunicator::onPqCarUpgrade" + 강제 로그아웃(ClientTcpCommunicator.cpp 17112), DB 소지금·RC_Enchant 불변, 음수 없음.
   - 실패: 강화가 진행되거나 소지금이 0/음수가 됨.
5. 회귀: PqCarUpgradeChange/PqUndoCarUpgrade(티켓 사용, 네이티브) 1회씩 — 소지금 불변, RC_Enchant 갱신(행 없던 차라도 INSERT). 다른 돈 경로 1개(주유소 kind 5 등)에서 소지금 감소가 전처럼 동작.

## 5. 남은 불확실성 (영향 큰 순)

1. 잔액 부족 시 627 클라가 먼저 막는지(미확인) — 막지 않으면 2.4 규칙은 강제 로그아웃으로 끝난다. 원본 GS에는 오류 응답 경로가 없으므로(정적 확인: 초기 result 3은 송신 경로 없음) 더 부드러운 거절은 DLL로 `PrCarUpgrade{result 3}` 같은 응답을 만들어야 하는데, 627 클라의 result 3 처리는 확인하지 않았다. 실기 4번의 (a)/(b)로 갈린다.
2. 차 34085의 차급과 XML type 대응(비용 64,000 → type 4 → 차급 6, 추론). 실기 1번의 비용이 64,000이면 맞다.
3. `RC_Enchant` 열 타입 변경이 다른 도구·리포트에 영향을 주는지(GS 경로에는 없음, 정적 확인; 외부 사용은 미확인).
4. `0x0053EA80`이 갱신하는 메모리 객체의 필드 배치 어긋남(1.5 참고) — 강화 직후 같은 접속에서 서버가 쓰는 차 성능 값이 잠시 틀릴 수 있다. 재로그인·차 재선택이면 DB에서 다시 읽는다(추론). 이번 결함과 별개.
