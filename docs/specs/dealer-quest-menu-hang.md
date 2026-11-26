# 딜러 대화에서 퀘스트 줄 선택 후 멈춤: 원인과 수정안

작성: 2026-11-26 (re-analyst, 정적 분석 + DB SELECT만). 서버·클라 미기동, DB·IDA 쓰기 없음.
선행: `round21-defects.md` 6절(클릭 콜백 미해석), `verify-20261125\native-stage21-live.md` B 이상 3, `sql-dealquest-fix.md`.

## 1. 결론
- **원인(정적 확인)**: 퀘스트 줄을 고르면 클라는 서버가 보낸 `QuestInfo.s1`(+24) 문자열을 대화 마크업(`<d><p><t>…</t></p></d>`)으로 파싱해 `<p>` 개수만큼 페이지를 만든다. 우리 DB의 `RC_GetQuestList.Nvarchar3`(= s1)는 마크업 없는 평문(`한마음마트(역삼1동)의 의뢰입니다.`)이라 **페이지 수가 0**이다. 이 경우 텍스트가 표시되지 않고, 마지막 페이지에서만 켜지는 수락/거절 패널이 켜지지 않으며, "계속(Enter)"은 처리기가 없는 이벤트(`dword_11A7C3C`)만 낸다. 그래서 QqStart가 나가지 않고 대화가 멈춘다.
- 딜 퀘스트에만 해당하는 문제가 아니다. **1,596개 퀘스트 전부** `Nvarchar3`에 `<p>`가 없다(DB 확인). 지금까지 실기 기록의 QqStart 16건은 모두 `tx_inject`이고, 클라 UI가 보낸 QqStart는 0건이다(로그 확인). 그러니 "NPC 퀘스트 대화 통과"는 수락 뒤 목표 진행만 확인한 것이고, UI 수락은 한 번도 확인된 적이 없다.
- 같은 결함이 **완료(보상) 대화**에도 있다. 보상 대화 문자열은 퀘스트 정의 +28 = `Nvarchar5`인데 1,596행 모두 빈 문자열이다(아래 4절).
- KR 클라 캐시에는 퀘스트별 대화 문자열이 없다. `data02.post`는 상점에서 퀘스트 ID로 가는 목록뿐이고, `data16.b`는 NPC에서 퀘스트 ID로 가는 목록뿐이며, StringBag에도 퀘스트별 키가 없다. 클라는 이 텍스트를 서버 `QuestInfo`에서만 받는다(정적 확인: 아래 경로가 클라 정의를 조회하지 않음).

## 2. 클라 경로 (627 KR, `Raycity627KR-analysis.pe` 의사코드)

