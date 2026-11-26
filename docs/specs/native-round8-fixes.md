# native627 — 8차 실기 결함 후보 3건: 규명과 수정 (2026-11-25)

대상: `native627\` rc627gs.dll **0.11.0-round8** (`build\bin\rc627gs.dll`, SHA256 `E9074A8784A2…`, 패치 127 → 140). `dist\gs`, `dist\pinned-*`, `WORK\server\` 는 건드리지 않았다. CA·MA·RA·AA 소스 변경 없음.

표기: `정적 확인` = 원본 EXE 바이트(capstone)·덤프 의사코드·IDA 읽기 전용 복사본에서 직접 읽음, `단위 확인` = `build.cmd test`(원본 GameServer 이미지를 제 주소에 올려 DLL 을 적용하고 실제 서버 코드를 실행하는 이미지 시험 포함), `DB 확인` = `RC627H231127` SELECT, `실기 확인` = 8차 실기 보고서가 본 것, `추론`, `미확인`.

**실기 상태: 이 문서의 수정은 어느 것도 실기를 돌리지 않았다.** 서버·클라이언트·Frida 를 띄우지 않았고 LocalDB 에는 SELECT 만 했다. 아래 "한다"는 코드가 그렇게 짜여 있고 시험이 통과한다는 뜻이며, 결함이 고쳐졌는지는 6절의 실기로만 판정된다.

## 0. 요약

| # | 결함 후보 | 원인 판정 | 한 일 | 남은 것 |
| --- | --- | --- | --- | --- |
| 1 | PcDealPwdCreate 소유 검사 없음 | `정적 확인`: 거래 비밀번호 계열 처리기 12개 중 10개가 요청 `+20` 을 세션과 비교하지 않고 프로시저에 넘긴다 | 9개 처리기를 기존 소유 검사 관문에 추가(변경 포함 10개). 같은 유형 조사에서 경매 취소·구매 2개도 추가 | 인덱스(우편·선물·단축·빙고 카드)로 대상을 지정하는 처리기 5종은 미수정(3절) |
| 2 | 707·708 `PqUseSkill` result 1 | 원인이 **셋**: (A) 8차의 DLL 0.9.0 에는 707·708 파라미터 행이 없어 `LegendSkill.ItemID` 키 조회 실패(0.10.0 에서 이미 추가), (B) 처리기의 스킬 ID switch 가 501–510·701–706 뿐이라 707·708 은 기본 분기 = result 1 (`정적 확인`), (C) 캐릭터가 707·708 을 보유하지 않음 — "전원 보유" 표에 701–706 만 있다(`DB 확인`) | (B) switch 앞에서 707→702, 708→703 분기로 보냄. 부수: 스킬 분류 함수의 `int 3` 제거 | **(C) 는 DB 변경이 필요**(4절). 설치 전에는 부적이 있어도 result 1 |
| 3 | 금칙어 처리 위치 불명 | `정적 확인`: 서버 결함 아님. 필드 채팅은 서버가 검사하지 않고 **받는 클라이언트가 "삐"로 치환해 표시**, 귓속말은 **ChatAgent 가 `*` 로 치환해 전달**. 8차의 "표시 없음·미도달"은 하니스가 원문과 정확히 같은 글자열만 기록해서 생긴 것(`추론`: 실기 값은 다시 봐야 함) | 코드 변경 없음 | 하니스 판정 기준 수정 후 재관찰(6절). `GetBlockKeywordList` 열 2 는 지금 값(전부 빈 문자열)이 맞다 — DB 변경 불필요 |

`build.cmd test` 통과: gs_tests 80,325 검사 0 실패, gs_image_test 642 검사 0 실패(+120), check_hooks 382 사이트 일치·디투어 프롤로그 81개 해독 통과(pe-review 인터프리터), 에이전트·RA 시험 변화 없음.

## 1. 거래 비밀번호 계열 소유 검사 (영역 `security`, 스위치 `deal_pwd_owner`)

### 1.1 판정

- `실기 확인`(8차 R-C2): 12579 연결이 `PcDealPwdCreate{+20 = 12585}` → 12585 의 `RC_CharacterPassword` 행 생성.
- `정적 확인`(GS 덤프 의사코드 `0x005B12A0`): `sub_5B3DF0(*(pkt+20), 비밀번호)` → `SetCharacterPassword(@CharacterID = +20)`. 세션 캐릭터(`연결 +0xAA4`, getter `0x00550CF0`)와의 비교가 없다. 같은 계열의 다른 처리기도 `sub_5B3760(*(pkt+20), 세션 레코드)`(= `GetCharacterPassword(@CharacterID = +20)`)로 **남의 레코드를 자기 세션 레코드 자리(연결 +0xA20)에 읽어 온 뒤** 검증·잠금 판정·오류 횟수 기록(`SetCharacterPasswordError`)·해제를 한다.
- `정적 확인`(627 클라이언트, IDA `cl-f` 읽기 전용): 이 계열을 만드는 함수 5개 — `0x007B623F`(GeDealPwdDlg: Create·Change·Release·VerifytoChange·PrDealPwdVerify), `0x00A81E91`(ScDealPwd: CpSendAuthcode·EmailVerifyAuthcode·Release×2·UnLock×2), `0x007BE169`(CpQuery·CpVerifyAuthcode), `0x00AEC3F0`·`0x00ABE752`(PqChkDealPwdforSetting) — 가 전부 `+20 = sub_4A4B4C(dword_118E8D8 + 12)` 를 넣는다(대입 15곳). 같은 getter 값이 `PqBuyAuctionEntry` 의 구매자 칸(`+32`, 클라 `0x009F7057`)에도 들어가므로 "자기 캐릭터 ID"다(`추론`의 근거가 하나 늘었을 뿐 실기 UI 로 본 것은 아니다. 8차 R-C1 은 패킷 주입이었다).

### 1.2 처리기별 조치

모두 `thiscall(ecx = 연결, 패킷) ret 4`, 파일 전체에서 참조 1곳(등록의 `push 처리기`) — `tests\gs_tests_round8.cpp` `round8_exe_bytes` 가 원본 바이트로 고정.

| 패킷 | 처리기 | `+20` 이 가는 곳 | 조치 |
| --- | --- | --- | --- |
| PqChkDealPwdforSetting | `0x005B0FD0` | GetCharacterPassword, 잠금 판정(SetCharacterPasswordError) | **관문 추가** |
| PcDealPwdCreate | `0x005B12A0` | SetCharacterPassword | **관문 추가** (8차 결함) |
| PrDealPwdVerify | `0x005B13D0` | GetCharacterPassword, 오류 횟수 증가(5회면 잠금) | **관문 추가** |
| PqDealPwdVerifytoChange | `0x005B1640` | 같음(남의 비밀번호 맞히기·오류 횟수 올리기) | **관문 추가** |
| PcDealPwdChange | `0x005B1980` | SetCharacterPassword | 0.9.0 에서 이미 있음(G15) |
| PqDealPwdRelease | `0x005B1BC0` | 비밀번호 일치 시 해제(상태 3), KR 인증 경로 | **관문 추가** |
| PqDealPwdUnLock | `0x005B1E60` | GetCharacterPassword, KR 인증 경로 | **관문 추가** |
| PqDealPwdCpQuery | `0x005B2020` | 응답에 복사만 | **관문 추가**(일관성; 영향 없음) |
| PcDealPwdCpSendAuthcode | `0x005B22E0` | GetCharacterPassword | **관문 추가** |
| PqDealPwdCpVerifyAuthcode | `0x005B2BD0` | 인증 결과가 있으면 `+20` 캐릭터의 해제·잠금 풀기 | **관문 추가** |
| PqDealPwdEmailVerifyAuthcode | `0x005B2ED0` | 처리기가 `+20 ≠ 세션 캐릭터` 를 직접 검사 | 조치 없음 |
| PcDealPwdGetLock | `0x005B3640` | `+20` 을 읽지 않음(세션 플래그만) | 조치 없음 |

관문 동작(기존 `kRuleDealPwd` 그대로): `패킷 +20 == 연결 +0xAA4` 이고 0 이 아니면 580 처리기 실행, 아니면 요청을 `0x00401CE0` 으로 해제하고 반환(응답 없음), 로그 `security: <패킷> #n dropped (… request id = 0x…)`(처음 5회와 1000회마다). GM 비트는 예외가 아니다.

