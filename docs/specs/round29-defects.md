# 29차 결함 3건 (N1 캐시 차 구입, N3 우편, 변환 결과 "받기") — 원인과 수정 명세

작성 2026-11-26, 해석 담당(re-analyst). 코드·DB·IDA 는 바꾸지 않았다. DB 는 `verify-20261125\q.sh` 로 읽기만 했다. 실기 런타임은 쓰지 않았다.
표기: `정적 확인`(의사코드·디스어셈블리에서 직접 읽음) / `실기 근거`(29차 로그·캡처·DB 에서 직접 봄) / `추론` / `미확인`. 원본 규칙을 모르는 값은 `임의`.
주소: `GS`=580 GameServer, `CL627`=627 KR 클라(`Raycity627KR-analysis.pe`, 기준 0x400000).

---

## 0. 기존 보고·문서와 다른 점 (먼저 읽을 것)

| # | 기존 주장 | 이 명세의 결론 | 더 강한 근거 |
| --- | --- | --- | --- |
| 1 | 29차 보고 N1 추정: "상품 ID 변환 문제 의심(424291·31075 가 `RC_GetStockList` 에 없음)" | **변환 문제 아님. 서버·클라 모두 정상 동작이다.** `PrBuyCar{3}` = 클라 문구 `stAlreadyGiftBox`("같은 차가 선물함에 있음"). 12585 선물함에 **수령 안 한 같은 차(CarID 3, sparrow) 선물 GiftIDX 74(GiftState 2)** 가 있어 580 `0x00625D90` 이 막았다. 424291 은 StockID 가 아니라 `StockParam`(빌링 상품 코드), 31075 는 424291 의 하위 16비트일 뿐 | 정적 확인 `GS 0x00625D90`, `CL627 0x00C3B127` case 3, DB `GetGift 12585` 행 74 |
| 2 | 29차 보고 N3(a): "새 메일이 푸시되지 않음, 메신저 탭을 다시 열자 `PcUpdateMail`" | **580 설계대로 60초 주기 폴링으로 왔다.** `PcUpdateMail` 이 60초 틱(`PcTimeSync_GS` 와 같은 ms, elapsed 675.598)에 실려 왔다. 탭 재오픈과는 무관(우연) | 정적 확인 `GS 0x0054F480`(타이머 6100, 60000ms) → `0x00566870` case 0x17D4 → `0x00566780`; 실기 근거 `native-stage29-B\client-a.ndjson` 3101행 |
| 3 | 29차 보고 N3(b): "다른 메일(66)이 열리고 76 이 사라짐" 원인 미상 | **`GetMailList` 11번째 열(현재 `MoneyType`=0)이 627 에서는 "목록 유지/미수령 첨부" 플래그(MailInfo `+44`)다.** 0 이면 클라가 상태가 바뀌는 순간 그 메일을 목록과 관리자 벡터에서 지운다. 목록 인덱스와 메일 ID 가 어긋난 것이 아니다 | 정적 확인 `CL627 0x0082A2DF`(`movzx eax, byte [eax+0x2C]; test; jnz`) → `0x00ED0305`·`0x00D7E169` |
| 4 | 29차 보고 "받기": "시험 데이터(칸 18 스택 한도) 탓일 수 있어 판정 보류" | **데이터 탓 아님. 네이티브 DLL `move_serial_gate` 가 만든 결함이다.** 580 검증기 `0x00535D70` 은 대상 아이템(target≠0)이 있을 때 출발 코드 5(결과 상자)를 거절한다(내부 switch 에 case 5 없음). 580 은 일련번호가 있는 요청에 이 검증기를 부르지 않는데, DLL 게이트가 부르게 바꿨다. "받기"는 겹칠 칸(18)을 골라 target=11838 로 보내므로 항상 거절, 드래그는 빈 칸(target=0)이라 통과 | 정적 확인 `GS 0x00535D70`, `h_invmove.cpp` `move_serial_gate`; 실기 근거 GS 로그 11:05:28 |
| 5 | 29차 보고 `PrSetMailState` 캡처 word `0x09EC0001`(→ +25 = 0, 실패로 읽힘) | 캡처 값을 성공 판정 근거로 쓰지 말 것. 클라가 +25≠0 일 때만 상태를 바꾸는데(`CL627 0x00532C3E`) 화면의 미읽음 수가 1→0 으로 바뀌었고 DB 도 1 이다 → 실제로는 성공(1) | 정적 확인 `CL627 0x00532C3E`, 캡처 `s29-f-mail-a-open3.png`·`s29-f-mail-a-read.png` |