| 단계 | 함수·주소 | 내용 | 상태 |
| --- | --- | --- | --- |
| 메뉴 항목 추가 | `sub_8F6AF2` | 대화 위젯 +628 벡터(원소 20B)에 항목 추가: `+0 u8 직업 = 0`(퀘스트), `+12 = QuestInfo*`. 제목은 `QuestInfo +16`(이름)과 +36/+38 레벨 제한 | 직업=0 확인. +12 대입은 `sub_C14BFC`의 this가 디컴파일에서 빠져 추론 |
| 키 입력 | `sub_B59FDB` (WM_CHAR 258, 키 13) | 장면 상태(+40)가 6~10이 아니고 위젯이 보이면 `sub_8FB833` | 확인 |
| 메뉴 확정 | `sub_8FB833` → 모드 12(+640)일 때 `sub_ED05DD(list,1,1)` → 목록 이벤트 `dword_14B4B9C` → `sub_8F4CFB` → `sub_8F514D(index)` | 마우스 클릭도 같은 `dword_14B4B9C`를 거쳐 `sub_8F514D`로 간다 | `sub_8F4CFB`→`sub_8F514D`는 확인. `ED05DD`가 이 이벤트를 낸다는 것은 추론 |
| 항목 처리 | `sub_8F514D` case 0 (0x8F514D) | `sub_8DDBF5(panel, QuestInfo)`(패널 +536 ← `+12` 퀘스트 ID, 이름 `+16`), **`sub_8F66AE(widget, 3, &QuestInfo.s1 /* +24 */)`**, `widget[133] = QuestInfo +12` | 확인(`v178`은 `wchar_t*`이므로 `v178+12`는 +24바이트) |
| 대화 텍스트 준비 | `sub_8F66AE` | a2=3 → `sub_8F4E51(13)`(모드 13 = 퀘스트 제공, "계속" 버튼 `w[141]` 표시). `w[153]=w[154]=0`. 문자열 길이가 0이면 `w[152]=NULL`. 아니면 `sub_D64693`(expat 파서, `XML_Parse` 결과 ≠1이면 실패)로 루트 요소를 얻고, **루트의 자식 중 이름이 `p`(`word_10A9944`)인 것의 수를 `w[154]`(페이지 수)로 센다**. 그다음 `sub_8F90A1(0)` | 확인. 평문을 넣으면 expat가 실패하거나 루트 요소가 없어 NULL이 되는 것은 추론이다. 다만 어느 쪽이든 `p` 요소가 0개이므로 결과는 같다 |
| 페이지 표시 | `sub_8F90A1` (0x8F90A1) | `if (a2 < w[154])`일 때만 n번째 `<p>`의 `<t>`를 타자 효과로 출력하고, `w[153]=a2`로 두며, **마지막 페이지이면 `sub_8FC323`**. 페이지 수가 0이면 아무것도 하지 않는다 | 확인 |
| 수락 패널 | `sub_8FC323` 모드 13 | `sub_8DDAB0(panel,1,0)`이 수락/거절(`panel[130]`, `[131]`)을 켜고, "계속"(`w[141]`)을 끄고, 사운드 `ui_quest_popup`을 낸다 | 확인 |
| 다음 Enter | `sub_8FB833` 모드 13 | `panel[130]`(+520)이 보이면 `dword_11A7BD0`(인자 `w[134]`) → 장면 `sub_B5AAB5` → `sub_B5E0A8` → `sub_CA6E5A(퀘스트 ID, +21, …)`(QqStart 경로, "Quest Start. ID: %d" 로그). 패널이 안 보이면 `sub_8F9034`(`w[153]==w[154]-1`)가 참일 때 `dword_11A7C3C`, 거짓이면 다음 페이지 | 확인 |
| 멈춤 | 페이지 수가 0일 때 | 첫 Enter: `0 == 0xFFFFFFFF`가 거짓이므로 `++w[153]=1 < 0`도 거짓이 되고 `w[153]=0xFFFFFFFF`. 그다음 Enter부터는 참이 되어 `dword_11A7C3C`를 낸다. 이 이벤트는 `sub_BBA0D6`만 받고(다른 위젯 `this+236`과 일치할 때), 딜러/NPC 장면 `sub_B5AAB5`에는 처리기가 없다. 결과는 무반응이고 Esc로만 끝난다 | 확인 |

실기 화면과의 대조: 메뉴에서는 "선택(Enter)" 버튼(`w[143]`, 모드 12)이 보이고(`s21-b5-talk.png`), 선택 뒤에는 빈 대화창에 "계속(Enter)" 버튼(`w[141]`, 모드 13)이 보인다(`s21-b5-quest-dialog2.png`). `sub_8F4E51`의 모드별 버튼과 일치하며, 클라가 퀘스트 제공 모드 13에 들어간 뒤 0페이지에서 멈췄다는 판정을 지지한다(정적+화면, 실기 확인 아님). 그 사이 클라 송신이 0건인 것(A10)과도 맞는다.

추가 조건(정상 텍스트일 때): 모드 13·14에서 텍스트에 `[`가 있으면 타자 효과가 진행되는 동안 Enter를 무시한다(`+588` 플래그, `sub_8F90A1`·`sub_8FB833` 첫 분기). 이것은 멈춤이 아니다. `[`와 `]`는 색 코드로, 리터럴 `\n`은 줄바꿈으로, `@CharacterName`은 캐릭터 이름으로 바뀐다(`sub_8F90A1`).

## 3. 서버·DB 경로 (580 GS, 원본 동작)