의도된 동작 차이: 남의 캐릭터 ID 로 보낸 요청은 무응답(580 은 `PcDealPwdMsg` 등으로 응답). 정상 클라이언트는 자기 ID 만 보내므로 해당 없음(1.1).

## 2. 스킬 707·708 사용 (영역 `skillparam`, 스위치 `skill_use_707_708`, `skill_class_unknown`)

### 2.1 `PqUseSkill` 처리기 `0x00655290` 의 경로 (`정적 확인`)

1. 응답 `PrUseSkill` 의 result 초기값 1.
2. 스킬 정의 없음 → 강제 로그아웃 564 / 801–824 → 무응답 / 쿨타임 → 2 / 필요 차종 불일치 → 584.
3. `id / 100 == 7`(`0x006533B0`)이면 `0x0053B7B0(스킬, L"LegendSkill.ItemID")`·`(…, L"LegendSkill.ItemCount")`:
   - `0x004A8010` 이 **스킬 정의의 파라미터 행 목록에서 키 문자열로 행 번호를 찾는다.** 없으면(255) "플래그 0, 실패" → 아이템 검사를 **건너뛰고** 4번으로.
   - 있으면 `0x0053B460`: **캐릭터의 보유 스킬 맵(사용자 정보 +196)에 그 스킬이 있어야** 하고, 인스턴스 표(`GetSkillInstanceList` 행, 56바이트)의 해당 레벨 행에서 값을 읽는다(ItemID = 행 +12, ItemCount = 행 +16). 없으면 "플래그 1, 실패" → **result 1 송신 후 종료**.
   - 값이 나오면: `요청 +80 ≠ ItemID` → 강제 로그아웃 600, `요청 목록 개수 < ItemCount` → **result 3**, 인벤토리 대조 실패 → 3, 통과 → 아이템 소모.
