# 30차 결함 1~4 원인과 수정 명세 (룬 합성, 우편 첨부·대금 청구, 변환 실패 보상 라벨, 2차 비밀번호)

작성 2026-11-26, 해석 담당(re-analyst). 코드·DB·IDA는 바꾸지 않았다. 실기는 돌리지 않았다(30차 보고서·로그·DB 를 읽기만 함).
표기: `정적 확인`(580 GS `580server2\evidence\GameServer\pseudocode.ndjson.gz` / 627 클라 `Raycity627KR-recovered\pseudocode.ndjson.gz` 에서 직접 읽음) / `DB 확인`(작업 DB 를 `q.sh` 로 읽음) / `실기 근거`(30차 로그·DB 기록) / `추론` / `미확인`. 원본 규칙이 없는 값은 `임의`.

## 0. 기존 문서와 다른 점 (먼저 읽을 것)

| # | 기존 주장 | 이 명세 | 근거 |
| --- | --- | --- | --- |
| 1 | `round28-defects.md` 1.2 표: "종류 26 = 세이버, 125 = 쥬얼" | **반대다. 26 = 쥬얼, 125 = 세이버, 36 = 룬.** 표의 분기 규칙(어느 함수로 가는지, 개수 계산)은 맞고 라벨만 뒤바뀌었다. 정정하면: 쥬얼+쥬얼 실패 → 14625(조각난 쥬얼), 세이버+세이버(또는 룬이 앞 칸인 룬 합성) 실패 → 12903(파괴의 결정). 30차 관찰(쥬얼 실패 = 14625 ×1)은 **원본대로(결함 아님)** | `DB 확인` `RC_GetItemList`(14575/14576 type 26, 18937/18927 type 125, 18926/18940 type 36); `정적 확인` `GS 0x004851E0`·`0x00485FE0` 이 26 끼리는 "옵션+1"(쥬얼 단계), 125 는 "슬롯 0→1 열기", 36+125 는 "룬 값 삽입"으로 처리 |
| 2 | 30차 N5 추정: "SetItemConversion 이 룬+세이버 경로에서 옵션을 쓰지 않음" | **SQL·GS 경로는 정상이다.** 580 GS 는 룬 행의 옵션 3개를 10비트씩 묶어 세이버의 빈 슬롯(값 1)에 넣는데, 합성에 쓴 룬 18926 행(1293780)의 옵션이 `0,0,0` 이어서 묶은 값 0 이 슬롯 1 자리에 들어갔다(1→0). **원인은 옵션 없이 만들어진 룬 행(시험 데이터)** | `실기 근거` 백업 `s30-prep1-backup-20261126-113501.json`(1293780: 18926, 옵션 0,0,0); `DB 확인` 지금 남은 룬 행 2개(18940) 모두 0,0,0 |
| 3 | `round29-defects.md` 2.4: "`GetMailList` 열 11 만 고치면 첨부 수령 해결" | 열 11 은 **첨부칸 표시 조건으로는 충분**(지금 설치본 = 1). 그러나 대금 청구(착불)는 SQL 3곳이 원본 의미와 반대로 짜여 있다: `SendMail` 이 착불 금액을 **보내는 쪽에서 빼고**, `MoveAttachItem2CarInventory` 는 받는 쪽에서 안 빼며, `MoveAttachMoney2CharacterMoney` 는 착불 금액을 받는 쪽이 공짜로 가져가게 둔다 | `정적 확인` CL `0x00820486`(보내기 창), `0x00822AB8`(수령 클릭), `0x00824A42`(읽기창); `DB 확인` 프로시저 본문 |
| 4 | (새 발견) | 경매 판매대금 메일(`MailType 15`)은 627 읽기창에서 첨부칸이 **보이지 않는다**(조건 `MailType%100==2`). 판매대금을 UI 로 받을 수 없다 | `정적 확인` CL `0x00824A42` 505행; `DB 확인` 메일 78·79 = RewardSource 102, MailType 15 |

---

## 1. 룬 합성: 세이버 옵션이 0 이 됨

### 1.1 결론
580 GS 의 룬 장착 규칙은 "세이버의 옵션 dword 중 값이 1 인(열린 빈) 슬롯 하나를 룬 값 `opt3 | opt2<<10 | opt1<<20` 으로 바꾼다"이다. 30차의 룬 18926 행은 옵션이 0,0,0 이라 룬 값이 0 이었고, 세이버(1,0,0)의 슬롯 1 이 0 으로 바뀌어 (0,0,0)이 됐다. 확률 1000(항상 성공)이라 "강화에 성공" 메시지와 룬 소모는 원본 흐름 그대로다. **수정: 옵션 없는 룬 행을 굴려 채우는 SQL 데이터 보정(필수) + 옵션 없는 룬을 거절하는 DLL 방어(선택, 임의).** DLL `rune`(PqRemoveRuneItem)과 `ApplyItemTransform627` 은 이 경로와 무관하다(룬 장착은 `PqConversionItem`).

### 1.2 패킷 (`PqConversionItem` `0x00811BA8` 송신 / GS `0x005F0830` 처리, 580=627)