| 필드 | 출처 | 근거 주소 | 상태 |
| --- | --- | --- | --- |
| `GetQuestList` 결과 열 → 행 객체 | Int1 @+16, Nvarchar1 @+28, Tinyint1 @+32, **Nvarchar2 @+44, Nvarchar3 @+52, Nvarchar4 @+60, Nvarchar5 @+68**(문자열 포인터) | 행 ctor `0x6A0800` | 확인 |
| 행 → 퀘스트 정의 | 정의 +0 ID, +8 이름(Tinyint1 하위 2비트가 1이면 `(Lv%d) %s`, 2이면 `(CarLv%d) %s`), +16 ← Nvarchar2, **+20 ← Nvarchar3**, +24 ← Nvarchar4, **+28 ← Nvarchar5** | `0x69D320`(조립), `0x6A2F00`(복사) | 확인 |
| 정의 → `QuestInfo` | +16 이름 ← 정의 +8, **s1 +24 ← 정의 +20(Nvarchar3)**, s2 +28 ← 정의 +16(Nvarchar2), s3 +32 ← 빈 문자열 | `PrGetDealQuest` 생성 `0x6E4C80`. QrStart `0x6A64A0`, QrReward `0x698070`, QrTalkNpc `0x6A77B0`, PcUpdateQuestList `0x6A9690`, 퀘스트 시작 아이템 `0x577EE0`도 같은 방식 | 확인 |
| 딜러 완료 대화 | `PrTalkDealClient`의 +40에 완료할 딜 퀘스트가 있으면 +28 대화 ← **정의 +28(Nvarchar5)** | `0x6E4270` 61~66행 | 확인 |
| NPC 완료 대화 | `QrTalkNpc{+32=2}` +36 ← (진행 객체 +16)+28 = Nvarchar5 | `0x6A77B0` 35~52행 | 진행 객체 +16이 정의라는 것은 추론 |
| 클라 완료 대화 | `PrTalkDealClient +40 ≠ 0` → `sub_8F66AE(w, 4, +28 텍스트)` → 모드 14 → 마지막 페이지 `sub_8FC323`이 보상 버튼(`panel[132]`, `[133]`)을 켠다 → `dword_11A7BD8` → QqReward | `sub_B5F4B7`, `sub_8FC323` 모드 14, `sub_8FB833` 모드 14 | 확인 |

DB 현황(`GameDefinition.RC_GetQuestList`, SELECT):
- 행 1,596. `Nvarchar3`에 `<p>`가 있는 행 0. 길이 0인 행 1(627042 검증용). 최대 길이 30자.
- `Nvarchar5`는 1,596행 전부 빈 문자열. `Nvarchar4`는 `의뢰를 완료했습니다. 보상을 받으세요.` 또는 빈 문자열.
- 열 타입은 모두 `nvarchar(50)`(max_length 100바이트)이고 NULL을 허용한다. 마크업 21자에 본문 30자를 더하면 51자라 **열을 넓혀야 한다**.
- `& < >`가 들어간 행 0(이스케이프 불필요). `[`가 들어간 행 0.
- 딜 퀘스트 예: 4009 `Nvarchar3 = 한마음마트(역삼1동)의 의뢰입니다.`

## 4. 메울 위치

### SQL (sql-impl) — 이번 수정의 본체
1. `ALTER TABLE dbo.RC_GetQuestList ALTER COLUMN Nvarchar3 nvarchar(400) NULL;` 같은 방식으로 `Nvarchar5`도 바꾼다. `nvarchar(max)`는 쓰지 않는다(LOB 결과 열 금지, 설치기의 `assert_no_lob_result_columns`). 고정 폭 행 버퍼는 SQL 쪽 타입 폭으로 잡힌다(`analysis-v2\10-server580\common\db-framework.md` 192행). `GetQuestList`는 열을 그대로 SELECT하므로 프로시저는 바꾸지 않는다.
2. 제공 대화(s1):
   `UPDATE dbo.RC_GetQuestList SET Nvarchar3 = N'<d><p><t>' + Nvarchar3 + N'</t></p></d>' WHERE Nvarchar3 IS NOT NULL AND Nvarchar3 <> N'' AND Nvarchar3 NOT LIKE N'<d>%';` → 1,595행.
   빈 행 627042는 `N'<d><p><t>' + Nvarchar1 + N'</t></p></d>'`로 채운다(임의 결정).
3. 완료 대화(보상 대화):
   `UPDATE dbo.RC_GetQuestList SET Nvarchar5 = N'<d><p><t>' + CASE WHEN Nvarchar4 <> N'' THEN Nvarchar4 ELSE N'보상을 받으세요.' END + N'</t></p></d>' WHERE ISNULL(Nvarchar5, N'') = N'';` → 1,596행(빈 Nvarchar4의 대체 문구는 임의).
   `Nvarchar4`(정의 +24)는 GS에서 퀘스트 패킷으로 복사되는 곳을 찾지 못했다. 그대로 둔다.