부수(상품 ID 627701): **정상이다.** 클라가 빌링 창에 보내는 번호는 StockID 가 아니라 상품의 `StockParam` 열이다. DB 에서 4건 모두 일치(27701→627701, 25659→527477, 19313→454599, 2940→424291). 접두 규칙이 아니라 별도 열 값이므로 빌링 창이 StockID 가 필요하면 `GameDefinition.dbo.RC627_StockPurchasable.StockParam` 으로 역조회해야 한다(지금 빌링 창은 이 값을 쓰지 않으므로 바꿀 것 없음). `실기 근거`(DB·빌링 로그), 클라 쪽 필드(상품 +88)는 `추론`(round27 명세 2.5).

---

## 1. N1 캐시 차 구입 `PrBuyCar{3}`

### 1.1 결론
서버 결함이 아니다. 580 `PqBuyCar` 처리기는 "같은 CarID 의 선물이 선물함에 수령 대기(GiftState>1)로 있으면 구입 거절(결과 3)"이라는 원본 규칙을 갖고 있고, 627 클라도 이 코드에 `stAlreadyGiftBox` 문구를 갖고 있다. 12585 선물함의 GiftIDX 74(StockID 2940 = sparrow 5레벨, CarID 3, GiftState 2)가 걸렸다. 이번에 산 차가 sparrow(StockParam 424291 = StockID 2940) 이므로 정확히 이 규칙에 해당한다. **빌링 창·GS DLL·SQL 모두 수정 불필요. 시험 데이터 정리만 필요.**

### 1.2 흐름 (클라 → 빌링 창 → GS)

| 단계 | 내용 | 근거 | 상태 |
| --- | --- | --- | --- |
| 쿠폰 질의 | 차 상점이 빌링 창에 `7F7D5D1D-…=<StockParam>` 송신. 빌링 창이 0 반환 → 클라는 일반 구입 경로로 가서 `PqBuyCar` 송신 | round27 2.4, 빌링 #6·#7 직후 GS `adapt buy_car` 로그(7초·8초 뒤) | 정적 확인(설계) + 실기 근거(`PqBuyCar` 가 실제로 나감) |
| 424291 의 의미 | `RC627_StockPurchasable.StockParam` = 424291 인 상품은 StockID 2940(차량-sparrow 5레벨, StockType 100, MoneyType 2 캐시, 5,900) | DB | 실기 근거 |
| `PqBuyCar` 변환 | 627 본문 = 580 본문 + 끝 u32(StageTime). DLL `codec::normalize_buy_car` 가 끝 4바이트를 버린다(45→41, 이름 8자; 43→39, 이름 7자). 길이식 `10 + 4 + 2n + 11 + 4` 와 일치 | `native627\src\codec\login_codec.cpp` 134행, `trade-car-auction\packets\PqBuyCar.md`, GS 읽기 `0x0043F080` | 정적 확인 |
| 서버가 CarID 를 맞게 읽었는가 | 결과 3 은 "요청 CarID == 선물 차 CarID" 일 때만 나온다. 선물 74 의 CarID 3 과 맞았다는 것 자체가 +20 CarID 를 바르게 읽었다는 증거 | 아래 1.3 | 추론(강함) |

### 1.3 580 `PqBuyCar` 처리기 `GS 0x0060D820` 결과 분기 (정적 확인)

| 순서 | 검사 | 결과 |
| --- | --- | --- |
| 1 | 세션 +0xE94(보류 구입) ≠ 0 | 무응답 |
| 2 | `ChkExistCarName`(이름) exec 실패 → ForcedLogOut(652) / 이름 중복 | `PrBuyCar 1` |
| 3 | `v = 0x00625D90(CharacterID, *(u16*)(pkt+20))` (`0x0060D8F2` 부근 호출, 의사코드 511행) | v==2 → ForcedLogOut(669); v==0 → `PrBuyCar 2`(`stAlreadyHasCar`); **v==1 → `PrBuyCar 3`(`stAlreadyGiftBox`)**; v==3 → 다음 단계 |
| 4 | 차 상품 묶음 `0x004A9FB0(0x964C60, pkt+24)` 없음·잠금(+28==1)·레벨 미달 등 | `PrBuyCar 4` |
| 5 | 상품 +76 == 2(캐시) → KR 이면 보류 + `PcBuyCashPending`(DLL `h_cash.cpp` 가 즉시 완료) / ==1 → `BuyCar` | 0 |