| 오프셋 | 필드 | 타입 | 627 클라 값 | 상태 |
| --- | --- | --- | --- | --- |
| +20 | CarInventoryIDX | u32 | 변환 창 첫 칸(`창[141]`) 아이템의 컨테이너(+528) | 정적 확인 |
| +24 | 아이템 A 일련번호 | u64 | 첫 칸 아이템(+16/+20). **B 정의 종류가 104·105·106·108·109·110·112·114(외형)일 때만 A·B 를 바꿔 넣음**(`0x0048E7AD`) | 정적 확인 |
| +32 | 아이템 B 일련번호 | u64 | 둘째 칸(`창[142]`) 아이템 | 정적 확인 |

세이버·룬·쥬얼은 외형 종류가 아니므로 **A = 창에 먼저 올린 칸, B = 둘째 칸**. 어느 아이템이 어느 칸에 들어가는지(드래그 순서인지 종류별 고정 칸인지)는 `미확인`.

### 1.3 580 GS 처리 (`정적 확인`)

`0x005F0830`: A·B 레코드와 정의를 찾고 **둘 중 하나라도 종류 125(세이버)** → `0x005EF650(정의A, 정의B, 레코드A, 레코드B)`, 아니면 `0x005EFE80`.

`0x005EF650`:
1. `정의A.종류 != 125` 이거나 (`정의B.종류 == 125` && B 레코드 옵션에 0 아닌 슬롯이 있음) 이면 **레코드만** 바꾼다(정의 인자 a3/a4 는 그대로). → 유지 대상(MA) a5 = 세이버, 소모 재료(0x) a6 = 룬(또는 강화 안 된 세이버).
2. `0x004851E0(a5, a6)` ≠ 0 이면 `PrConversionItem{2}`. 세이버+룬 쌍은 **세이버 옵션에 값 1 인 슬롯이 있어야**(`0x00488200`) 0, 없으면 14. 세이버+세이버 쌍은 둘 중 하나가 0,0,0 이어야 하고 같은 ItemID, `정의+24`(=`unknow6`, 18937 = 3) > 0 아닌 슬롯 수.
3. `0x00485FE0(a5, a6, out[3])`: 세이버(a2)+룬(a3) → out = 세이버 옵션, `0x00486510(out, 1, 0x00488380(룬 옵션))` = **값이 1 인 첫 dword 를 `룬opt[2] | 룬opt[1]<<10 | 룬opt[0]<<20` 으로 교체**. 세이버+세이버 → 옵션 있는 쪽 옵션에서 값 0 인 첫 dword 를 1 로(슬롯 열기).
4. 확률 `v101 = 1000`; **`정의B.종류 == 125` 일 때만** `v101 = 0x00486D60(out, 정의A+24, &개수)`: out 의 0 아닌 dword 수 n 과 `정의A+24` 값 g 로 (n,g)=(1,1)→900/5개, (1,2)→800/6, (1,3)→700/7, (2,2)→700/7, (2,3)→600/8, (3,3)→500/9, 그 밖 1000/0.
5. `rand%1000 > v101` → 실패: 보상 12903 × 개수, 컨테이너 `session[701]`(종류 3 결과 상자). 성공이면 `SetItemConversion(@IsSuccess=0, @ConversionType=5(세이버+룬) 또는 4(세이버+세이버), @_MA_Rew* = out)`.

→ 세이버(A)+룬(B): 정의B=룬(36) → v101=1000, **항상 성공**. 룬(A)+세이버(B): v101 = 룬 등급(18926 = 1, 18940 = 3)과 결과 슬롯 수로 정해져 10~30% 실패 → 12903.

### 1.4 30차 실제 값 (`실기 근거` + `DB 확인`)

| 행 | 아이템 | 합성 전 옵션 | 비고 |
| --- | --- | --- | --- |
| 1294044 | 세이버 18937 | 1,0,0 (직전 세이버+세이버 성공으로 슬롯 1 개 열림) | MA |
| 1293780 | 파워 룬 18926 | **0,0,0** | 0x, 소모됨 |
| 결과 | 세이버 | 0,0,0 | `0x00486510` 이 값 1 을 룬 값 0 으로 바꿈 |

`SetItemConversion` 본문(DB 확인)은 GS 가 준 `@_MA_RewItemOption1..3` 을 그대로 쓴다 — 결함 아님.

### 1.5 옵션 인코딩 (`정적 확인` + `DB 확인`)

- 룬 아이템 행: `ItemOption1..3` = 옵션 ID 3개(각 < 1024). 등급(`unknow6`) 18926 = 1(옵션1 만), 18938·18939 = 2, 18940~18942 = 3. 그룹 표 `GameDefinition.RC627_RuneItemGroup`(18926 → 44·45·46, 18940 → 53·54·55), 옵션 표 `RC627_RuneGroupOption`(44 = 543~551, 53 = 630~640, 54 = 641~651, 55 = 652~656).
- 세이버 행: 옵션 dword 3개가 슬롯. 0 = 잠김, 1 = 열린 빈 슬롯, 그 밖 = 룬 값. 627 클라 해석 `0x0048F76C`: bits 20..29 → 첫 옵션(0 이면 슬롯 비어 있음으로 보고 나머지도 0), bits 10..19, bits 0..9.
- 예: `0x28DA0678` = (653, 641, 632) = 그룹 55·54·53 = **유니크 람다 룬 18940** 의 값(18927 연습용 세이버 행들의 슬롯 1).