4. 생성기 반영: `tools-quest\gen_quests.py`(t5·t6 대응 열)와 `install-dealquest-fix627.py` 107행의 문구도 같은 마크업으로 바꾼다. 재실행할 때 평문으로 되돌아가지 않게 하기 위해서다. 백업은 바꾸기 전 `Int1, Nvarchar3, Nvarchar5`를 CSV로 남긴다.
5. GS는 기동할 때 정의를 읽으므로 서버를 멈춘 상태에서 설치하고 재기동한다.

### 어댑터·DLL
- 바꿀 것 없음. `QuestInfo` 쓰기 훅(`kQuestInfo` 0x0049F960, 끝 u16)은 문자열을 건드리지 않는다(`native627\src\gs\h_wire.cpp` `hook_questinfo`).
- 대안(권장하지 않음): GS `0x6E4C80`·`0x6A77B0` 등 7곳에서 s1을 마크업으로 감싸는 훅. 데이터로 고칠 수 있으므로 SQL로 처리한다.

## 5. 실기 확인 절차 (verifier)
전제: 위 SQL을 설치하고 GS를 재기동한다. 12579에 딜러 1748 계약이 있다(21차에서 넣은 행).
1. 1748에 접근해 Enter를 누르면 메뉴에 "거래하기"와 `(Lv2) 한마음마트(역삼1동)의 의뢰 1`이 보인다. 원시 `PrGetDealQuest`의 QuestInfo s1이 `<d><p><t>`로 시작하는지 본다(클라 `client-*.ndjson` 수신 바이트).
2. 퀘스트 줄을 선택(방향키+Enter와 마우스 클릭 각각)하면 대화창에 `한마음마트(역삼1동)의 의뢰입니다.`가 타자 효과로 나온다. 이어서 "계속" 버튼이 사라지고 수락/거절 버튼이 나오며 `ui_quest_popup` 소리가 난다. 화면을 캡처한다.
3. 수락(Enter)하면 `point = "tx"`(주입 아님) `QqStart{4009}` → `QrStart`가 오고, 퀘스트 로그에 항목이 생기며, DB `RC627_QuestLog`에 행이 생긴다. **판정 기준: UI 송신 QqStart 1건 이상.**
4. 목표 딜러(4009의 대상 = 토림촌)에서 대화하면 `PrTalkDealClient +40 = 4009`, +28 = 마크업 완료 문구가 오고, 보상 대화가 나온 뒤 보상 버튼이 보인다. Enter를 누르면 `tx QqReward` → `QrReward{1}`이 오고 돈과 경험치가 바뀐다.
5. 회귀: 일반 퀘스트 NPC(예: 254)에서 같은 UI 수락이 되고, NPC 완료 대화(`QrTalkNpc +32=2`)에서 보상 버튼이 보이는지 확인한다.
6. 실패하면 갈림 관찰: 선택 직후 위젯 `+612`(`w[153]`)과 `+616`(`w[154]`)의 값을 본다. `w[154] = 0`이면 텍스트가 아직 평문이다(DB나 재기동 문제). `w[154] ≥ 1`인데 버튼이 없으면 `sub_8FC323`에 중단점을 걸어 확인한다.

## 6. 남은 불확실성 (영향이 큰 순서)
1. `sub_CA6E5A`(QqStart 전 클라 검사): 결과 1이면 `stQuestMaxCount`, 2이면 다른 팝업을 띄운다. 조용히 멈추지는 않지만, 레벨이나 개수 조건에 걸리면 QqStart가 나가지 않는다. 실기 3단계에서 팝업이 뜨는지 본다.
2. 메뉴 원소 +12가 QuestInfo라는 것(추론): case 0이 이 포인터의 +12와 +16(ID·이름)을 읽고 메뉴 제목이 정상이므로 강하게 지지된다.
3. 마크업 문자열 길이와 wstring 전송 한도: 51~70자 정도로, StringBag의 더 긴 마크업 문자열이 정상 표시되므로 문제 없다고 추론한다.
4. NPC 완료 대화 출처(진행 객체 +16 = 정의, 추론): 5단계 5번 관찰로 확정한다.
5. 여러 페이지(`<p>` 여러 개)나 `<autoClose>` 같은 고급 마크업은 이번 범위가 아니다. 한 페이지 한 `<t>`로 충분하다.