4. `id − 501` 로 switch(`0x00655E24 sub ecx,1F5h` / `0x00655E30 cmp …,0CDh` / `ja 0x00656361` / 바이트 표 `0x00656470` 206개 / 점프 표 `0x00656460`): 501–510·705 → 표 0, 701·706 → 1, **702–704 → 2**(`0x0065618C`: 블록 +36 을 0 으로 하고 자기에게만 적용), 그 밖 → 3(`0x00656361`: **result 1 송신**). 707·708(= 206·207)은 `ja` 로 기본 분기.

8차에서 707·708 이 result 1 이었던 이유: 실행된 DLL 은 0.9.0(파라미터 행 없음) → 3번의 키 조회 실패 → 4번 기본 분기 → 1. 705·706 은 EXE 내장 행이 있어 3번을 지나 "개수 부족 3" 까지 갔다(8차 관찰과 일치, `추론`: 두 관찰을 정적 경로에 맞춘 것).

0.10.0(파라미터 행 추가) 만으로는: 키 조회는 되지만 캐릭터가 707·708 을 보유하지 않아(2.3) 3번에서 result 1, 보유하더라도 부적을 다 갖추면 4번 기본 분기에서 result 1.

### 2.2 구현

| 무엇 | 지점 (원본 바이트) | 내용 |
| --- | --- | --- |
| 707·708 분기 | `0x00655E24` `81 E9 F5 01 00 00` → `E8 rel32 90` | DLL 스텁: ecx(스킬 ID)가 707 이면 702, 708 이면 703 으로 바꾼 뒤 501 을 뺀다. eax·edx·ebx 보존(이미지 시험). 요청·`PrUseSkill`·`PcUpdateSkillExecuting` 속 ID 는 707·708 그대로다(스텁은 switch 용 지역 값만 바꾼다). 이 6바이트로 들어오는 분기는 없다(IDA xref) |
| 스킬 분류 함수 | `0x004A9124` `CC` → `90` | `0x004A8EF0`(cdecl, `PqUnuseSkill` 처리기 `0x006565D0` 와 `PqUseCharmItem` 처리기 `0x00657B0C` 가 호출)은 하드코딩 범위 밖 ID 에서 `int 3` 뒤 `xor al,al / ret` 이다. KR 정의에는 그 범위 밖 스킬(707, 708, 154–160, 603–605, 2006 이상 부적 효과)이 있어 **클라이언트 요청 하나로 서버가 `int 3` 에 닿는다**(627 은 `hasSkillCancel` 로 `PqUnuseSkill` 을 보낸다). nop 으로 바꿔 "분류 0"(`PqUnuseSkill`: result 3 해제 불가 / `PqUseCharmItem`: 중첩 불가 취급)으로 반환 |