### 1.6 성공 시 기대 결과

| 조합(A, B) | 기대 |
| --- | --- |
| 세이버(1,0,0) + 18926(o1,0,0), o1∈543~569 | 항상 성공, 세이버 = (o1<<20, 0, 0) — 예 o1=545 → `0x22100000`; 룬 행 삭제 |
| 세이버(1,0,0) + 18940(o1,o2,o3) | 항상 성공, 세이버 = (o1<<20 \| o2<<10 \| o3, 0, 0) |
| 룬 + 세이버(순서 반대) | 18926: 90% 성공 / 10% 실패(룬 소모, 세이버 그대로, 12903 ×5), 18940: 70% / 30%(×7) |
| 세이버(0,0,0) + 룬 | `PrConversionItem{2}`(열린 슬롯 없음, 소모 없음) |

**18926 과 18940 의 차이**: 등급(옵션 개수 1 vs 3)과 룬 값의 하위 20비트(18926 은 0)뿐이고 GS 경로는 같다. 30차에 18940 은 합성하지 않았다(경매로 넘어감). 지금 DB 의 18940 두 행(1294050, 1273266)도 옵션 0,0,0 이라 **넣으면 같은 결함이 난다**.

### 1.7 메울 위치

**SQL (`sql-impl`) — 필수, 데이터 보정**
1. 서버 정지 상태에서. 대상 행을 백업한 뒤:
   ```sql
   -- 대상: GameDB00.dbo.RC_GetInventoryItem 중 정의 type=36 AND unknow6>0 AND ItemOption1=0
   -- 각 행: EXEC GameDB00.dbo.RC627_RollItemOptions @ItemID, @o1 OUT, @o2 OUT, @o3 OUT;
   --        UPDATE ... SET ItemOption1=@o1, ItemOption2=@o2, ItemOption3=@o3 WHERE InventoryItemIDX=@id
   ```
   (`RC627_RollItemOptions` 서명 DB 확인: `@ItemID int, @Option1/2/3 int OUTPUT`; 룬은 그룹을 NEWID 순으로 최대 등급 개 골라 옵션1부터 채움 → 옵션1 ≠ 0 보장.)
2. 같은 조건을 경매 보관 행(`RC627_Auction` 의 아이템 옵션 열이 있으면)과 우편 첨부(`RC627_Mail.ItemOption1..3`, ItemID 가 룬인 행)에도 적용.
3. 시험 하니스·prep 스크립트가 룬을 넣을 때 `RC627_GrantInventoryReward`(굴림 포함) 또는 `RC627_RollItemOptions` 를 쓰게 한다(직접 INSERT 금지). 이것은 verifier 쪽 규칙으로 전달.