`0x00625D90(cid, CarID u16)`:
1. `ChkExistCarID(@CharacterID, @CarID smallint, @Result OUT)` (래퍼 생성자 `0x00626F10`) exec 실패 → 2. `@Result==1`(이미 보유) → 0.
2. `GetGift(@CharacterID)` (`0x005C47C0`) exec 실패 → 2. 행마다: 열7 `GiftState`(행 +0x44) **> 1** 이고, 열4 `StockID`(행 +0x2C)로 찾은 상품(`0x004A9EC0`)의 `+28 u16 == 100`(차량)이고, 그 상품 +24 로 찾은 차 묶음(`0x004A9FB0`)의 `+12 u16 == CarID` 이면 → **1**.
3. 끝까지 없으면 → 3(통과).

행 오프셋은 `DbSpGetGift::Row` 복사 생성자 `0x005C4B40`(열4 → +44, 열7 → +68) 에서 직접 읽었다. `정적 확인`.

클라 `PrBuyCar` 처리 `CL627 0x00C3B127`: 1 `stAlreadyHasName`, 2 `stAlreadyHasCar`, **3 `stAlreadyGiftBox`**, 4 `off_10917EC` 문구. `정적 확인`.

### 1.4 DB 상태 (실기 근거)

| 항목 | 값 |
| --- | --- |
| `GameDB00.dbo.GetGift 12585` | GiftIDX 74: From 12579, StockID **2940**, "gift verify car", **GiftState 2**, 2026-11-25 06:56. GiftIDX 119: StockID 5267(xtube, CarID 802) GiftState 1 |
| GiftState 의미(작업 DB 규칙) | 3 새 선물, 2 목록에서 봄(미수령), 1 수령, 0 숨김 (`SetGiftState` 주석). 580 의 `>1` = 미수령과 일치 |
| StockID 2940 | `RC627_StockStageCar` CarID 3. CarID 3 의 다른 상품(sparrow 8·10·12·14·…레벨, StockID 2977·2978·3018~3021·9792~9802)도 전부 같은 규칙에 걸린다 → "다른 차 포함 2종"도 sparrow 다른 레벨이면 설명된다(`추론`: 세 번째 요청 10:52:21 은 쿠폰 질의 없이 나가 상품 번호가 로그에 없음) |
| 12585 보유 차 | CarID 182, 802 |

### 1.5 메울 위치

| 위치 | 변경 |
| --- | --- |
| 빌링 창(`launcher\billing.cpp`) | 없음. `7F7D5D1D…` 에 0 을 돌려주는 현재 동작이 맞다 |
| GS DLL | 없음 |
| SQL(코드) | 없음 |
| 시험 데이터(검증 전 1회) | 다음 중 하나. (a) 권장: 실기에서 12585 로 선물함을 열어 GiftIDX 74 를 **받기**(`AcceptGiftCashCar` 경로도 함께 검증됨). (b) DB 로 정리: 백업 후 `UPDATE GameDB00.dbo.RC627_StockGift SET GiftState=1 WHERE GiftIDX=74`(수령 처리, 차는 지급되지 않음). (c) 선물 대기 중인 차가 없는 다른 차종(예: CarID 3 이 아닌 캐시 차)으로 시험 |

### 1.6 검증 (verifier)

| # | 관찰 | 통과 기준 |
| --- | --- | --- |
| V1 | 데이터 정리 **전** sparrow 구입 | 팝업 문구가 `stAlreadyGiftBox` 문구(선물함에 같은 차가 있다는 내용)인지 캡처. 이것으로 결과 3 의 의미 확정 |
| V2 | 74 수령(또는 정리) 뒤 sparrow 캐시 구입 | 빌링 `7F7D5D1D…=424291` 0 반환 → `PqBuyCar` → rx `PcBuyCashPending`, `PcUpdateCarList`/차 목록 갱신, `PrBuyCar{0}`; 빌링 `6487A280…=424291|…` 수신·회신 `RESULT=1|…|CASH=` ; DB `RAY_CashLog` -5,900(stock 2940), `RC_CarInfo` 12585 CarID 3 행 추가, `RAY_CashBalance` 차감 |
| V3 | 같은 차 재구입 | `PrBuyCar{2}`(`stAlreadyHasCar`) |

---

## 2. N3 우편

### 2.1 결론
- (a) 수신 통지: 580 GS 는 메일 송신 때 수신자에게 아무것도 보내지 않는다. 각 세션이 **60초마다** `GetRecentIDX` 로 최신 MailIDX 를 확인하고 바뀌었으면 목록을 다시 읽어 `PcUpdateMail` 을 보낸다. 29차에서도 이 경로로 왔다(최대 60초 지연). 결함이 아니라 580 규칙이다. 지연을 줄이려면 DLL 에 짧은 확인 주기를 추가한다(`임의`, 2.5).
- (b) 메일이 사라지고 다른 본문이 뜸: `GetMailList` 11번째 열이 627 클라에서 MailInfo `+44`("목록에 남길 메일/미수령 첨부" 플래그)로 쓰이는데 작업 DB 가 `MoneyType`(항상 0)을 넣는다. 627 클라는 메일 상태가 바뀌는 순간(읽음 처리) `+44==0` 인 메일을 목록과 관리자 벡터에서 지운다. **SQL `GetMailList` 열 11 수정**이 수정 위치다. 패킷·GS 수정 없음.