707 = 702, 708 = 703 대응의 근거: KR 캐시 11 이 707 에 702 의 파라미터 3행(`LegendSkill.ItemID`, `ItemCount`, `Trans.SPRecover`), 708 에 703 의 4행(… `AirDash.Power`, `AirDash.TransTime`)을 싣고(`data11.a.sub.csv`), 인스턴스 10레벨 값도 702·703 과 같다(`data11.b.items.csv` #68·#69 = #63·#64; `DB 확인`: `RC_GetSkillInstanceList` 707·708 각 10행, ItemID 14017, ItemCount 5→1). 이름도 "투명(Angelo)"·"공중 회전(Pegasus)". 580 은 702–704 를 한 분기로 처리하므로 707·708 도 그 분기다. 임의 규칙 아님(캐시 값).

클라이언트 쪽(`정적 확인`, `0x0057A453`): `PqUseSkill` 송신 조건이 `702 ≤ id ≤ 705 || 707 ≤ id ≤ 708` 로 같은 묶음이고, 효과 ID 는 `0x004AD784` 표(702→2002, 703→2004, 707→2003, 708→2009).

### 2.3 필요한 DB 조건 (`DB 확인`, 이 작업에서 쓰지 않음)

- 정의: `GameDefinition.dbo.GetSkillList` 에 707·708 있음, `RC_GetSkillInstanceList` 707·708 각 10행 있음, `GetCarSkill` 은 701→2001 뿐(707·708 의 필요 차종 0 → 584 검사에 안 걸림). **변경 불필요.**
- **보유**: `GameDB00.dbo.GetSkillList(@CharacterID)` = `RC_GetSkillListOwnerallUSER`(전원 보유, 130행) ∪ `RC_GetSkillListOwner`(개별). 전원 보유 표에 701–706 은 있고 **707·708 이 없다.** → 지금 어느 캐릭터도 707·708 을 보유하지 않으므로 2.1 의 3번에서 result 1 이다. 4절의 INSERT 가 필요하다.

## 3. 같은 유형("요청 속 ID 를 세션과 비교하지 않는 처리기") 조사

방법: `handlers-part1~3.csv` 335행을 훑고 후보의 의사코드를 덤프해 확인(서브에이전트 조사 + 직접 확인한 것은 아래에 표시), 복구 프로시저 본문은 `RC627H231127` 에서 읽음. 훑지 못한 범위: part1 의 로그인·채널·파티 방, part2 의 강화·변환·튜토리얼, part3 의 미션·RUN·이벤트 계열(대상 지정이 세션 객체 기준일 가능성이 높으나 `미확인`).

### 3.1 이번에 막은 것 (스위치 `auction_owner`)

| 패킷 | 처리기 | 문제 | 조치 |
| --- | --- | --- | --- |
| PqCancelAuctionEntry | `0x005A2440` | `+20` 을 `CancelAuctionItem(@CharacterID)` 로 그대로 넘김(`정적 확인`). 프로시저는 `SellerID = @CharacterID` 만 보므로(`DB 확인`) 판매자 ID 를 적어 보내면 남의 경매가 취소된다(물품은 판매자에게 우편 반환) | 디투어: `+20 == 세션 캐릭터` 아니면 해제하고 반환. 627 클라이언트는 목록 항목의 판매자 ID 를 넣는다(`0x009F6F7E`, `정적 확인`) = 자기 경매면 자기 ID(`추론`: 취소 버튼이 자기 경매에만 있다는 것) |
| PqBuyAuctionEntry | `0x0059FCD0` | `+32` 를 `AuctionBuyItem(@BuyCharacterID)` 로 넘김. 프로시저가 그 캐릭터의 소지금으로 결제한다(`DB 확인`) = 남의 돈으로 구매 | 디투어(8바이트, 트램펄린은 `call __chkstk` `0x0059FCD8` 로 이어짐): `+32 == 세션 캐릭터` 아니면 해제하고 반환. 627 클라이언트는 `+32` 에 자기 캐릭터 getter 값을 넣는다(`0x009F7057`, `정적 확인`). 8차에서 통과한 경매 구매가 그대로인지 실기 재확인 필요 |

### 3.2 누락이 확인됐지만 이번에 고치지 않은 것 (단순 비교로 못 막음)

요청이 캐릭터 ID 가 아니라 **행 인덱스**만 싣고, 프로시저 시그니처에 `@CharacterID` 가 없다. DLL 에서 막으려면 세션 메모리의 목록 구조를 읽어야 하고(구조 `미확인`), 프로시저에서 막으려면 계약 밖 인자가 필요하다. 권고는 "프로시저가 소유를 못 보는 것"이므로 **DLL 이 처리기 앞에서 `RAY_` 조회 프로시저로 소유를 확인**하는 방식(영역 `db` 의 ODBC 사용; 미구현).

| 패킷 | 처리기 | 요청 | 프로시저(본문 `DB 확인`) | 위험 |
| --- | --- | --- | --- | --- |
| PqSetMailState | `0x00589380` | `+20 MailIDX, +24 State` | `SetMailState`: `WHERE MailIDX=@MailIDX` 만 | 남의 우편 읽음 처리·삭제(상태 0 은 첨부 수령 뒤에만) |
| PqSetGiftState | `0x0058DC60` | `+20 GiftIDX, +24 State` | `SetGiftState`: `WHERE GiftIDX=@GiftIDX` 만 | 남의 선물 상태 변경(거절·삭제) |
| PqDelShortcut | `0x0059BD20` | `+20 ShortcutIDX` | `DelShortcut`: `Id=@ShortcutIDX` 의 캐릭터·키 행 삭제 | 남의 단축 삭제(불편 수준) |
| PqDeleteBingoCard | `0x00576B00` | `+20 cardIdx` | `SetBingoCardState`: `BingoCardIDX` 만 | 남의 빙고 카드 삭제 |
| PqSetCarName | `0x0059BF60` | `+24 아이템 serial(u64)` | `SetCarName(@CarInventoryItemIDX, @CarIDX=세션 차)` | 남의 이름 변경권 아이템 소모 가능성(`미확인`: 프로시저 본문은 226자, 소유 조건 없음) |
| PqGetAttachItem | `0x005895A0` | `+20 MailIDX` | `GetAttachmentItem(@MailIDX, …)` | 남의 우편 첨부 조회(읽기) |
| 길드 3종: PqNominateGuildMember `0x005871B0`, PqQuitGuild 강퇴 분기 `0x00585AE0`, PaInvitingGuild `0x00585540` | | 대상 CID·그룹 IDX | 요청자 권한만 검사, 대상이 자기 길드인지는 프로시저 몫 | 프로시저 본문 `미확인`(길드 표는 재설계 중이라 이번에 읽지 않음) |

### 3.3 살펴봤고 문제없던 것

- `PqDelCharacter` `0x00559570`, `PqRenameCharName` `0x00559DE0`: GS 는 `+20` cid 를 비교하지 않지만 프로시저가 `CharacterID = @CharacterID AND AccountID = @AccountID`(세션 계정)로 거른다(`DB 확인`: `GlobalAccount.dbo.DelCharacter`, `SetCharacterNameForGame`). 이름 변경의 `@AccountID` 출처가 세션이라는 것은 `미확인`.
- `PqMoveAttachItem` `0x005898E0`: 프로시저가 `MailIDX … AND CharacterID=@CharacterID(세션)` 로 거른다(`DB 확인`).
- 세션 값만 쓰는 것(`정적 확인`, 조사 보고): PqSendMail, PqRegisterAuctionEntry(`+20 == 연결 +0xAE4` 아니면 강제 로그아웃), PqCarExpItem, PqSelectCar, 창고 2종, 개인 상점 등록·설정, PqTrade·PqTradeConfirmState, PqKickParty·PqChangePartyBoss, PqInvitingGuild, PqSetGuildMessage·PqSetGuildName, PqAddShortcut·PqGetShortcut.
- 읽기만(위험 낮음): PqGetCarInfo, PqGetCidToGuildInfo, PqUserSubInfo, PqQueryPersonalShopInfo — 남의 정보 조회는 게임 기능이다.
- `미확인`으로 남긴 것: PqBuyPersonalShopItem 의 단가(`+32`)를 프로시저가 검증하는지, PqAcceptGift·PqAcceptGiftCar 의 GiftIDX 소유(프로시저에 세션 CID 는 넘어감), PqTradeMoveToTradeInventory 의 아이템 소유(엔진 `0x0070AD00` 미독), PqFillBingoCell·PqRewardBingoCard, PqPickItem `+28`, PqUndoUserSkill 의 serial, PcDelivery2CidPacket `0x0055B310`(임의 패킷을 다른 세션에 전달 — 627 클라이언트가 보내는지 `미확인`, G14·G16 과 같은 성격).

## 4. 필요한 DB 변경 (이 작업에서 실행하지 않음 — sql-impl, 서버 정지 중)

```sql
-- 임의 규칙: 707·708 을 701–706 처럼 "모든 캐릭터가 보유"로 둔다(KR 원본의 습득 조건은 불명).
-- 없으면 PqUseSkill 707/708 은 부적 유무와 관계없이 result 1 (2.1 의 3번).
INSERT INTO GameDB00.dbo.RC_GetSkillListOwnerallUSER (SkillID, unknow1)
SELECT v.SkillID, 0 FROM (VALUES (707), (708)) AS v(SkillID)
WHERE NOT EXISTS (SELECT 1 FROM GameDB00.dbo.RC_GetSkillListOwnerallUSER AS o WHERE o.SkillID = v.SkillID);
```

- 금칙어: **변경 없음.** `RC627_BlockKeyword.Replacement` 는 종류 1(643행)·종류 2(1,291행) 모두 빈 문자열이다(`DB 확인`; 지시서의 "`*` 반복으로 채웠다"는 실제 DB 와 다르다). 5절 참조.
- 3.2 의 인덱스형 처리기를 프로시저 쪽에서 막는 안은 계약(인자) 변경이 필요해 권하지 않는다.

## 5. 금칙어 필터: 정상 동작과 지금 상태

| 경로 | 누가 | 동작 | 근거 |
| --- | --- | --- | --- |
| 정상 클라이언트 송신 | 627 클라 | 입력 처리 `0x007909F8` 이 금칙어를 "치환 문자 × 글자 수"로 바꾼 뒤 보낸다. 치환 문자는 StringBag `wdBlockChangeWord` = "삐"(없으면 `*`). 결과가 빈 문자열이면 보내지 않음 | `정적 확인`(클라 `0x004D1FE4` 검사, `0x004D2083` 치환, `0x004D2441`) |
| 필드 채팅(유형 0) 서버 | GS | 금칙어 목록을 갖고 있지 않다: `0x0054EF30` 이 `GetBlockKeywordList` 종류 2(열 1)·종류 1(열 1·2)을 읽어 캐시 13 을 만들고 버린다. 원문 그대로 중계 = **580 정상 동작** | `정적 확인` |
| 필드 채팅 수신 | 627 클라 | `PcChatMsg` 수신 처리 `0x004FFEF4` 가 금칙어가 있으면 본문을 치환 결과로 덮어쓴 뒤 표시 처리기 `0x00A6D511` 로 보낸다 = **숨기지 않고 "삐삐"로 표시** | `정적 확인` |
| 귓속말(유형 1) | ChatAgent | 기동 `0x00435890` 이 종류 1 의 열 1 만 읽고 치환어는 **같은 길이의 `*` 를 직접 만든다**(`sub_436100(42, len)`; 열 2 는 읽지 않음). `PcChatMsg` 처리 `0x0043EE70` case 1: 검사 `0x00435AE0` → 치환 `0x00435B50` → 대상에게 전달 | `정적 확인`(직접 재확인) |
| 유형 2·7·9 | ChatAgent / MessengerAgent(`0x0040D630`, `0x00475E60`, `0x00476230`) | 걸리면 버리고 송신자에게 (6,1) = `stDontSendBlockKeyword` | `정적 확인`(조사 보고) |
| 이름 입력 | 627 클라 `0x004D24A6` | 종류 1 + 종류 2 목록으로 검사 | `정적 확인`(조사 보고) |

- 8차 R-A8 의 해석: 하니스(`verify-live-chat.js` 75·116행 `expected.has(text)`)는 원문과 **정확히 같은** 글만 기록한다. 필드 채팅은 받는 쪽 역직렬화 단계에서 원문이라 기록됐고 표시 단계는 "…삐삐…" 라 버려졌다. 귓속말은 CA 가 `**` 로 바꿔 보내서 어느 단계도 일치하지 않았다(`received false`). → 서버·클라이언트 동작은 정상 설계와 맞고, 다른 것은 **하니스 판정**이다(`추론`: 치환된 글이 실제로 도착·표시됐는지는 실기에서 다시 봐야 한다).
- 하니스는 클라이언트의 송신 함수(`0x00791758`)를 직접 불러 "송신 전 치환"을 건너뛴다. 정상 UI 입력이면 원문 금칙어는 서버로 가지 않는다.
- `GetBlockKeywordList` 열 2: GS 만 종류 1 에서 읽어 캐시 13 의 둘째 목록(list1)에 싣는다. 클라이언트에서 list1 을 읽는 코드는 찾지 못했다(`추론`: 전수 xref 는 아님). CA·MA 는 읽지 않는다. KR 원본 캐시의 list1 이 643개 모두 빈 값이므로 **올바른 값 = 빈 문자열, 지금 DB 와 같다.** `*` 를 넣으면 캐시 13 내용이 KR 원본과 달라질 뿐 표시에는 영향이 없다.

## 6. 실기에서 다시 볼 지점 (통과 기준)

기동: `log\rc627_gs.log` 에 `rc627gs ready: 140 patches applied`, `skill param: 7 row(s) filed …`, `switches:` 줄에 `auction_owner`·`skill_use_707_708`·`skill_class_unknown`. `expect FAIL`·종료 코드 0x627 없음.

1. **거래 비밀번호(결함 1)**: 12579 연결로 `PcDealPwdCreate{+20 = 12585}` → `PcDealPwdMsg` 응답 **없음**, `RC_CharacterPassword` 에 12585 행 **없음**, 로그 `security: PcDealPwdCreate #1 dropped (… request id = 0x00003129)`. 같은 식으로 `PqChkDealPwdforSetting`, `PrDealPwdVerify`, `PqDealPwdVerifytoChange`, `PqDealPwdRelease` 에 남의 ID → 무응답·DB 불변(오류 횟수 `ErrorCount` 가 오르지 않음).
2. **회귀 없음(가장 중요)**: 자기 ID 로 생성 → 확인(`PqDealPwdVerifytoChange`) → 변경 → 해제(Mode 0)가 8차 R-C1·R-C3 처럼 응답하고, 가능하면 **클라이언트 UI(메뉴 → 비밀번호 설정)** 로 한 번 — 정상 사용에서 `security: … dropped` 가 찍히면 1.1 의 클라이언트 판독이 틀린 것이다(스위치 `deal_pwd_owner=0` 으로 분리).
3. **경매**: 8차의 등록 → 구매(R-A10)가 그대로 result 0 인지(구매 요청이 `dropped` 되지 않는지), 자기 경매 취소가 되는지. 남의 판매자 ID 로 `PqCancelAuctionEntry` → 무응답·경매 상태 불변, `+32` 를 남의 ID 로 한 `PqBuyAuctionEntry` → 무응답·잔액 불변.
4. **스킬 707·708(결함 2)** — 4절 INSERT 설치 뒤, 요청 레이아웃은 8차 R-B2/B3 과 같게(`+24` 스킬 ID, `+80` = 14017, `+84` 소모할 serial 목록):
   - 부적(아이템 14017) 없이 → `PrUseSkill{707, 3}`, `{708, 3}` (지금: 1).
   - 부적을 보유 레벨의 요구 수(`RC_GetSkillInstanceList` 의 ItemCount; 레벨 1 행이면 5개) 이상 가진 상태에서 serial 목록을 실어 → **`PrUseSkill{707, 0}`** + `PcUpdateSkillExecuting`(스킬 ID 707 그대로) + `PcUpdateSkillUsing`, 인벤토리에서 14017 이 그 수만큼 줄고 `SkillUsingInfo` 행 생성, 로그 `skill use: #1 skill 707 takes the branch of 702`. 708 도 같음. 강제 로그아웃 564·584·600 없음. 부적은 GS 가 로그인 때 읽으므로 **로그인 전에** 넣거나 게임 안 경로(구매·우편)로 준다.
   - 702·703·705 가 이전과 같은지(회귀), `PqUnuseSkill{707}` → `PrUnuseSkill` result 3 이고 서버가 죽지 않는지(580 은 `int 3`).
   - 화면: 클라이언트가 707 을 "투명", 708 을 "공중 회전" 효과로 보이는지(`미확인`: 클라 효과 ID 2003·2009 의 실제 연출).
5. **금칙어(결함 3)**: 하니스 `observe()` 가 고정 접두("…필터 시험")로 시작하는 글도 기록하게 바꾼 뒤 — 필드 채팅: 받는 쪽 read = 원문, display = "삐" 치환 줄 / 귓속말: 받는 쪽 read·display = `*` 치환 줄, 보낸 쪽 (6,4) / 유형 2 에 금칙어 → 보낸 쪽 `stDontSendBlockKeyword`, 다른 사람에게 미전달 / UI 입력 경로면 송신 패킷(`chat_native_write`)이 이미 "삐" 치환.

## 7. 바뀐 파일

```
native627\src\gs\hook_table_security.h   거래 비밀번호 처리기 9개 + 경매 2개 (RC627_HOOK)
native627\src\gs\h_security.cpp          관문 12 → 23개, 스위치 auction_owner, 로그 문구
native627\src\gs\wire_security.h         규칙 kRuleAuctionCancel / kRuleAuctionBuy, sec_request_is_mine
native627\src\gs\hook_table_skillparam.h PqUseSkill switch 3곳, 스킬 분류 함수 2곳
native627\src\gs\h_skillparam.cpp        스텁·패치, 스위치 skill_use_707_708 / skill_class_unknown
native627\src\gs\wire_skillparam.h       legend_use_branch
native627\src\gs\dllmain.cpp             버전 0.11.0-round8
native627\tests\gs_tests_round8.cpp      (새 파일) 규칙·원본 바이트(프롤로그, ret 4, 단일 참조, switch 표 206개, 호출자 2곳)
native627\tests\gs_image_round8.inc      (새 파일) 실제 처리기 주소 호출 11개, 스텁 레지스터 보존, 실제 0x4A8EF0 실행
native627\tests\gs_image_test.cpp        include + 호출 한 줄씩
native627\dist\gs\rc627.ini.sample, native627\README.md
specs-20261125\native-round8-fixes.md    이 문서
```

부작용 기록: `build.cmd test` 가 끝에서 `dist\ta`·`dist\ma`·`dist\ca`(·cs)를 같은 소스로 다시 복사했다(빌드 스크립트의 기존 동작; 소스 변경 없음). `build\bin\rc627gs.dll` 은 0.11.0 으로 바뀌었다(0.10.0 은 `dist\pinned-0.10.0`). LocalDB `RC627H231127` 은 조사 중 정지 상태여서 `sqllocaldb start` 로 두 번 띄워 SELECT 만 했다 — 인스턴스 파이프 이름이 바뀌어 `WORK\sql-pipe.txt`(06:32 기록 `LOCALDB#C590DF11`)는 지금 인스턴스와 맞지 않는다(내가 띄우기 전에도 정지 상태라 이미 맞지 않았다; 파일은 건드리지 않음). IDA 는 `cl-f`·`gs-p`(직접), `ng-i`·`ca-a`·`ma-c`(조사 에이전트)를 읽기 전용으로 열고 저장 없이 닫았다.

## 8. 못 한 것

- 실기 검증 전부(6절).
- 3.2 의 인덱스형 처리기 5종과 길드 3종의 소유 검사, 3.3 끝의 `미확인` 항목, 훑지 못한 처리기 범위.
- 707·708 보유 행 INSERT(4절; DB 쓰기 금지), 707·708 의 습득 경로(`PqAcquireCarSkill` → `BuyLegendAPSkill` 은 `GetSkillImprove` 에만 쓰고 보유 표 `RC_GetSkillListOwner` 에는 쓰지 않는다 — 재접속 뒤 보유가 유지되는지 `미확인`).
- 스킬 분류 함수의 KR 신규 스킬(154–160, 603–605, 부적 효과 2006–2009)에 맞는 분류 값: 지금은 전부 0(임의). 중첩·해제 가능 여부의 원본 규칙은 불명.
- 금칙어: 하니스 수정과 재관찰(검증 담당), 클라이언트가 캐시 13 의 list1 을 정말 쓰지 않는지의 전수 확인.
- G15 의 나머지("현재 비밀번호 확인을 서버가 강제하지 않음")는 그대로다: 자기 캐릭터의 비밀번호는 여전히 확인 요청 없이 `PcDealPwdChange` 로 바꿀 수 있다.