**DLL (`adapter-impl`) — 선택, `임의` 방어** (`native627\src\gs\`, 새 영역 또는 `h_rune.cpp` 옆)
- 대상: `GS 0x005EF6AF` 의 `call 0x004851E0`(cdecl 3인자: `push 0x9649A8 / push a5 / push a6` 순서의 역 — 실제 바이트 `52 8B 45 14 50 68 A8 49 96 00 E8 2C 5B E9 FF 83 C4 0C`, 정리 `add esp,0Ch`). 이 함수 안의 유일한 호출(정적 확인: `0x5EF650..0x5EFE80` 의 E8 → `0x4851E0` 은 이것 하나).
- 래퍼: 원래 함수를 부르고 결과가 0 이면, 두 레코드의 정의 종류(+24 ItemID → `0x00483610`, 정의 +22)를 보고 **한쪽이 125 이고 다른 쪽이 36 이며 룬 레코드 +40 dword(옵션1)가 0 이거나 옵션 중 하나라도 ≥ 1024** 이면 14 를 돌려준다(→ GS 가 `PrConversionItem{2}` "변환 실패", 아무것도 소모하지 않음). 그 밖은 원래 결과.
- 로그 1회: "rune insert refused: rune item %u has no option (580 would wipe the saber slot)".
- 이유: 580 은 이 검사를 하지 않는다. 옵션 없는 룬이 어떤 경로로든 생기면 세이버 슬롯을 지운다. 원본 627 서버 동작은 `미확인`.

### 1.8 검증 (`verifier`)

| # | 조작 | 통과 기준 |
| --- | --- | --- |
| V1 | 보정 후 `SELECT … FROM RC_GetInventoryItem i JOIN RC_GetItemList d … WHERE d.type=36` | 모든 룬 행 옵션1 ≠ 0, 18940 은 옵션 3개가 각각 630~640/641~651/652~656 중 서로 다른 그룹 |
| V2 | 세이버(옵션 1,0,0)를 변환 창 **첫 칸**, 룬 18926 을 둘째 칸 → 만들기 | `PrConversionItem{0}`, DB 세이버 옵션1 = 룬옵션1<<20, 룬 행 삭제. 세이버 툴팁에 룬 옵션 표시 |
| V3 | 같은 조작을 18940 으로 | 옵션1 = o1<<20\|o2<<10\|o3, 툴팁 3옵션 |
| V4 | 순서를 바꿔(룬 첫 칸) 여러 번 | 가끔 `PrConversionItem{1}` + 결과칸 12903(×5 / 18940 이면 ×7) → "받기" — 이 결과가 나오면 1.2 의 칸 순서 추론이 맞음 |
| V5 | (DLL 방어 시) 옵션 0 룬을 일부러 만들어 합성 | `PrConversionItem{2}`, 세이버·룬 행 불변, GS 로그 1줄 |

---

## 2. 우편 첨부: (a) 첨부칸 미표시, (b) 대금 청구 미차감

### 2.1 결론
- (a) **`GetMailList` 열 11 = 1 로 해결된다**(지금 설치본, `DB 확인`). 627 읽기창의 첨부칸 표시 조건은 `MailType%100 == 2 && MailInfo+44 != 0` 하나뿐이고 메일 본문 응답(`PrGetAttachItem`)의 레이아웃 차이는 없다(580=627, `round29` 2.2). 단 판매대금 메일(MailType 15)은 이 조건을 못 넘는다(2.6).
- (b) 627 클라의 "대금 청구"는 **착불**이다: 보내는 쪽은 돈을 내지 않고, 받는 쪽이 "N 레인을 내고 받겠습니까?"에 예를 누르면 `PqMoveAttachItem{IsItem=1, +33=1}` 을 보낸다. 580 계약상 `MoveAttachItem2CarInventory` 의 `@RetMoney` 가 받는 쪽의 새 소지금이므로 **차감은 이 프로시저 몫**이다. 지금 SQL 은 반대로 `SendMail` 에서 보내는 쪽 돈을 빼고 수령 때는 차감·정산이 없다. 수정 위치는 SQL 3개.

### 2.2 627 클라 동작 (`정적 확인`)

보내기 창 `0x00820486` → `0x00532607`(PqSendMail 작성: `+36 MailType = (AttachType≠0 ? 2 : 1)`, `+37 AttachType`, `+40 AttachMoney`, `+44 CarInventoryIDX`, `+48 Cell`):

| 라디오 | 아이템 | 금액 | AttachType | 비고 |
| --- | --- | --- | --- | --- |
| `button_usesendrain`(돈 보내기) | 있음 | >0 | — | `stNotItemWithRain` 거절(아이템+돈 동시 불가) |
| 〃 | 있음 | 0 | 2 | |
| 〃 | 없음 | >0 | 1 | 돈 선물(보내는 쪽 부담) |
| `button_usereqrain`(대금 청구) | 있음 | >0 | **3** | 착불 |
| 〃 | 있음 | 0 | 2 | |
| 〃 | 없음 | — | — | `stNoItemNoRequest` 거절 |

금액 > 100,000,000 → `stMaxRainCanSend`.

읽기창 `0x00824A42`: 첨부 영역(`invenslot_attached`, `static_attachmoney` 등) 표시 = `MailType%100==2 && +44≠0`(505행). `+38 AttachType==3` 이면 금액을 빨간색, 제목 뒤 "(N 레인)" 표시(404행). `+38` 이 2·3 이면 `창[149] = +40 AttachMoney`, `창[142] = +48 ItemID`(603행).

수령 클릭 `0x00822AB8` 380~463행:
- 슬롯 아이템 = -1(돈만, AttachType 1) → `PqMoveAttachItem{MailIDX, IsItem 0, 0, 0, +33=0}`.
- 아이템 있음 && `PqGetAttachItem` 결과 받음 && `창[149]≠0`(금액 있음) → 확인창 `stTakeItemPayRain`(금액 표시) → 예(`getItemConfirmDialog::btYes`) → `0x00822956` → `PqMoveAttachItem{MailIDX, IsItem 1, 물품창 컨테이너, 칸, +33=1}`.
- 아이템 있음 && 금액 0 → `0x008227F4` → 같은 패킷, `+33=0`.

즉 **아이템과 금액이 같이 있는 메일은 언제나 "돈을 내고 받는" 메일**이다(돈 선물+아이템 조합은 클라가 만들지 못함).

`PrMoveAttachItem{+20 MailIDX, +24 결과}` 처리 `0x00532F9E`: 0 → 그 메일 +44 = 0(목록에서 빠짐); 1 → `stMailMoveAttachItem_CharacterNotExist`; 그 밖 → 문구표 `0x00534455`: 2 `stNeedMoreFee`, **3 `stNeedMoreMoney`**, 4 `stMailBoxFullToWho`, 5 `stNoItem`, 10 = 문구 없음.

### 2.3 580 GS (`정적 확인`, `handlers-part2.md` 115·118행 재확인)
- `PqSendMail` `0x005882D0`: G-DP 게이트 → 거래 중 → 금액 > 1억(9) → 자기 자신(6) → `MailType==2 && AttachType==2` 일 때만 귀속 검사 → `SendMail(…, @Attach_Type=+37, @Attach_Money=+40, …)` → 결과 0 이면 소지금 = `@RetMoney`, AttachType 2·3 이면 인벤토리 재조회.
- `PqMoveAttachItem` `0x005898E0`: `+33≠0` 이면 G-DP 게이트(차단 시 무응답). `IsItem≠0` → `MoveAttachItem2CarInventory(@CharacterID, @MailIDX, @CarInventoryIDX=+28, @InventoryCellNo=+32, @RetMoney OUT, @Result OUT)` → 0 이면 **소지금 = @RetMoney**(`PcUpdateMoney`) + 인벤토리; `@Result` 1·3 이면 오류 상태 기록 없이 실패 응답, 그 밖 값은 `SetInventoryErrorState`. `IsItem==0` → `MoveAttachMoney2CharacterMoney`.

### 2.4 지금 SQL 과의 차이 (`DB 확인` 본문)

| 프로시저 | 지금 | 원본 의미(클라·GS 로 추론) |
| --- | --- | --- |
| `SendMail` | `@Attach_Type&1` 이면 보내는 쪽에서 `@Attach_Money` 차감 → AttachType 3 도 차감 | 1 만 차감(선물). 3 은 차감 없음(청구 금액 기록만) |
| `MoveAttachItem2CarInventory` | `BuyItem(… @Price=0 …)`, 착불 무시 | 착불이면 받는 쪽 소지금에서 금액 차감, 부족하면 실패(3), 보낸 쪽에게 금액 정산 |
| `MoveAttachMoney2CharacterMoney` | 아이템이 있는 메일의 금액도 지급 | 착불 금액은 받는 쪽이 가져갈 수 없어야 함(클라는 보내지 않지만 주입 방지) |
| `GetMailList` | 열 9 = 미수령 돈 1 + 미수령 아이템 2 → 착불 미수령 = 3, 열 11 = 1, 다 받은 메일 제외 | **변경 없음**(착불 수령 때 두 플래그를 같이 세우면 맞음) |

30차 실측: 12585 소지금 98,744,872 → 98,744,772(-100) = 착불 금액을 보내는 쪽이 냄(우편요금 200 차감은 없음), 메일 77 `AttachMoney 100, ItemID 11804`, 수령 뒤 `ItemClaimed 1, MoneyClaimed 0`, 12579 소지금 불변 (`실기 근거`). `추론`: 이때 AttachType 3 이 송신됐다(패킷 본문은 캡처되지 않음; 저장 형태와 차감이 3&1 분기와 일치).

### 2.5 메울 위치 (`sql-impl`, `GameDB00`, 서버 정지 중 설치, 설치 전 정의 백업)

착불 판정(새 열 없이): `ItemID>0 AND AttachMoney>0 AND RewardSource=0 AND FromCharacterID>0` = 사용자 착불 메일(클라가 아이템+돈 선물을 만들 수 없으므로). 시스템 보상 메일(RewardSource≠0)은 제외.

1. **`SendMail`** (인자·결과 그대로)
   - 잔액 검사 `IF @Ok=1 AND @Attach_Type&1=1 AND @RetMoney<@Attach_Money` → `@Attach_Type=1` 일 때만.
   - 차감 `IF @Attach_Type&1=1 BEGIN … CharacterMoney … END` → `@Attach_Type=1` 일 때만.
   - AttachType 3: 아이템 필수(지금 `&2` 검사 유지), 금액 >0(지금 `&1` 검사 유지), `AttachMoney=@Attach_Money` 저장(지금 그대로). `@RetMoney` = 보내는 쪽 현재 잔액(변화 없음).
2. **`MoveAttachItem2CarInventory`** (인자·OUT 그대로)
   - 메일 행을 읽을 때 `AttachMoney, MoneyClaimed, RewardSource, FromCharacterID` 도 읽어 `@Price = CASE WHEN AttachMoney>0 AND MoneyClaimed=0 AND RewardSource=0 AND FromCharacterID>0 THEN AttachMoney ELSE 0 END`.
   - `@Price>0 AND @RetMoney<@Price` → `@Result=3`(→ 클라 `stNeedMoreMoney`, GS 오류 상태 기록 없음), 아무것도 바꾸지 않고 끝.
   - `EXEC dbo.BuyItem … ,@Price, …`(지금 5번째 인자 0 자리). BuyItem 이 차감하고 `@RetMoney` 에 새 잔액을 준다(`DB 확인`: `@Price` 인자, `CharacterMoney<@Price` 면 1).
   - 성공(`@Result=0`)이고 `@Price>0` 이면: `UPDATE RC627_Mail SET ItemClaimed=1, MoneyClaimed=1`, 그리고 **보낸 쪽 정산 메일 INSERT**(`임의`): `CharacterID=FromCharacterID, FromCharacterID=@CharacterID, SenderName=받는 쪽 CharacterName, RewardSource=103, MailType=2, Subject=N'대금 청구 결제', Content=원 메일 Subject, ReceiveDate=지금, MailState=2, MoneyType=0, AttachMoney=@Price, ItemID=0, Bonding=0, MaxEndurance=0, CurEndurance=0, ExpireDate='20790606', ItemOption1..3=0, ItemClaimed=0, MoneyClaimed=0`. 보낸 쪽은 60초 주기(`GetRecentIDX`)로 받고 첨부칸(돈)으로 수령한다.
   - `@Price=0` 이면 지금 동작 그대로.
   - 정산을 직접 `CharacterMoney` 가산으로 하지 않는 이유: 접속 중인 보낸 쪽 GS 세션 소지금 표시와 어긋남(경매 판매대금과 같은 방식으로 맞춤).
3. **`MoveAttachMoney2CharacterMoney`**: WHERE 에 `AND NOT (ItemID>0 AND RewardSource=0 AND FromCharacterID>0)` 추가(착불 금액 단독 수령 차단 → `@Result=1` 유지 → GS 응답 0xFF).
4. **데이터 보정**(선택, 백업 후): 메일 77 은 옛 규칙으로 아이템만 수령된 착불 메일 → `MoneyClaimed=1`(목록에서 빠짐). 원하면 12585 에 100 환불(`임의`).

### 2.6 새 결함: 판매대금 메일이 UI 로 수령 불가 (`정적 확인` 조건 / `실기 미확인`)
- `auction-salefee627.sql` 79행이 판매대금 메일을 `RewardSource 102, MailType 15` 로 넣는다. 627 읽기창은 `MailType%100 != 2` 면 첨부 영역 전체를 숨긴다(`0x00824A42` 505·626~660행) → 돈 수령 클릭 대상이 없다. 목록 첨부 아이콘도 `%100==2`·`==3` 만 다룬다(`0x0082A3FA`).
- 수정(`sql-impl`, `임의`): 판매대금(및 2.5 의 정산) 메일을 `MailType 2` 로 넣는다. 기존 미수령 행 `UPDATE RC627_Mail SET MailType=2 WHERE RewardSource=102 AND MailType=15 AND MoneyClaimed=0`. 경매 쪽 다른 프로시저(취소·만료 반환 메일 등)가 15 를 쓰면 같이 바꾼다.

### 2.7 관련 관찰(이번 범위 밖, `추론`)
30차 "첨부칸 숫자 2, DB 삭제 1행": 지금 `SendMail` 은 칸의 한 단위만 옮긴다(본문 주석). 580 `GetAttachmentItem` 은 여러 행을 돌려주고 클라는 그 수만큼 칸을 채운다(`0x00823B65` 루프) → 원본은 칸 전체(겹친 수량 전부)를 보냈다고 추론. 고치려면 메일 첨부를 여러 행으로 저장하는 구조 변경이 필요하다 — 별도 명세 대상.

### 2.8 검증 (`verifier`)

| # | 조작 | 통과 기준 |
| --- | --- | --- |
| V1 | 12579 메일 목록 → 첨부 있는 메일 열기 | 읽기창에 `invenslot_attached` 칸·금액 표시(30차 캡처 `s30-B2-open77c-z.png` 와 달리) |
| V2 | 12585 → 12579 "대금 청구" 100 + 아이템 송신 | 12585 소지금 **불변**, `RC627_Mail` 새 행 AttachMoney 100·ItemID>0, 12579 목록 제목 뒤 빨간 "(100 레인)" |
| V3 | 12579 첨부칸 클릭 | 확인창 "100 레인…"(stTakeItemPayRain) → 예 → (2차 비밀번호 설정 계정이면 인증창 → 인증 → 다시 클릭) → tx `PqMoveAttachItem{…,1,…,+33=1}` → rx `PrMoveAttachItem{id,0}`, `PcUpdateMoney`(-100), `PcUpdateInventory`. DB 12579 -100, 메일 ItemClaimed·MoneyClaimed 1, 12585 에게 RewardSource 103·MailType 2·AttachMoney 100 메일 |
| V4 | 소지금 < 금액인 캐릭터로 V3 | `PrMoveAttachItem{id,3}` → "돈이 부족"(stNeedMoreMoney) 문구, DB 불변 |
| V5 | 12585 정산 메일 열기 → 첨부(돈) 클릭 | `PqMoveAttachItem{…,0,…}` → +100, 메일 목록에서 빠짐 |
| V6 | 경매 판매대금 메일(MailType 2 로 바꾼 뒤) 열기 | 첨부 금액 칸 표시·수령 가능 |

---

## 3. 변환 실패 보상 종류 라벨 (판정: **결함 아님**, 라벨만 정정)

### 3.1 정정된 표 (`정적 확인` GS `0x005F0830`/`0x005EF650`/`0x005EFE80`/`0x00486890`/`0x00486E20`/`0x00486D60`, `DB 확인` 정의)

| 경로 | 들어가는 조합 | 실패 보상 | 개수 | 실패 확률 |
| --- | --- | --- | --- | --- |
| `0x005EFE80`(일반) | 세이버(125)가 없는 모든 쌍: 쥬얼+쥬얼, 쥬얼+드릴, 외형+드릴 등 | **14625 조각난 쥬얼**(type 2, 겹침 10) | **요청 A(첫 칸)의 정의가 26(쥬얼)일 때만** `0x00486E20`: 결과 쥬얼 옵션이 기본값+1 → [1,3), +2 → [2,5), +3 → [3,7), +4 → [4,9), +5 → [5,11) 범위에서 균등. A 가 쥬얼이 아니면 0 | 같은 종류끼리: `0x00486890(out,0)` — 결과가 기본+1 → 800(20% 실패), +2 → 400, +3 → 200, +4 → 100, +5 → 50 |
| `0x005EF650`(세이버) | 세이버가 하나라도 있는 쌍: 세이버+세이버, 세이버+룬 | **12903 파괴의 결정**(type 2, 겹침 10) | **요청 B(둘째 칸) 정의가 125 일 때만** `0x00486D60`(1.3 의 4) 5~9, 아니면 0(확률 1000) | 1.3 의 4 |

30차 쥬얼 14575(옵션 354 = 기본) ×2 실패: 결과 355(+1) → 성공률 800, 실패 보상 14625 [1,3) → 1개. **관찰(14625 ×1)과 정확히 일치** → 결함 아님. 28차 명세의 "A 가 세이버(26)일 때만 14625 개수" = "A 가 쥬얼(26)일 때만", "B 가 쥬얼(125)일 때만 12903" = "B 가 세이버(125)일 때만"으로 읽으면 된다.

### 3.2 12903 재현 (UI 가능)

| 조합(첫 칸, 둘째 칸) | 조건 | 실패 확률 | 12903 개수 |
| --- | --- | --- | --- |
| 세이버 18937, 세이버 18937 | 둘 중 하나 이상 옵션 0,0,0(클라는 둘 다 강화된 경우 "강화된 세이버는 서로 합성할 수 없습니다"로 막음). 결과 열린 슬롯 수 n | n=1: 30%, n=2: 40%, n=3: 50% (18937 `unknow6`=3) | 7 / 8 / 9 |
| 룬, 세이버(열린 슬롯 있음) | 룬 옵션 있음(1.7 보정 후) | 18926: 10%(n=1), 18940: 30%(n=1) | 5 / 7 |
| 연습용 세이버 18927 를 A 로 | `unknow6`=0 → `0x004851E0` 13 → `PrConversionItem{2}`(합성 불가) | — | — |

가장 쉬운 UI 재현: 마을 우부(NPC 1001) "아이템 변환" → 세이버 18937(옵션 0,0,0) 두 개 → 만들기, 실패(30%)가 날 때까지 반복 → `PrConversionItem{1}`, 결과칸 12903 ×7 → "받기". 30차는 두 번 연속 성공(확률 49%)이라 못 봤다. 이미 열린 세이버(1,0,0)+새 세이버면 40% 실패, ×8.

### 3.3 메울 위치
없음(DLL·SQL 변경 없음). `round28-defects.md` 1.2 표 라벨만 이 절로 대체.

---

## 4. 2차 비밀번호: 첫 시도 무응답 (판정: **원본 흐름, 결함 아님**)

### 4.1 근거 (`정적 확인`)
- 서버 게이트 G-DP `GS 0x005B54B0`: 설정 `DealPw`(콘텐츠 설정 표, 키 없으면 기본 1)가 켜져 있고 캐릭터 비밀번호 행이 있고 잠기지 않았으며 **이번 접속에서 아직 확인 안 됨(session+0xA48==0)** 이면 클라이언트에 `PqDealPwdVerify{CharacterID}` 를 보내고 **요청을 버린다**(보류 저장 없음). 사용처: `PqSendMail`(→ `PrSendMail{10}`), `PqMoveAttachItem`(+33≠0 일 때, 무응답), `PqTradeConfirmState`, `PqRegisterAuctionEntry`(무응답), `PqBuyAuctionEntry`(무응답).
- `PrDealPwdVerify` 처리 `GS 0x005B13D0`: 맞으면 session+0xA48=1, `PcDealPwdMsg{stDealPWVerifyOK}` 만 보낸다. 버린 요청을 다시 실행하는 코드 없음.
- 627 클라 `PqDealPwdVerify` 처리 `0x00A83B17` = `0x00A82D51(창, 5)`(인증 모드로 2차 비밀번호 창을 연다) — 원래 요청을 들고 있지 않다. `PrSendMail` 결과 10 은 문구표 `0x00534455` 의 빈 항목(문구 없음).
- 따라서 "첫 시도 = 인증창만, 인증 뒤 사용자가 다시 누름"이 580·627 원 설계다. 인증은 **접속당 한 번**(재접속하면 다시).
- `실기 근거`: 30차 `native-stage30-B\client-b.ndjson` 166.758 s rx `PrSendMail{10}` → 183.682 s tx `PrDealPwdVerify` → rx `PcDealPwdMsg` → 189.244 s 재시도 `PrSendMail{0}`. 경매는 GS 로그 "registration read" 뒤 응답 없음 → 인증 → 재시도 성공.

### 4.2 콘텐츠 키
- `DealPw`: 위 G-DP 게이트와 메뉴 "2차 비밀번호"(`PqChkDealPwdforSetting` 등) 담당. 거래·우편·착불 수령·경매에 적용.
- `chkStoragePwd`: 창고 비밀번호(`PqChangeStoragePwd`/`PqStorageAccess`, `RC627_WarehousePassword`) 전용. G-DP 와 무관(30차 창고 흐름은 정상).

### 4.3 메울 위치
없음. 서버가 보류 요청을 재실행하는 것은 원본에 없는 동작이고(재실행 시점의 인벤토리·소지금 재검증 필요), 클라도 재시도를 전제로 한다. 시험 절차에 "2차 비밀번호 설정 계정은 접속 후 첫 거래성 동작에서 인증 → 같은 동작 재시도"를 넣는다.

---

## 5. 부수 항목

**HUD 세이버 도움말 버튼** (`정적 확인` CL `0x0082D8FE`(HUD 생성: `button_help_saver_1` = HUD[206], `button_help_saver_num` = HUD[207]), `0x0083A602`(미니맵 갱신 303~570행))
1. 위치: 미니맵(`minimap`) 영역의 HUD 버튼(`button_help_saver_1` 개인전, `button_help_saver_2` 팀전). 세이버 장착·맵과는 무관하고 콘텐츠 키 검사도 없다.
2. 조건: 레이서 레벨 ≥ 15(미만이면 `stSaverNeed15Level` 안내), 그리고 클라 관리자 `dword_118E238` 에 이름 "SaverTeam" 또는 "Saver" 인 항목이 열림 상태(+16==1)이고 목록이 비어 있지 않을 때 — 팀전 `stSaverModeTeamInfo1/2` + 인원 "%d/12", 개인전 `stSaverModeIndInfo1/2` + "%d/10". 즉 **세이버 모드(개인전/팀전) 모집이 열려 있을 때만** 보인다.
3. 그 관리자를 서버의 어느 패킷이 채우는지는 `미확인`(30차에 세이버 모드 모집이 없어서 못 찾은 것으로 추론). 실기에서 갈리는 지점: 세이버 모드 방이 열린 상태에서 미니맵 주변에 버튼이 생기는지.

**레이서 스킬 207 습득 경로** (`정적 확인` CL `0x009D82B3`·`0x009D8380`·`0x009D843B`, `DB 확인`)
1. UI 습득 경로 없음: SkillType 8(레이서)은 구매 목록·습득 버튼에서 빠지고 스킬 창은 201~207 을 "퀘스트 보상 스테이터스" 한 줄로만 보여 준다(30차 캡처와 일치).
2. 획득은 퀘스트 보상(`SetQuestReward_Skill`/`AddSkill`)뿐인데 작업 DB `QuestRewardList` 에 201~207 을 주는 행이 없다(0행).
3. 대신 `GameDB00.RC_GetSkillListOwnerallUSER` 에 207 이 있어 **전 캐릭터가 처음부터 보유**한다 → 습득 절차 시험은 불가, 보유 효과만 시험 대상.

---

## 6. 남은 불확실성 (영향 큰 순)

1. **대금 청구의 원본 정산 방식**(보낸 쪽에게 메일로 줄지 직접 가산할지, 수수료 여부)은 `미확인` — 2.5 의 정산 메일은 `임의`. 받는 쪽 차감과 `@Result 3` 은 계약·클라 문구로 본 `추론`.
2. MailType 15 판매대금 메일이 다른 UI 경로로 수령되는지 `미확인`(정적으로 찾은 경로는 `%100==2` 뿐). 2.8 V6 로 판정.
3. 변환 창 첫 칸/둘째 칸에 무엇이 들어가는지(드래그 순서인지 고정인지) `미확인`. 1.8 V4 에서 룬을 먼저 올렸을 때 실패가 나오면 "첫 칸 = 먼저 올린 아이템"이 맞다.
4. 30차 메일 송신 때 실제 AttachType 값은 패킷 본문이 캡처되지 않아 `추론`(3). V2 에서 tx `PqSendMail` 본문 +37 을 캡처하면 확정.
5. 세이버 도움말 버튼을 채우는 서버 패킷 `미확인`.

## 7. 근거 파일
- 30차: `WORK\verify-20261125\native-stage30-live.md`, `s30-prep1-backup-20261126-113501.json`, `WORK\native-stage30-B\client-b.ndjson`(166.758·183.682·189.244 s).
- 580 의사코드: `0x005F0830`, `0x005EF650`, `0x005EFE80`, `0x004851E0`, `0x00485FE0`, `0x00485FA0`, `0x00486510`, `0x00486430`, `0x00488380`, `0x00488250`, `0x00488200`, `0x004881B0`, `0x00486D60`, `0x00486890`, `0x00486E20`; 바이트 `580server\GS\GameServer.exe` `0x005EF6AF`. 문서 `analysis-v2\10-server580\GameServer\handler-details\handlers-part2.md`(G-DP, 115·118·185·209행), `db\contracts-part2.md`(205·206).
- 627 의사코드: `0x00811BA8`, `0x0048E7AD`, `0x0048F76C`, `0x00820486`, `0x00532607`, `0x00822AB8`, `0x00822956`, `0x008227F4`, `0x00532221`, `0x0053230B`, `0x00823B65`, `0x00824A42`, `0x00532F9E`, `0x00534455`, `0x00A81BF9`, `0x00A83B17`, `0x0082D8FE`, `0x0083A602`; 문자열 `Raycity627KR-analysis.pe`(`0x1082B04` stNeedMoreMoney 등).
- DB(읽기): `GameDB00.dbo.SetItemConversion`, `SendMail`, `MoveAttachItem2CarInventory`, `MoveAttachMoney2CharacterMoney`, `GetMailList`, `BuyItem`, `RC627_RollItemOptions`, `RC627_Mail`, `RC_GetInventoryItem`, `RC_GetSkillListOwnerallUSER`; `GameDefinition.dbo.RC_GetItemList`, `RC627_RuneItemGroup`, `RC627_RuneGroupOption`, `QuestRewardList`.
- DLL(읽기): `WORK\native627\src\gs\h_rune.cpp`, `wire_rune.h`, `hook_table_rune.h`; SQL `WORK\auction-salefee627.sql`.