### 2.2 패킷 레이아웃 (전부 580 = 627, 정적 확인: `_work\layout-tool\layout.py GS <클래스>` 판정 SAME)

`PcUpdateMail` `0x1D500499`(GS write `0x00422030` / CL627 read `0x00418206`):

| 필드 | 타입·폭 | 580 | 627 | 근거 | 상태 |
| --- | --- | --- | --- | --- | --- |
| +20 총 메일 수 | u32 | `session+0xFC4`(30개 초과면 30으로 자름) | `mgr+12` | `GS 0x005723C0`, `CL627 0x0053281D` | 확인 |
| +24 미읽음 수 | u32 | `MailState==2` 개수 | `mgr+16`(아이콘 옆 숫자) | 같음 | 확인 |
| +28 목록 | u32 길이 + 바이트 블롭, 블롭 안에 `vector<typed MailInfo>` | 별도 메모리 스트림에 직렬화 후 bytes32 | 같음 | `GS 0x00422030`, `CL627 0x00418206` | 확인 |

`MailInfo` `0x0D4A030F`(GS write `0x004209F0` / CL627 read `0x00417BD3`):

| 오프셋 | 필드 | 타입 | GetMailList 열(580 채움 `GS 0x005723C0`) | 627 클라 사용 | 상태 |
| --- | --- | --- | --- | --- | --- |
| +12 | MailIDX | u32 | 1 int | 식별자(`0x00531F8D`, `0x00532C3E`, `0x0082A10E` 모두 +12 로 찾음) | 확인 |
| +16 | FromCharacterID | u32 | 2 int | 보낸이 | 확인 |
| +20 | 보낸이 이름 | wstr(u32 글자수 + UTF-16LE) | 3 nvarchar | 표시 | 확인 |
| +24 | 제목 | wstr | 4 nvarchar | 표시 | 확인 |
| +28 | 본문 | wstr | 5 nvarchar | 표시 | 확인 |
| +32 | 날짜 | u16 + u16 | 6 smalldatetime | 정렬 보조, 표시 | 확인(폭) |
| +36 | MailType | u8 | 7 tinyint | /100, %100 으로 분류(2=판매/첨부 계열) | 확인 |
| +37 | MailState | u8 | 8 tinyint | 2 미읽음, 1 읽음, 0 삭제(클라에서 제거). 정렬 1순위(내림차순) | 확인 |
| +38 | AttachType | u8 | 9 tinyint | 1 돈, 2·3 아이템 | 확인 |
| +40 | AttachMoney | u32 | 10 int | 표시 | 확인 |
| **+44** | **보관/미수령 플래그** | **u8** | **11 tinyint (작업 DB = `MoneyType`, 0)** | **0 이면 상태 변화 때 제거(`0x0082A2DF`), ≠0 이고 MailType%100==2 이면 첨부칸 표시(`0x00824A42` 505행), 목록 첨부 아이콘(`0x0082A3FA` 684행). 첨부 수령 성공 때 클라가 0 으로 바꿈(`0x00532F9E`)** | 확인(사용) / 이름은 추론 |
| +48 | 첨부 ItemID | u32 | `GetAttachmentItemID` 출력(MailType%100==2 && AttachType∈{2,3}) | 첨부 아이콘 | 확인 |

`PqSetMailState` `{+20 u32 MailIDX, +24 u8 상태}`, `PrSetMailState` `{+20 u32 MailIDX, +24 u8 상태, +25 u8 성공}` — 580=627. 클라 송신: 목록 더블클릭 `0x00829F9B` → `0x00531F8D`(상태 2 인 메일만, 새 상태 1), 읽기창 삭제 → `0x005320D7`(상태 1 인 메일만, 새 상태 0). `정적 확인`.

`PqGetAttachItem`/`PrGetAttachItem`, `PqMoveAttachItem`/`PrMoveAttachItem`, `PqSendMail`/`PrSendMail`: 변경 없음(`handlers-part2.md` 행 115~118, changed-master 미포함). 이번 범위에서 새로 대조할 차이 없음.

### 2.3 (b) 원인 상세 (정적 확인 + 실기 근거)

