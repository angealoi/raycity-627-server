# NPC 대화 목표 퀘스트의 "(완료)" 표시와 보상 거부 (stage9 결함 3) — 원인 판정과 명세

작성 2026-11-25, re-analyst. 정적 분석과 기존 실기 산출물(`native-stage9-q2\`) 재독만 했다. 서버·클라이언트는 띄우지 않았다.

## 0. 기존 보고와 다른 점 (먼저 읽을 것)

`verify-20261125\native-stage9-live.md` 결함 3은 두 가지를 결함으로 적었다. 둘 다 근거가 더 강한 쪽은 이 문서다.

| 기존 서술 | 이 문서의 판정 | 근거 |
| --- | --- | --- |
| "수락 직후 로그에 (완료)" = 서버가 보낸 값이 잘못돼 클라이언트 완료 판정을 통과 (추론) | **원본 클라이언트의 의도된 표시다.** 퀘스트 로그·퀘스트 바는 "목표 전부 달성" **또는** "현재 마지막 단계의 NPC 대화 목표만 남음"이면 `(완료)`를 붙인다. 서버 값과 무관하다 | 정적 확인: CL627 `0x00CA06DA`(아래 2절). CL590 `0x00C1FEEE`와 명령어 단위 동일(`function-map.csv`, identical 1.000). 클라이언트가 스크립트에 넘기는 이름이 `completedExceptAnyNpc`·`completedExceptNpcId`(`0x00D409E3`) |
| "클라이언트가 보상 요청을 스스로 보내 팝업" | **클라이언트는 QqReward를 보내지 않았다.** 팝업을 부른 QqReward는 하니스가 주입한 `reward3`(cmd13)이다 | 실기 로그 재독: `native-stage9-q2\client-a.ndjson`의 QqReward는 전부 `point = tx_inject`(reward-early, reward, reward2, reward3, reward4), 클라이언트 자체 송신(`tx`) 0건. 513.507 s `tx_inject QqReward reward3` → `QrReward{720385, result 2}` → 클라이언트 `0x00B62141`이 result 2에서 `stQuestRewardAgain` 팝업. 이 팝업이 닫히지 않은 채 cmd15 스크린숏(`s9-q2-questlog3.png`)에 남았다. cmd12 스크린숏(`s9-q2-questlog2.png`, 주입 전)에는 `(완료) 한체형의 의뢰 3`만 있고 팝업이 없다 |
| 서버 QqReward 거부 = 결함 | **정상 동작.** 목표를 하나도 달성하지 않은 퀘스트(상태 0)에 보상을 요청했으니 580 GS가 `QrReward{result 2}`로 거부한 것이다 | 정적 확인: GS `0x00698070` 퀘스트 상태(+12) ≠ 1 → result 2 (`hook_table_questauto.h` kQuestRewardStateCheck `0x698085`) |

**결론: 결함 3은 결함이 아니다(서버·SQL·DLL 수정 대상 없음). 시험 절차(하니스)와 기대값을 고친다.** NPC 대화 퀘스트의 정상 흐름(수락 → 대상 NPC에게 QqTalkNpc → QcObjectiveUpdate·QcComplete·QrTalkNpc{2} → QqReward 성공)은 같은 세션 cmd14(720385)와 앞선 720383에서 이미 실기 확인됐다.

## 1. 서버(580 GS) 쪽 — 진행 카운트가 오르는 곳

| 항목 | 내용 | 근거 | 상태 |
| --- | --- | --- | --- |
| 목표 종류 | 5 = NPC 대화. 서버 객체 `QuObjectiveNpc`, 대상 NPC ID = 객체 +28 (`GetQuestOJTList` 열 5 `int5`) | `0x0069B7E0` `_RTDynamicCast(..., QuObjectiveNpc)`, `+28 == npc+80` | 정적 확인 |
| 진행 트리거 | `QqTalkNpc{u64 NPC 키 @+24}` → `0x006E3060` → 퀘스트 관리자 `0x006A77B0(conn, npc)` → 진행 중 퀘스트마다 `0x0069B7E0` | handlers-part3 행 269, `0x006A77B0` 첫 루프 | 정적 확인 |
| 판정식 (`0x0069B7E0`) | 퀘스트 상태(+12)가 0 또는 1이고, 목표 종류(+13)==5, 목표 단계(+14)==0 또는 == 퀘스트 현재 단계(+32), NPC ID 일치 → `0x0069C4E0(conn, 목표, 현재횟수(+16)+1)` | 의사코드 직접 | 정적 확인 |
| 횟수 반영 (`0x0069C4E0`) | 횟수 설정 → `SetQuestOJT`(DB `0x00551300`) → 모든 목표가 `+16 ≥ +18`이면 완료 → `QcObjectiveUpdate{u32 퀘스트, u32 목표번호(+12), u16 횟수, u32, u32 단계}` 송신, 이전 상태가 0이고 전부 달성이면 `0x00697F80`(완료 처리, QcComplete) | 의사코드 직접 | 정적 확인 |
| 대화 응답 | 위 판정이 참이고 퀘스트 상태가 1이 되면 `QrTalkNpc{+24,+28 NPC 키, +36 대사, +32 = 2, +40, +80 퀘스트 ID, +84 이어받을 퀘스트}` (보상 대화) | `0x006A77B0` 172~266행 | 정적 확인 |
| 수락 응답 | `QqStart` → `AddQuest` + 목표마다 `AddQuestOJT(…, 0)` → `QrStart{u32, QuestInfo}`. QuestInfo 목표 목록(+64)의 각 `QOjtParam*`에 현재 횟수(+16)=0, 필요 횟수(+18)=정의 값이 실린다 | `0x006A64A0`, `QOjtParamBase` 쓰기 `0x0049D360` | 정적 확인 |
| QqReward 거부 조건 | 퀘스트 상태(+12) ≠ 1 → `QrReward{result 2}`. 보상 처리 `0x569B90` 실패·`SetQuestState` 실패 → 무응답 | `0x00698070`, `0x698085` | 정적 확인 |

### 목표 객체 와이어 (QuestInfo +64 목록 원소) — 580 = 627

| 필드 | 타입·폭 | 580 GS 쓰기 | 627 CL 읽기 | 상태 |
| --- | --- | --- | --- | --- |
| 목표 번호 | u8 @+12 | `0x0049D360` | `0x004A4ECC` | 정적 확인 |
| 목표 종류 | u8 @+13 | 같음 | 같음 | 정적 확인 |
| 단계 | u8 @+14 | 같음 | 같음 | 정적 확인 |
| 현재 횟수 | u16 @+16 | 같음 | 같음 | 정적 확인 |
| 필요 횟수 | u16 @+18 | 같음 | 같음 | 정적 확인 |
| (종류 5·`QOjtParamNpc`) NPC ID | u32 @+20 | `0x0049DC80` | `0x004A5EFA` | 정적 확인 |
| (종류 5) NPC 이름 | 문자열 @+24 | `0x0049DC80`(`0x004028E0`) | `0x004A5EFA`(`0x0040BCF6`) | 정적 확인(폭·인코딩은 이번에 펼치지 않음; 실기에서 대화창 이름이 정상 표시) |
| (종류 23·24 `QOjtParamRace`) | 기반만 | `0x0049EB90` | `0x004A6BF8` | 정적 확인 |

목표 객체 직렬화는 590 CL ↔ 627 CL `same`(`object-signatures-590-627.csv`), GS ↔ CL627도 위처럼 필드 순서·폭이 같다. 레이아웃 차이는 QuestInfo 끝 u16 @+106 하나뿐이며 이미 DLL(D02)이 처리한다.

## 2. 클라이언트(627) 쪽 — "(완료)" 판정식

| 함수 (CL627 / CL590) | 의미 | 판정식 | 상태 |
| --- | --- | --- | --- |
| `0x00CB8944` / `0x00C3945D` | 목표 하나 달성 | 클라이언트 목표 객체 `u16 +20 ≥ u16 +22` (QOjtParam +16/+18을 옮겨 담은 값으로 추론) | 정적 확인(식), 추론(출처 필드 대응) |
| `0x00C9FA50` / `0x00C1F264` | `completed` | 퀘스트 항목의 목표 목록(+28..+32) 전부 `0x00CB8944` 참 | 정적 확인 |
| `0x00CA06DA` / `0x00C1FEEE` | `completedExceptAnyNpc` | 모든 목표가 `0x00CB8944` 참 **이거나** (단계(+14) == 항목 +44 `ojtMaxSequence` **그리고** 종류(+13) == 5) | 정적 확인 |
| `0x00CA066B` | `completedExceptNpcId` | 위 조건의 NPC 목표가 가진 NPC ID(목표 +36) | 정적 확인 |
| `0x00D409E3` | 스크립트 노출 | `completed`, `completedExceptAnyNpc`, `completedExceptNpcId`, `ojtSequence`(+40), `ojtMaxSequence`(+44) | 정적 확인 |

`(완료)` 문자열은 문자열 표 `wrComplete1`·`wrComplete2`(`data09.strings.json` 3361·3362행)이고, 이를 붙이는 곳은 퀘스트 바 `0x008EC9E9`(`C9FA50 || CA06DA`이면 `wrComplete2`) 와 퀘스트 로그 `0x008D65CA`(`wrComplete1`), 퀘스트 알림 `0x00AFCD47`, `0x00CD7525`도 같은 `C9FA50 || CA06DA`를 쓴다. 정적 확인.

반면 **보상 버튼**은 퀘스트 정보창 `0x008E5A84`에서 `0x00C9FA50`(엄격한 완료)일 때만 켜진다(`v19[130]` vt+40(1)). 따라서 원본 UI로는 NPC 대화만 남은 퀘스트에서 보상 버튼을 누를 수 없고, 대상 NPC에게 가서(정보창의 "…에게 찾아가기") 대화해야 한다. 정적 확인.

결과: 서버가 횟수 0/필요 1을 정확히 보내도 종류 5·단계 = 최대 단계이면 로그에 `(완료)`가 붙는다. 580 클라이언트도 같은 함수라 원본 서비스에서도 같았다(추론, 함수 동일성은 정적 확인).

## 3. DB 정의 대조 (GameDefinition, 읽기 전용 SELECT, 2026-11-25)

`QuestOJTList` (= `GetQuestOJTList` 결과 열 순서: int1 목표 번호, int2, tinyint3 단계, tinyint4 종류, int5~int8 인자, smallint9 필요 횟수)

| QuestID | int1 | int2 | tinyint3 | tinyint4 | int5 | int6 | int7 | int8 | smallint9 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 720385 | 1 | 1 | 1 | **5** | **254** | 0 | 0 | 0 | 1 |
| 720386 | 1 | 1 | 1 | **5** | **132** | 0 | 0 | 0 | 1 |
| 12051 | 1 | 1 | 1 | 23 | 0 | 0 | 0 | 0 | 1 |
| 720005 | 1 | 1 | 1 | 23 | 0 | 0 | 0 | 0 | 1 |
| 12001 (정상 완료된 대화형) | 1 | 1 | 1 | 5 | 9 | 0 | 0 | 0 | 1 |

`RC_GetQuestList`의 두 묶음 행도 이름·문구·Tinyint 열 구성이 같다(차이는 Smallint/Tinyint3 레벨 값뿐). 필요 횟수 0·종류 열 오기·NPC 키 형식 문제는 없다: NPC 254 대화(cmd14, 키 `0x90000<<32 | 254<<16`)로 `QcObjectiveUpdate`·`QcComplete`·`QrTalkNpc`가 오고 보상까지 지급됐다(실기 확인, 기존 산출물). 종류 5 전체 551행의 필요 횟수는 모두 1.

## 4. 메울 위치

| 대상 | 바꿀 것 | 비고 |
| --- | --- | --- |
| GS DLL (`native627\src\gs\`) | 없음 | 580 진행·보상 로직이 627 클라이언트 기대와 같다 |
| SQL (정의·프로시저) | 없음 | 정의 행 정상 |
| 하니스·검증 절차 | (1) NPC 대화 퀘스트의 기대값을 "수락 직후 로그 `(완료)`, 정보창 목표 문구 `[NPC]에게 말을 거세요.`와 `…에게 찾아가기`, 보상 버튼 꺼짐"으로 바꾼다. (2) 수락 직후 `QqReward` 주입은 **거부(result 2)가 기대값**인 음성 시험으로만 쓰고, 그 뒤 팝업(`stQuestRewardAgain`)을 닫고 다음 단계로 간다. (3) 양성 경로: `QqTalkNpc{대상 NPC 키}` → `QcObjectiveUpdate{횟수 1}`·`QcComplete`·`QrTalkNpc{+32=2}` → (보상 대화) `QqReward` → `QrReward{1}` | verifier 담당 |
| `native-stage9-live.md` 결함 3 | "결함 아님(원본 클라이언트 표시 규칙 + 하니스 주입)"으로 정정 | 호출자 판단 |

## 5. 검증 방법 (실기에서 갈리는 관찰점)

1. 새 NPC 대화 퀘스트를 원본 UI로만 진행(하니스 주입 금지): 수락 → 로그 `(완료)` → 정보창 보상 버튼이 비활성인지(화면). 이 상태에서 클라이언트가 `QqReward`를 보내지 않는지(`client-*.ndjson`에서 `point = tx` QqReward 0건).
2. 대상 NPC에게 실제 접근해 대화 → `QcObjectiveUpdate` 횟수 1, `QcComplete`, `QrTalkNpc +32 = 2`, 보상 대화의 보상받기 → `QrReward result 1`, `RC627_QuestLog.QuestState = 2`, `RC627_QuestObjectiveLog` 횟수 1.
3. (선택) 레이스 목표 + 대화 목표 2개짜리 퀘스트(ID 5의 배수, 레벨 10 이상): 레이스 목표가 0/n인 동안은 `(완료)`가 붙지 않고, 레이스 목표 달성 뒤에야 붙는지 — `0x00CA06DA`의 "다른 목표는 달성돼야 함" 조건 확인.

## 6. 남은 불확실성 (영향 큰 순)

1. **퀘스트 항목 +44(`ojtMaxSequence`)를 클라이언트가 어디서 채우는지 미확인.** 목표 단계(+14) 최대값으로 추론. 만약 서버가 보내는 별도 값(예: `QcObjectiveUpdate`의 마지막 u32 = 서버 퀘스트 +32 현재 단계)에서 온다면, 단계가 여러 개인 퀘스트에서 표시 시점이 달라질 수 있다. 지금 정의는 모든 목표가 단계 1이라 영향 없음(정적 확인: 종류별 집계에서 tinyint3 값은 생성기가 1로 고정, 스펙 4절).
2. **UI 이벤트 `dword_11A7C40`·`dword_11A7BD8`(`0x00B5AAB5`)가 어느 버튼인지 미확인.** 둘 다 `0x00B5E352` → `0x00CA7362(…, 0)`로 QqReward를 만든다. 원본 UI 중 `completedExceptAnyNpc` 상태에서 이 이벤트를 낼 수 있는 버튼이 있다면 사용자도 같은 팝업을 볼 수 있다(그래도 서버 거부는 정상). 실기 관찰점: 위 5-1에서 로그 항목·퀘스트 바 항목 클릭 시 `tx QqReward` 발생 여부.
3. (곁가지) QuestInfo +106 u16은 클라이언트에서 **자동 완료 비용(포인트)**으로 쓰인다: `0x008E5A84`가 `wrQuestInfoAutoCompletePoint`에 이 값을 넣고, `값 ≤ 잔액(dword_118F70C)`이면 자동 완료 버튼 활성, `값 ≠ 0`이면 버튼 표시(vt+40). `objects\QuestInfo.md`의 "의미 미확인"을 갱신할 근거다(정적 확인: 읽는 곳; 버튼 슬롯 의미는 추론). DLL이 이 칸에 0을 쓰면 자동 완료 버튼이 보이지 않는다 — 기능 03(questauto) 검증 때 확인 필요.
4. NPC 이름 문자열(@+24)의 폭(바이트/UTF-16)은 이번에 펼치지 않았다. 실기 화면에서 이름이 정상이므로 영향 없음.