1. 수신 직후 클라 목록: `PcUpdateMail` 처리 `0x0053281D` 가 상태 내림차순(같으면 날짜)으로 정렬 → [76(상태 2), 66(상태 1)]. 캡처 `s29-f-mail-a-open3.png` 와 일치(미읽음 1).
2. 76 더블클릭 → `0x00829F9B`: 읽기창에 그 행의 메일 객체(`행+0x1F0`)를 넣고(`0x00824A42`), `PqSetMailState{76,1}` 송신.
3. GS `0x00589380` → `SetMailState(76,1)` 성공(작업 DB: `@@ROWCOUNT=1 → @Result=0`) → `PrSetMailState{76,1,1}`. DB 76 = 1(실기 근거).
4. 클라 `0x00532C3E`: +25≠0, 상태 2→1, 미읽음 수 감소, 변경 카운터 `mgr+4`(`0x0119002C`) 증가. (캡처: 미읽음 0)
5. 목록 창 갱신 `0x00829DC2` → 카운터가 바뀌었으므로 `0x0082A10E`: 화면 행마다 관리자 벡터에서 같은 MailIDX 를 찾고, **`byte [mail+0x2C] == 0` 이면 그 행을 지우고(`0x00ED0305`) 관리자 벡터에서도 지운다(`0x00D7E169`)**; 읽기창이 그 메일이면 다시 그린다(`0x00824A42`).
6. 작업 DB `GetMailList` 열 11 = `MoneyType` = 0 → 76 의 +44 = 0 → 76 삭제. 66 도 +44=0 이지만, 행 i 를 지운 뒤 i++ 로 넘어가는 루프라 같은 회차에 바로 다음 행(66)은 검사되지 않아 남았다(`0x0082A3ED` jmp, `0x0082A142` 루프).
7. 읽기창에 66 이 보인 것: 5단계에서 76 객체의 참조가 행·관리자 양쪽에서 풀린 뒤 다시 그려지는 경로 또는 하니스의 두 번째 클릭이 앞당겨진 행(66)을 연 것으로 추론. 어느 쪽인지는 `미확인`이나 원인(+44=0 삭제)이 같으므로 열 11 수정으로 함께 사라져야 한다.

### 2.4 DB 계약 (SQL 담당 = `sql-impl`)

`GameDB00.dbo.GetMailList @CharacterID int` — 580 계약(contracts-gs-merged 164): 결과셋 1개, 11열 `int, int, nvarchar, nvarchar, nvarchar, smalldatetime, tinyint, tinyint, tinyint, int, tinyint`, `RETURN 0` 필수(`0x00551300`), 실패 시 ForcedLogOut 6602. 서버는 11열 모두 읽어 MailInfo 에 그대로 옮긴다(버리는 열 없음). 상태 ≥3 행은 서버가 버린다.

| 열 | 현재 | 바꿀 것 |
| --- | --- | --- |
| 1~10 | MailIDX, FromCharacterID, SenderName, Subject, Content, ReceiveDate, MailType, MailState, AttachmentType, AttachmentMoney | 그대로 |
| **11** | `MoneyType`(0) | **`CONVERT(tinyint,1)`** — 목록에 내보내는 모든 행에 1. 열 이름은 자유(예: `KeepFlag`) |
| WHERE | `MailState IN(1,2)` | 추가: **첨부가 있었고 전부 수령된 메일은 내보내지 않는다** — `AND NOT ((ItemID>0 OR AttachMoney>0) AND (ItemID=0 OR ItemClaimed=1) AND (AttachMoney=0 OR MoneyClaimed=1))`. `임의`: 627 클라가 첨부 수령 성공 때 +44 를 0 으로 바꿔 그 메일을 목록에서 지우므로(`0x00532F9E` → `0x0082A10E`), 재접속·재적재 뒤에도 같은 상태가 되게 맞춘다 |

`SetMailState` 는 그대로 둔다(성공 판정 `@Result=0`, RETURN 0 — 실기에서 성공으로 동작). 다른 메일 프로시저(`GetAttachmentItem`, `GetAttachmentItemID`, `MoveAttachItem2CarInventory`, `MoveAttachMoney2CharacterMoney`, `GetRecentIDX`) 변경 없음.

주의: 30개 초과 자르기·자동 반송(`0x005723C0`, MailType==2 && AttachType≠0 && 3일 경과 && MailType/100==0 → SetMailState)은 열 11 과 무관.

### 2.5 (a) 즉시 통지 — 선택 개선 (`adapter-impl`, `임의`)

580 경로(정적 확인):
- 세션 생성자 `GS 0x0054F480` 이 타이머 6100(60,000ms, 반복)과 6101(500ms, 반복)을 건다(`sub_7657F0(6100,60000,0)`, `sub_7657F0(6101,500,0)`).
- 세션 타이머 처리 `GS 0x00566870` thiscall(ecx=세션, u32 타이머 id): 0x17D4(6100) → `PqKeepAlive`(627 이름 `PcTimeSync_GS` 로 관찰) 송신 … `0x00566780(세션)` 호출. 0x17D5(6101) → `0x00664CA0`.
- `0x00566780` thiscall(ecx=세션): `session+0xAA4`(CharacterID)≠0 이면 `GetRecentIDX(@CharacterID, @RecentMailIDX OUT, @RecentGiftIDX OUT)` → 메일 최대 IDX 가 `session[909]`(+0xE34)와 다르면 저장하고 `0x005723C0`(GetMailList → `PcUpdateMail`), 선물 최대 IDX 가 `session[910]`(+0xE38)와 다르면 `0x00572E00`(GetGift → `PcUpdateGift`).

권장 패치(세션 스레드 안에서만 실행, 새 타이머·스레드 간 호출 없음):
- `0x00566870` 디투어. 원래 처리 **전에** `a2 == 0x17D5`(6101, 500ms)이면 세션별 카운터를 올리고, **10회(5초, `임의`)마다** `0x00566780(세션)` 을 한 번 호출. 그 뒤 원래 함수를 그대로 실행.
- 세션별 카운터는 DLL 쪽 표(세션 포인터 키) 또는 `0x00566780` 이 쓰지 않는 세션 여유 필드가 없으므로 DLL 표를 권한다. 세션 종료(`onDisconnected 0x00551930`) 때 항목 제거.
- 비용: 접속 세션당 5초마다 `GetRecentIDX` 1회(인덱스 조회 2개).
- 스위치 이름 예: `mail_poll_fast`(개발 스위치 규칙에 맞춰 기본 켬).
- 하지 말 것: 송신자 스레드에서 수신자 세션의 `0x00566780` 을 직접 부르기(세션 필드 경쟁). 6100 주기 자체를 줄이기(같은 틱에서 keep-alive·캐릭터 정보 변경·`0x005A6E90`·`0x005B58F0` 도 돈다).

### 2.6 검증

| # | 관찰 | 통과 기준 |
| --- | --- | --- |
| V1 | SQL 수정 후 `EXEC GameDB00.dbo.GetMailList 12579` | 11열째가 모두 1, 첨부 다 받은 메일 없음 |
| V2 | 12579 메신저 → 메일 탭 → 미읽음 메일 더블클릭 | 그 메일 본문이 뜨고 목록에 **남은 채** 아이콘만 읽음으로 바뀜, 미읽음 수 감소. tx `PqSetMailState{id,1}`, rx `PrSetMailState`. DB MailState 1 |
| V3 | 76 첨부(쇳가루) 받기 | rx `PrGetAttachItem`(1항목), tx `PqMoveAttachItem` → rx `PrMoveAttachItem{76,0}`, `PcUpdateInventory`; 클라 목록에서 76 사라짐(클라 원본 동작), DB `ItemClaimed=1`, 재접속 뒤에도 목록에 없음 |
| V4 | 읽은 메일 삭제 | tx `PqSetMailState{id,0}` → 목록에서 제거, DB MailState 0 |
| V5 | (a) 패치 전: 12585 → 12579 송신 시각과 12579 `PcUpdateMail` 수신 시각 차 | ≤ 60초이고 `PcTimeSync_GS` 와 같은 ms(현재 설계 확인). 패치 후 ≤ 5초 |

---

## 3. 변환 결과 "받기" 거절

### 3.1 결론
"받기"(`button_get`)는 결과칸 아이템을 물품창(차고)에서 **같은 아이템이 있고 자리가 남은 칸**으로 겹쳐 넣도록 `PqMoveInventoryItem`(일련번호 1개, target=같은 ItemID)을 보낸다. 네이티브 DLL `move_serial_gate`(`h_invmove.cpp`)가 이 요청에 580 검증기 `0x00535D70` 전체를 부르는데, 이 검증기는 **target≠0 이면 출발 코드 5(결과 상자 = 종류 3 컨테이너)를 무조건 거절**한다(580 원본 결함; 580 은 일련번호가 있는 요청에 이 검증기를 부르지 않아 드러나지 않았다). 드래그는 빈 칸(target=0)이라 통과한다. `RC627_InventoryCapacity`(종류 3 = 3칸)·스택 한도·시험 데이터와는 무관하다. **수정 위치: GS DLL `wire_invmove.h`/`h_invmove.cpp` 의 게이트 규칙.**

### 3.2 요청 레이아웃과 29차 값 (정적 확인 + 실기 근거)

`PqMoveInventoryItem` `0x4B8707B5`(580=627, 처리 `GS 0x0055EC20`):

| 오프셋 | 필드 | 29차 "받기" 값 | 29차 드래그 값 |
| --- | --- | --- | --- |
| +20 | vector<u64> 일련번호 | 1개 | 1개 |
| +32 | fromInvIdx u32 | 100001993(종류 3 결과 상자, 검증기 코드 5) | 같음 |
| +36 | fromSlot u8 | 0 | 0 |
| +40 | itemId u32 | 11838(쇳가루) | 11838 |
| +56 | toInvIdx u32 | 100001992(차고, 코드 2) | 100001992 |
| +60 | toSlot u8 | 18(11838 2개가 있던 칸) | 29(빈 칸) |
| +64 | target itemId u32 | **11838** | **0** |
| +68 | u8 대상 귀속 | (미캡처) | |
| +72 | u32 토큰 | (미캡처) | |

GS 로그 11:05:28 / 10:57:30: "refused … from 100001993 (code 5) cell 0 to 100001992 (code 2) cell 18, target item 11838: the validator 0x535D70 refuses it". 앞선 10:02:29 "2 serial(s) passes … box cell 1 to garage cell 18" 은 그때 칸 18 이 비어 target=0 이었기 때문(추론).

### 3.3 검증기 `GS 0x00535D70` (정적 확인)

thiscall(ecx=session+0xAE0, from, u8 fromCell, item, to, u8 toCell, target) retn 18h → al.

1. 출발 코드 v20: 차고 2, 장착 1, 트렁크 3, **결과 상자(`[5]`) 5**, 창고 4. 도착 코드 v14 도 같은 사슬(도착이 상자면 v20 에 5 를 쓰는 원본 오기 — 상자로의 이동은 거절, 의도대로 둠).
2. `switch(v14)`: 도착 차고(2) ← 출발 1·2·5 허용 → `LABEL_65`.
3. `LABEL_65`: **target==0 → 1(허용)**. **target≠0 → `switch(v20)`: 1 은 부품 칸 검사, 2·3·4 → 1, 그 밖(5 포함) → 0.**

→ 출발 5 + target≠0 은 항상 0. `정적 확인`(의사코드 `case 2: case 3: case 4: result = 1; default: result = 0;`).

### 3.4 메울 위치 (`adapter-impl`)

파일: `WORK\native627\src\gs\wire_invmove.h`(규칙), `h_invmove.cpp`(호출), 테스트 `native627\tests\gs_tests_invmove.cpp`.

`move_serial_gate_rule` 의 2단계(검증기 호출)를 다음으로 바꾼다:

| 조건 | 지금 | 바꿀 것 |
| --- | --- | --- |
| `from_code == kMvBox5` && `to_code == kMvGarage` && `target != 0` | 검증기(…, target) → 항상 거절 | **검증기를 target=0 으로 호출**한 결과로 판정(=출발·도착 표 + target 없는 이동과 같은 규칙). 겹치기 가능 여부(같은 아이템·스택 한도·귀속)는 580 일련번호 경로 C(`0x0055EC20`: target 이 있으면 `itemId==target && 귀속 일치`만 남김)와 `MergeCarInventoryItem`(같은 아이템만, `RC_GetItemList.MaxStackCnt` 한도)이 이미 검사한다 |
| 그 밖 | 그대로 | 그대로 |

구현 메모:
- `move_serial_gate` 의 람다에서 `target` 대신 `(from_code == kMvBox5 && to_code == kMvGarage) ? 0 : target` 를 넘기는 것이 최소 변경. 로그 문구에 "box→garage stack: validator asked without target (580 0x535D70 refuses every box source with a target)" 류를 1회 남긴다.
- 원본 결함 성격이므로 `임의` 아님: 580 이 이 요청을 검사 없이 통과시키던 동작(서버 원래 결과)을 복원하면서 출발·도착 표 검사는 유지하는 것.
- `saber_unequip`(0x535EB1 패치), `trunk_nondeal_skip`, `RC627_InventoryCapacity` 는 건드리지 않는다.
- 단위 테스트: (5→2, target=11838) 통과, (5→2, target=0) 통과, (5→4 창고) 거절, (2→5) 거절, (1→2, target≠0) 기존대로 검증기 판정.

SQL: 변경 없음. 참고로 `MergeCarInventoryItem`(정의 읽음)은 출발 칸 < `RC627_InventoryCapacity`(종류 3 = 3)와 도착 칸 행 수+1 ≤ 스택 한도를 본다 — "받기"의 출발 칸 0..2 와 맞다.

### 3.5 검증

| # | 관찰 | 통과 기준 |
| --- | --- | --- |
| V1 | 차고에 11838 이 한도 미만으로 있는 칸을 두고 요리(쇳가루) → "받기" | GS 로그에 refused 없음(pass 또는 새 로그), rx `PrMoveInventoryItem{…,1}`, `PcUpdateInventory`×2, 결과칸 비고 창 state 0. DB: 결과 상자 행이 차고의 그 칸으로 이동(같은 칸 행 수 +1) |
| V2 | 같은 아이템 칸이 한도(10)로 꽉 찬 상태에서 "받기" | 클라가 다른 칸을 고르거나 `stNoInventorySlot`; 서버로 가면 `MergeCarInventoryItem` 거절 → 결과 0(정상 거절) |
| V3 | 결과칸 → 창고 드래그 | 여전히 거절(표: 창고 ← 차고·창고만) |

---

## 4. 남은 불확실성 (영향 큰 순)

1. **MailInfo +44 의 원래 의미**(이름·원본 값). 클라 사용처 3곳으로 "0 = 목록에서 빼도 되는 메일, 첨부 수령 시 0" 까지는 정적 확인. 원래 627 서버가 첨부 없는 일반 메일에도 1 을 보냈는지는 `추론`(0 이면 읽는 순간 사라지므로). 2.6 V2 로 판정.
2. **첨부 다 받은 메일을 목록에서 빼는 규칙**(2.4 WHERE 추가)은 `임의`. 남겨 두고 싶으면 WHERE 추가만 빼면 된다(그 경우 클라는 수령 직후 목록에서 지우고 다음 `PcUpdateMail` 때 다시 보여 준다).
3. N1 의 세 번째 구입(10:52:21)이 sparrow 였는지 `미확인`(쿠폰 질의 없음). 1.6 V1·V2 에서 CarID 3 이 아닌 캐시 차로도 한 번 사 보면 갈린다. CarID 가 다른데 결과 3 이면 이 명세 1절은 틀린 것이고 그 차 CarID 의 미수령 선물 유무를 DB 로 본다.
4. 읽기창에 66 이 보인 정확한 경로(2.3 의 7) `미확인`. 열 11 수정 후 재현되면 `CL627 0x0082A3E6` 에 중단점을 걸어 넘어가는 메일 객체(+12)를 본다.
5. 2.5 즉시 통지는 선택. 디투어 대상 `0x00566870` 의 프롤로그 바이트는 구현 때 `hook_table` 규칙으로 고정할 것(여기서는 읽지 않음).
6. 캐시 차의 실제 완료(`PcBuyCashPending` → DLL 즉시 완료 → `NW_BuyCashCar`)는 실제 클라로 아직 통과한 적 없다(4·5차 하니스만). 1.6 V2 가 첫 실기 판정.

## 5. 근거 파일

- 29차: `WORK\verify-20261125\native-stage29-live.md`, `WORK\native-stage29-live-1\billing-session1.log`·`billing-session2.log`, `WORK\native-stage29-B\client-a.ndjson`(3101·3136·3137행), `WORK\server\GameServer\log\rc627_gs.log`(19312~19315, 19655행), 캡처 `WORK\verify-20261125\shots\s29-f-mail-a-open3.png`, `s29-f-mail-a-read.png`.
- 580 의사코드: `580server2\evidence\GameServer\pseudocode.ndjson.gz` — `0x0060D820`, `0x00625D90`, `0x005C4B40`, `0x004A9FB0`, `0x00589380`, `0x00551270`, `0x005723C0`, `0x00566780`, `0x00566870`, `0x0054F480`, `0x00535D70`, `0x0043F080`.
- 627 의사코드: `627-original-analysis\evidence\Raycity627KR-recovered\pseudocode.ndjson.gz` — `0x00C3B127`, `0x0053281D`, `0x00532C3E`, `0x00531F8D`, `0x005320D7`, `0x00532F9E`, `0x00829F9B`, `0x00829DC2`, `0x0082A10E`(디스어셈블리 `0x0082A2DF`~`0x0082A3E6` 확인), `0x0082A3FA`, `0x00824A42`.
- DLL: `WORK\native627\src\gs\h_cash.cpp`, `hook_table_cash.h`, `h_wire.cpp`, `codec\login_codec.cpp`, `h_rowowner.cpp`, `h_invmove.cpp`, `wire_invmove.h`.
- DB(읽기): `GameDB00.dbo.GetGift`, `ChkExistCarID`, `SetGiftState`, `AcceptGiftCashCar`, `GetMailList`, `SetMailState`, `GetRecentIDX`, `GetAttachmentItem(ID)`, `MergeCarInventoryItem`, `RC627_StockGift`, `RC627_Mail`; `GameDefinition.dbo.RC627_StockPurchasable`, `RC627_StockStageCar`.
