# native627 9차 실기 검증 (2026-11-25 12:08-13:24): GS 0.11.0(패치 140) + 퀘스트·미션·목적지 정의 대량 설치 뒤

판정: **기동 실패 1건(결함), 서버 크래시 결함 1건 추가 발견, 퀘스트는 NPC 대화·레이스 승리 유형이 수락→목표→보상까지 실기로 동작.**
- **결함 1 (기동 차단)**: `MissionOJTList` 의 종류 30 행(미션 6200~6202, 아이템 먹기)이 DB 에 있으면 GS 가 기동 중 `__debugbreak`(0x80000003, `sub_6684A0` 0x668B7D)로 죽는다. 2/2 재현, 런처가 전체를 내린다. 이 3행을 치우면 기동한다(시험 동안만 치웠고 끝에서 복원함). 그래서 아이템 먹기 미션(C 일부)은 실기 불가.
- **결함 2 (원격 크래시)**: 클라이언트가 `PqTalkDealClient{상점 ID}` 를 보내면 GS 가 `__debugbreak`(0x6DEB33, `sub_6DEAD0`)로 죽는다. 원인은 `DealQuestList` 143행 전부가 퀘스트 정의에 없는 퀘스트 ID(4002~4905대)를 가리킴(143/143, 상점 72곳 전부).
- 그 밖: 퀘스트 NPC 대화형 퀘스트가 수락 직후 클라이언트에 "(완료)" 로 보인다(서버 목표 횟수 0), 거래 비밀번호·경매 소유 검사·스킬 707·708·금칙어 치환은 통과.

표기: 실기 = 627 클라이언트로 직접 봄(클라이언트 쪽 Frida 만, 서버 Frida 0). 화면 = D3D9 백버퍼 덤프(`verify-20261125\shots\s9*.png`). 패킷 주입 = 클라이언트의 패킷 송신 함수에 필드를 넣어 보냄(UI 경로 아님). DB = 시험 중 SELECT. 정적 = IDA 읽기 전용 복사본 의사코드.

## 판정표

| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| A0 | 배치: 서버 폴더 DLL = `pinned-0.11.0` | 실기(해시) | 통과 | SHA256 앞 12자리 gs 4ee90b4578c5, aa a0b136f2d7e8, ca f4ad9adb801b, ma a9e842930865, ra e36ab253c355, ta 5357fc45e211 가 서버 폴더·pinned 동일. 서버 폴더에 `rc627.ini` 없음 |
| A1 | 런처 `--check` | 실기 | 통과 | 오류 0 경고 0(12:07; `[확인]` 필수 프로시저 10개, 내장 중계) |
| A2 | 7종 기동(정의 대량 적재 뒤 첫 기동) | 실기 | **실패** → 우회 뒤 통과 | 첫 두 번(12:08:36, 12:10:27) 모두 GS 가 `rc627gs ready: 140 patches applied` 뒤 약 10초에 `비정상 종료 0x80000003`, 런처가 전부 정지(종료 코드 4). 덤프 `GameServer_20261125_120847.dmp`, `_121038.dmp`. 종류 30 행 3개 제거 뒤(12:13:29) 약 9.4초에 준비: `rc627gs ready: 140 patches applied`, aa 16, ca 10, ma 11, ra 26, ta 14, 패치 실패 0, 정의 적재 `Execute failed` 0 |
| A2a | 패치 수 140·스위치 | 실기 | 통과 | `rc627_gs.log` 12:13:30 switches 줄에 `deal_pwd_owner auction_owner skill_param_707_708 skill_use_707_708 skill_class_unknown mission_eat_item` 포함, `skill param: 7 row(s) filed for the legend skills 707 / 708`(12:13:37) |
| A2b | 새 .dmp 0 | 실기 | **실패** | 3개 늘었다(12→15): 12:08:47, 12:10:38(결함 1), 12:53:22(결함 2). 종류 30 우회 뒤 기동 크래시는 없다 |
| A3 | 로그인 2계정(퀘스트 있는 캐릭터의 PrUserLogin·QuestInfo) | 실기 | 통과 | 12579/12585/12690 모두 `PrUserLogin`·`PcUpdateQuestList`·`PcNotifyAvailableQuests`·`PrEnterField` 수신(`native-stage9-d1\cmd01.out`, `native-stage9-q2\client-a.ndjson`). 12690 은 퀘스트 진행 중 재로그인에서도 `PcUpdateQuestList` 수신. ready 시간 40.7~72.6초(8차 40.7초) |
| A4 | 필드 5분 | 실기 | 통과 | d2 세션 두 클라이언트 필드 341/323초, detached [false,false], 오류 이벤트 0(`native-stage9-d2\cmd06.out`) |
| A5 | 채팅·귓속말 | 실기 | 통과 | `native-stage9-chat\multiplayer-verification.json` 일반 문장 필드 1·귓속말 1 received/display true |
| A6 | 레이스 완주 + 레벨업 | 실기+화면+DB | 통과(1회 실패 후 재현 안 됨) | 1차(d1): a 완주(12579 레벨 1→6, 경험치 636), b(12585)는 `PcRaceHackSuspect` 후 GS `hack suspect: type 3 … forced log-out 8920`(12:17:13)로 강제 종료. 2차(q4, a=12690, b=12585): 둘 다 완주(cp 응답 58/58, 해킹 의심 0), 12690 레벨 7→13, 12585 1→6. b 의 1차 실패는 같은 DLL·서버로 재현되지 않음(원인 미확정, 아래 결함 후보 3) |
| A7 | 경매 등록·구매 | 실기 | 통과 | `native-stage9-auc\auction-live-result.json`: 등록 listing 63 result 0, 구매 result 0, 잔액 [1700, 20000] = 8차와 같음, 수익 메일·도착 아이템 정상 |
| A8 | 거래 | 실기 | 통과(1회 설정 오류) | 첫 시도는 12579 의 시작 위치가 레이스 뒤 (342,154)로 바뀌어 두 클라이언트가 약 400m 떨어진 탓에 수락 직후 `PcTradeClose 1004`(원인은 거리로 `추론`, 서버 결함 아님). 시작 위치를 원래 값으로 되돌리고 재시험: 금액 1000/1000 → 970/1030, 아이템 6724 12585 로 이동, 7단계 응답 전부(`native-stage9-trade\trade-result.json`) |
| A9 | 캡슐 창 | 실기+화면 | 통과 | `ui_run capsuleOpen` state 1, `s9-bonus-capsule-dialog.png` 캡처 파일 생성(내용 눈으로 확인은 못 함) |
| B1 | 퀘스트 NPC 대화 → QrTalkNpc | 패킷 주입 + 화면 | 통과 | `QqTalkNpc{+24 u64 NPC 키}`. NPC 키 = `0x0009_0000_0000_0000 \| (NPC ID << 16)`(PcAddNpc 덤프 `npc_list`로 확인: 132 → `0x9000000840000`, 201 → `0x9000000c90000`). NPC 132 응답은 시작 가능 2 + 예고 1(`native-stage9-q2\cmd01.out`). 화면 `s9-q2-talk-2000.png`: NPC 계박사(254) 대화창에 "특수아이템 구입", "(Lv1) 계박사의 의뢰 1", "(Lv4) 계박사의 의뢰 5"가 보임(칸 위치: 목록 항목 이름 = 퀘스트 이름 열) |
| B1a | 퀘스트 428개 NPC 52·301개 NPC 18·125개 NPC 66 응답 | 패킷 주입 | 통과(수신·처리) / 화면 미확인 | 레벨 50 캐릭터(12579 레벨 임시 50)로 `QqTalkNpc`: NPC 52 → 시작 가능 107, NPC 18 → 76, NPC 66 → 32, 클라이언트 detached false, 서버 크래시 없음(`native-stage9-q5\cmd01.out`). 대화창 화면은 뉴스 창이 가려 못 찍음(`s9-q5-npc52.png`) |
| B1b | NPC 대화 목록 전수 | 패킷 주입 | 통과(1건 예상된 무응답) | 퀘스트 소유 NPC 36 + 대화 목표 NPC 24 = 60개 ID 모두 응답, 무응답은 NPC 246 하나(정의 문서에 NPC 정의 없음으로 적혀 있음)(`native-stage9-q2\cmd06.out`) |
| B2a | 수락 → NPC 대화 목표 → 보상(레이서 경험치/차량 경험치/레인/아이템) | 패킷 주입 + DB + 화면 | 통과 | 720383: `QqStart` → `QrStart`+`PcNotifyAvailableQuests`, DB `RC627_QuestLog`(87, 상태 1)·`RC627_QuestObjectiveLog` 횟수 0; 조기 `QqReward` → `QrReward` 거부; 대상 NPC 132 `QqTalkNpc` → `QcObjectiveUpdate`+`QcComplete`+`QrTalkNpc`; `QqReward` → 경험치 636→661(+25), 소지금 0→370, 차량 경험치 424→436(+12), 상태 2. 720384(보상에 아이템 포함): 소지금 +510, 경험치 +25, 차량 +12, 아이템 3490 가 칸 0 에 생성. 클라이언트 채팅창에 "<획득한 레인>:+370 레인 / <차량 경험치>:+12 exp / <레이서 경험치>:+25 exp" 표시(`s9-q2-menu.png`) |
| B2b | 레이스 승리형 | 실기 + DB | 통과 | 12051·720005(둘 다 "레이스 승리 1회") 수락 뒤 2클라 레이스에서 a 가 1위: 두 퀘스트 목표 횟수 1, `QcObjectiveUpdate`·`QcComplete` 수신(`native-stage9-q4\cmd01.out`). `QqReward` 로 720005: 소지금 +580, 경험치 +25, 차량 +12; 12051: +370, +25, +12, 아이템 3490 칸 1 |
| B2c | 딜러 방문형 | 패킷 주입 | **실패(GS 크래시)** | 결함 2 참조. 목표 자체는 확인 못 함 |
| B3 | 선행 연결 | 패킷 주입 + 화면 | 통과 | 선행 미완료 720384(선행 720383)에 `QqStart` → 응답 없음·DB 행 없음; 720383 완료 후 `QqStart` 720384 성공. NPC 대화창에는 선행이 있는 계박사의 의뢰 2(12052)는 안 보임(위 화면) |
| B4 | 퀘스트 로그 창 | 화면 | 통과 | 메뉴 → "퀘스트 L" → "퀘스트 정보(L)" 창(`s9-q2-questlog.png` 빈 목록, `s9-q2-questlog2.png` 3건). 상세 패널: 의뢰인, 수행인, 의뢰내용 "레이스에서 1회 승리하세요.", 진행 "레이스 승리 - 0/1", 보상 EXP 25 / RAIN 370 / EXP 12 / 아이템 껌 = 정의 값 그대로 |
| B4a | NPC 대화 퀘스트의 로그 표시 | 화면+DB | **실패(결함 3)** | 720385·720386(대화 목표)이 `QqStart` 직후 로그에 "(완료)"로 보이고 클라이언트가 자동으로 `QqReward`를 보내 "보상을 받지 못했습니다…" 팝업(`s9-q2-questlog3.png`). 이때 DB 목표 횟수는 0, 서버 `QqReward` 는 거부. 레이스형(12051·720005)은 정상 "0/1". 재로그인 뒤에도 같은 표시 |
| B5 | 재로그인 뒤 진행 상태 | 실기 + 화면 | 통과 | 퀘스트 3건(12051, 720005, 720386) 진행 중 재로그인: `PcUpdateQuestList` 수신, 로그 창에 3건 그대로, 12051 "레이스 승리 - 0/1"(`s9-q3-relogin-questlog.png`), DB 상태 유지 |
| B6 | 레벨업·캐시 | 실기 | 통과 | 720385 보상으로 12690 레벨 6→7, `PrGetCashBalance` 수신, GS `cash: character 12690 reached level …` 줄 |
| C1 | 미션 NPC 대화(MqTalkNpc→MrTalkNpc) | 패킷 주입 | 통과(부분) | 미션 NPC 6000(키 `0x92560c9610001`)에 `MqTalkNpc{+24 u64 키, +32 u32 0}` → `MrTalkNpc`(미션 17, 결과 1) 수신. 아래 C2~C5 는 하지 못함 |
| C2 | 클라이언트 자체 흐름(MqTalkNpc→MrMakeMission→MqAccept→MrAccept→MrStart→McUpdate→McFailed) | 실기(우연) | 부분 통과 | d1 세션에서 12579 클라이언트가 스스로 미션 14·12·5·56 에 대해 `MqTalkNpc`→`MrTalkNpc`→`MqMakeMission`→`MrMakeMission`→`MqAccept` 를 보냈고(수락 0 세 번, 56 은 수락) 56 은 `MrAccept`·`McUpdate`·`MqStart`·`MrStart`·`McUpdate` 까지 가서 `McFailed`(`native-stage9-d1\client-a.ndjson` 40~103초). GS `quest: DestinationItem 627200002 written with the 627 trailing u16`(12:15:53). 이 흐름을 일으킨 원인은 확인 못 함(내 명령 아님) |
| C3 | 수동 주입 `MqMakeMission`/`MqAccept` | 패킷 주입 | **미검증** | 내가 추측한 필드(미션 ID +20, 키 +24, +48; 수락 u8 +24, 키 +32, f32 +40)로 보냈지만 응답 없음(`native-stage9-m2\cmd04.out`). 필드 배치를 모르는 하니스 쪽 문제일 수 있어 서버 결함으로 단정하지 않음 |
| C4 | 목적지 표식 화면(DestinationItem)·도착 판정·McObjectiveSuccess·MrSuccess·보상 | – | **미검증** | 목적지 표식 화면 캡처 못 찍음. 도착 판정을 일으킬 위치 이동 경로를 못 만듦 |
| C5 | 아이템 먹기 미션 6200~6202 | 실기+정적 | **실패(결함 1)** | 종류 30 행이 있으면 기동 크래시. 스폿 표시·McEvent type 4 는 못 봄 |
| C6 | 미션 완료형 퀘스트 목표 | – | 미검증 | 미션 완료 경로를 못 만듦 |
| D1 | 거래 비밀번호 자기 ID(생성·확인·변경·점검·확인·해제) | 패킷 주입 | 통과 | 12579 연결, +20 = 12579: `PcDealPwdCreate` → `PcDealPwdMsg`+DB 행 생성, `PqDealPwdVerifytoChange` → `PrDealPwdVerifytoChange`, `PcDealPwdChange` → `PcDealPwdMsg`+DB 값 변경, `PqChkDealPwdforSetting` → `PrChkDealPwdforSetting`, `PrDealPwdVerify` → `PcDealPwdMsg`, `PqDealPwdRelease`(Mode 0) → `PrDealPwdRelease`+LockState 3. 자기 ID 요청에 `security: … dropped` 없음(`native-stage9-d2\cmd02.out`, GS 로그) |
| D1a | 클라이언트 UI 경로 | 화면 | 부분 | 메뉴 → "2차 비밀번호" 창이 열리고 해제 때 클라이언트가 "2차비밀번호가 해제되었습니다." 메시지를 표시(`s9-d2-pwd-dialog.png`). UI 에서 직접 입력해 생성·변경한 것은 못 함 |
| D2 | 남의 ID 비밀번호 요청 6종 | 패킷 주입 | 통과 | 12579 연결로 +20 = 12585: 생성·변경·점검·확인(VerifytoChange·Verify)·해제 모두 응답 없음, `RC_CharacterPassword` 에 12585 행 없음, 로그 `security: PcDealPwdCreate #1 dropped … request id = 0x00003129` 등 6줄(13:09:50~13:10:05). 8차 결함 후보 1 해결 |
| D3 | 경매: 자기 경매 취소 | 패킷 주입 + DB | 통과 | 판매자 연결 `PqCancelAuctionEntry{+20 자기 ID, +24 listing 64}` → 경매 상태 1→3, 환급 우편(RC627_Mail 70) 생성 |
| D4 | 남의 판매자 ID 취소·남의 구매자 ID 구매 | 패킷 주입 + DB | 통과 | 구매자 연결로 `PqCancelAuctionEntry{+20 = 판매자}` → 상태 1 유지; `PqBuyAuctionEntry{+32 = 판매자 ID}` → `PrBuyAuctionEntry` 없음, 잔액 [1700, 30000] 불변. 로그 `security: PqBuyAuctionEntry #1 dropped`, `PqCancelAuctionEntry #1 dropped`(13:05:19, 13:05:22). 정상 구매(A7)는 result 0 |
| D5 | 스킬 707·708 부적 없이 | 패킷 주입 | 통과 | 12585(부적 없음) → `PrUseSkill` result 3(707, 708 모두), 8차는 1이었음 |
| D6 | 스킬 707·708 부적 5개 + serial 목록 | 패킷 주입 + DB | 통과 | 12579(14017 ×16 로그인 전 삽입): 707 → `PcRemoveInvenItem`×5, `PcUpdateSkillExecuting`(스킬 707), `PcUpdateSkillUsing`, `PrUseSkill` result 0, 부적 16→11; 708 → 0, 11→6; GS 로그 `skill use: #1 skill 707 takes the branch of 702`, `#2 skill 708 takes the branch of 703`(13:08:36, 13:08:38). 강제 로그아웃 없음. 화면에서 투명/공중 회전 연출 확인은 못 함 |
| D7 | `PqUnuseSkill{707}` | 패킷 주입 | 통과 | `PrUnuseSkill` result 3, GS 생존(580 은 `int 3`) |
| D8 | 702 회귀 | 패킷 주입 | 통과 | 702 + 부적 5개 → result 0, 부적 6→1. 703·705 는 시험 안 함 |
| E1 | 금칙어: 필드 채팅 | 실기 | 통과 | 서수 3 "섹스": 받는 쪽 `chat_native_read` = 원문 "선릉 필드 필터 시험 섹스 끝 627", `chat_display_handler`·`chat_formatted_line_any` = "선릉 필드 필터 시험 삐삐~ 끝 627"(`native-stage9-chat\client-b.ndjson`). 화면 캡처는 안 찍음 |
| E2 | 금칙어: 귓속말 | 실기 | 통과 | 받는 쪽 read·display·formatted line 모두 "귓속말 필터 시험 ** 끝 627"(ChatAgent 가 `*` 치환 전달). 8차 "미도달"은 하니스(정확히 같은 글만 기록) 탓으로 확정 |
| F1 | RUN | 화면 | 미실시 | 뉴스 창에 "오전 00:00~00:15" 일정만 있음(`s9-m2-3.png`), 지시대로 미실시 |
| F2 | 보상 선택 꺼진 방, 룬 제거, 매치 참가, 유형 10 인벤토리 UI, UI 경로 거래 해시 | – | 미실시 | 시간 부족 |
| G | 로그 전수 점검 | 실기 | 아래 표 | |

## 결함

### 결함 1 — 종류 30 미션 목표가 있으면 GS 기동 크래시 (치명, 재현 2/2)
- 재현: `GameDefinition.dbo.MissionOJTList` 에 `taskId = 30` 3행(MissionID 6200, 6201, 6202; 있는 그대로 둔 상태)로 `rc627server.exe` 기동.
- 기대: GS 준비(약 9초), 실제: `rc627gs ready: 140 patches applied`(12:08:36.090) 뒤 12:08:47 `[종료] GameServer … 비정상 종료 0x80000003`, 서버 7종 전부 정지(종료 코드 4). 두 번째 12:10:38 도 같음.
- 원인(정적 확인 + DB 확인): 덤프 예외 주소 `0x668B7D` = `sub_6684A0`(미션 목표 객체 생성 `switch(*a2)`, 종류 1~16·18~22·25~28 만 있음, 그 밖은 `__debugbreak`)의 default 분기. 호출자는 `0x668220`(미션 객체 초기화)이고 그 호출자가 MqTalkNpc 처리기 `0x6E2900`·`0x6DFF40` 이다 — 즉 NPC 가 들고 있는 미션을 기동 때 만드는 경로. DLL 소스를 읽어 보니 종류 30 은 목표 팩터리 `0x687000`(`0x6870AA`)과 기반 초기화 `0x68BA80` 에만 패치가 있고 `0x6684A0` 은 없다(`native627\src\gs\hook_table_eatitem.h`; grep `6684A0` 0건). DB 의 `MissionOJTList` 종류 값은 {1, 6, 14, 30} 뿐이고 30 은 이 3행이 전부. 종류 30 행이 없던 8차·0.10.0 때는 기동했다.
- 우회(내가 한 것): 3행을 `native-stage9-live-1\kind30-backup.json` 에 저장하고 지운 뒤 기동 → 정상. 끝에서 3행을 되돌렸다(`MissionOJTList` 종류 30 = 3행, 설치기 원본 값). **지금 DB 는 이 결함을 다시 일으키는 상태다.**
- 수정 방향(추론, 구현 안 함): `0x6684A0` 의 default 에 종류 30 분기(MiObjectiveDeal 로 만들고 종류를 30 으로 되돌리는 `0x68BA80` 방식과 같게) 추가하거나, DB 에서 종류 30 행을 빼기.

### 결함 2 — `PqTalkDealClient` 한 번으로 GS 크래시 (치명, 재현 1/1)
- 재현: 로그인 상태에서 `PqTalkDealClient{+20 = 14245}`(`GetDealShopList` 의 아무 상점 ID) 송신. 12:53:20, 이어 12:53:22 에 `GameServer_20261125_125322.dmp`, 런처 종료.
- 원인: 덤프 예외 `0x6DEB33` = `sub_6DEAD0`(딜러의 딜 퀘스트 ID 목록을 돌며 `sub_6A03B0(퀘스트 ID)`로 퀘스트 정의 조회, 널이면 `__debugbreak`). `DealQuestList`(143행, 상점 72곳)의 `QuestID` 가 `RC_GetQuestList`(열 `Int1`) 에 전혀 없다: `select … from DealQuestList d left join RC_GetQuestList q on q.Int1=d.QuestID` → 143/143 누락, 예: 상점 14245 → 4015·4021(퀘스트 정의 4000번대는 4030~4905 만 있음).
- 영향: 딜러에게 말을 거는 모든 클라이언트가 서버를 죽일 수 있음. 딜러 방문형 퀘스트 목표(생성 퀘스트의 약 8%)도 이 경로라 완료 불가. 8차에도 정의에 4015 등이 없었으므로 새 퇴행이 아니라 이번에 처음 밟았다(`추론`).

### 결함 3 — NPC 대화 목표 퀘스트가 수락 직후 클라이언트에 "(완료)" (재현 3/3)
- 재현: `QqStart{720385}`(또는 720386, 목표 "[NPC]에게 말을 거세요") 뒤 메뉴 → 퀘스트 로그. 서버 DB `RC627_QuestObjectiveLog` 횟수 0, `QqReward` 는 거부(`QrReward` 실패 코드), 그런데 로그 창 항목 앞에 "(완료)", 클라이언트가 보상 요청을 스스로 보내 "보상을 받지 못했습니다. 퀘스트 정보창에서 다시 '보상받기'를 누르세요." 팝업. 레이스형 퀘스트는 정상("레이스 승리 - 0/1").
- 원인: 미확정. 서버가 클라이언트에 보내는 `QuestInfo`(627 형식)의 목표 항목이 대화 유형에서만 클라이언트의 완료 판정을 통과하는 값일 가능성(`추론`; QuestInfo 바이트 덤프는 못 함).
- 영향: 사용자가 수락하자마자 보상 팝업이 뜸. 실제 보상은 NPC 와 대화해야 받음(B2a 통과).

### 결함 후보 4 — 첫 세션에서 클라이언트가 `PqSetGiftState{선물, 2}` 를 8번 보내 DB 오류
- 12:17:04~12:17:06 `db_0002.log` 에 `DB Execute failed: -2147217900 … SetGiftState … Native Error 50673 "The requested native gift state is invalid."` 8건(선물 122, 121, 119, 76, 76, 75, 74, 72 = 12585 의 상태 3 선물). 프로시저는 상태 0·1·3 만 받음. 이 세션 하나에서만 나왔고(이후 같은 선물이 있는 로그인 5회에는 없음) 트리거는 모름(d1 세션 b 클라이언트가 자동으로 거절 응답을 보낸 것으로 `추론`). 선물 거절을 정상 UI 에서 보내면 항상 실패할 수 있다는 점을 확인하지 못했다.

### 결함 후보 5 — 첫 레이스에서 b 가 `PqHackSuspect type 3` 로 강제 종료
- d1 세션 12:17:09 부근 b(12585) 클라이언트가 레이스 체크포인트 6개만 응답하고 `PcRaceHackSuspect` 수신 → 클라이언트가 `PqHackSuspect` 송신 → GS `forced log-out 8920`(12:17:13). 같은 서버로 q4 세션 레이스에서는 둘 다 완주(해킹 의심 0). 하니스(포커스 스푸핑, 같은 시각 `PqSetGiftState` 오류 8건과 동시)와의 상호작용으로 `추론`, 재현 안 됨.

## 로그 전수 점검 (12:08~13:24, `verify-20261125\logsince.py`)

| 시각 | 로그 | 줄 | 원인 |
| --- | --- | --- | --- |
| 12:08:47, 12:10:38 | 런처 `rc627_launcher.log`, 덤프 2개 | GameServer `비정상 종료 0x80000003` | 결함 1 |
| 12:53:22 | 런처·덤프 `_125322.dmp` | GameServer `비정상 종료 0x80000003` | 결함 2 |
| 12:17:04~06 | `db_0002.log` | `DB Execute failed -2147217900`(`SetGiftState` 8건) | 결함 후보 4 |
| 12:17:13 | `rc627_gs.log`, `user_0001.log`, `workmanager_0001.log` | `hack suspect: type 3 … forced log-out 8920`, `[ForcedLogOut …8920]`, `Client Hacking Suspect` | 결함 후보 5 |
| 13:05:19, 13:05:22 | `rc627_gs.log` | `security: PqBuyAuctionEntry/PqCancelAuctionEntry #1 dropped` | 내 시험(남의 ID). 기대된 동작 |
| 13:09:50~13:10:05 | `rc627_gs.log` | `security: PcDealPwdCreate/Change, PqChkDealPwdforSetting, PqDealPwdVerifytoChange, PrDealPwdVerify, PqDealPwdRelease #1 dropped` | 내 시험(남의 ID). 기대된 동작. 자기 ID 요청에는 없음 |
| 13:08:36, 13:08:38 | `rc627_gs.log` | `skill use: … skill 707 takes the branch of 702`, 708 도 | 기대된 동작 |
| (여러) | `user_0001.log` | `[AbnormalClose …WiTcpCommunicator.cpp(277)]` | 시험 클라이언트를 닫을 때 정상 종료 흔적(같은 줄이 8차에도 있었는지는 확인 안 함) |
| (전 구간) | 에이전트 5종·CenterServer | `[Error]` 헤더 줄 | 표 머리글. 실제 오류 줄 0 |
| (전 구간) | `length mismatch`, `decode packet … failed`, `Unhandled`, `REFUSED`, `expect FAIL`, `0xC0000409` | – | 0건 |
| 13:02 | `rc627_gs.log` | 수동 `MqMakeMission`/`MqAccept` 주입에 대한 `mission:` 줄 없음 | C3 미검증 |

## 시험 방법·명령 (Git Bash, `. verify-20261125\env3.sh`, WORK 기준)
```
rc627server.exe --check ; rc627server.exe (nohup) ; rc627server.exe --status ; rc627server.exe --stop
python verify-20261125\setpipe.py "LOCALDB#8E7241D6"                 (sql-pipe.txt 가 낡아 갱신; 원본은 verify-20261125\sql-pipe.txt.before-s9)
python verify-20261125\s9xeparse.py native-stage9-live-1\xe.xml      (XE 세션은 만들고 DROP 함)
python verify-20261125\s9dmp.py <dmp>                                (예외 주소·레지스터)
python verify-20261125\s9kind30.py remove|restore|show <json>        (종류 30 행 임시 제거·복원)
python verify-20261125\d6.py native-stage9-live-1 native-stage9-d1 --race-scn      (a=12579, b=12585: 필드·레이스·캡슐)
D5_A=nativetest2 python verify-20261125\d9.py native-stage9-live-1 native-stage9-q2 --one --race-scn --dump   (a=12690; d9 = d7 + PcAddNpc·QrTalkNpc 덤프)
python verify-20261125\s9npcs.py native-stage9-q2\client-a.ndjson     (NPC 키·ID·좌표 해독)
python verify-20261125\s9chat.py native-stage9-live-1 native-stage9-chat 3         (금칙어 서수 3; 하니스 기준 완화)
AUC=12,10000,300,1200 python verify-20261125\nrun.py verify-20261124\auction-live.py native-stage9-live-1 native-stage9-auc
AUC=... python verify-20261125\nrun.py verify-20261125\s9-auction-cancel.py native-stage9-live-1 native-stage9-auc2     (소유 검사)
python verify-20261125\trade3.py native-stage9-live-1 native-stage9-trade
python verify-20261125\s9stage.py add 16 native-stage9-live-1\charm-items.json
python verify-20261125\s9restore.py                                   (시험 뒤 DB 복원)
```
새 파일(`verify-20261125\`): `s9dmp.py`, `s9xeparse.py`, `s9npcs.py`, `s9ctx.py`, `s9kind30.py`, `s9chat.py`, `s9stage.py`, `s9restore.py`, `s9-auction-cancel.py`, `s9-auction-tpl.js`, `d9.py`. 시험 폴더: `native-stage9-live-1`(`pretest-db.txt`, 런처 출력, `kind30-backup.json`, `charm-items.json`, `xe.xml`), `-d1`, `-d2`, `-q1`~`-q5`, `-m1`, `-m2`, `-chat`, `-auc`, `-auc2`, `-trade`.

## 화면 캡처 (`verify-20261125\shots\`)
`s9-field-a.png`, `s9-field-b.png`(NPC "위기의 써니" 머리 위 "퀘스트를 받으세요", 이동 확인 창), `s9-q1-field.png`, `s9-q2-talk-2000.png`(NPC 대화창 퀘스트 목록), `s9-q2-menu.png`(보상 메시지), `s9-q2-menu3.png`(메뉴), `s9-q2-questlog.png`·`-questlog2.png`·`-questlog3.png`(퀘스트 정보 창), `s9-q3-relogin-questlog.png`, `s9-q5-npc52.png`, `s9-d2-pwd-dialog.png`, `s9-bonus-capsule-dialog.png`, `s9-race1-result-*.png`, `s9q4-race1-result-*.png`, `s9-m2-3.png`(뉴스 창/RUN 일정).

## 시험 전 값과 복원 (`native-stage9-live-1\pretest-db.txt`)
전부 시험 뒤 같은 값으로 **되돌렸다**(`s9restore.py`, 서버 정지 후, SELECT 로 확인):
- 12579: 레벨 1 / 경험치 0 / 소지금 0 / RP 2968·4452 / 마일리지 24661 / 시작 위치 (4100, 32895, -5.375842, 5.868203, 21.387844); 차량 34079 = 34 / 3418 / 24661.
- 12585: 1 / 0 / 0 / 1664·2704 / 1471 / (4097, 32640, 4.623230, -3.377286, 21.367960); 차량 34085 = 33 / 3328 / 1471.
- 12690: 6 / 636 / 0 / 212·212 / 0 / (4097, 32640, 4.058765, -3.716728, 21.372646); 차량 36420 = 4 / 424 / 0.
- `RAY_CashBalance`: 42576 = 900, 42596 = 2000 으로 되돌림, 시험 중 새로 생긴 42577 행 삭제.
- 12669·12687 은 건드리지 않았다.

## 남긴 행·파일
- **DB 데이터**: `GameDefinition.dbo.MissionOJTList` 종류 30 행 3개는 원래 상태로 복원(결함 1 을 다시 일으킴). 내가 만든 행은 삭제: `RC627_QuestLog`/`RC627_QuestObjectiveLog`(QuestLogIDX 87~93), 부적 14017 ×16(15개는 스킬로 소모, 1개 삭제), 12690 인벤토리 껌 3490 ×2, `RC_CharacterPassword`(12579), `RC627_Mail` 70.
- **남은 것(복원 안 함)**: `RAY_CashLog` 26 → 34행(레벨업 보너스·구매 로그), `RC627_TradeDone` 10 → 12행, 거래·경매로 아이템 6724 가 12585 로 이동한 채(8차와 같음), `RC627_Mail` 66(8차 경매 수익 메일, 내 것 아님), 퀘스트 `RC627_QuestLog` 34(12001, 시험 전부터 있던 것), 경매 시험이 지운 후 남은 것 없음.
- `RC_CharacterInfo` 의 12579 시작 위치는 레이스·로그인 때 서버가 계속 덮어쓰므로 지금 값은 내가 되돌린 값이다(로그인하면 다시 바뀜).
- XE 세션 `s8trace` 는 만들고 DROP 했다(존재 안 함).
- `sql-pipe.txt` 를 현재 LocalDB 인스턴스 파이프(`LOCALDB#8E7241D6`)로 바꿨다(원본 `verify-20261125\sql-pipe.txt.before-s9`; 이 파일은 시험 하니스용).
- `native627\dist\launcher\rc627server.ini` 의 `on_exit` 는 `stop`(이미 그랬음, 바꾸지 않음).
- 서버 폴더에 `.dmp` 3개(약 117MB씩: `GameServer_20261125_120847.dmp`, `_121038.dmp`, `_125322.dmp`) — 크래시 증거라 지우지 않았다.
- IDA: `%LOCALAPPDATA%\ray-re\par` 에 만든 읽기 전용 복사본 `gs-v9`, `cl-v9`(닫고 지우려 했으나 id0/id1/nam 파일 잠김으로 일부 남았을 수 있음).
- `native627\src\`, 서버 EXE·DLL·설정, SQL·설치 스크립트는 수정하지 않았다.

## 정리 상태
`rc627server.exe --stop` → "런처가 종료됐습니다", `--status` 전부 미기동, tasklist 에 Server/Agent/Raycity 클라이언트 없음. 내 파이썬 하니스 종료. 이전부터 있던 frida `bridge-service.py`(PID 3108, 21800)와 LocalDB `sqlservr` 는 건드리지 않았다. 서버 프로세스 Frida 주입 0.

## 못 한 것 (사유)
- C2~C4, C6(미션 수락·목적지 표식·도착·성공·보상, 미션 완료형 퀘스트): 수동 주입 필드 배치를 모르고 도착 판정을 만들 이동 경로가 하니스에 없음. 클라이언트가 스스로 보낸 미션 흐름은 부분적으로 관찰(C2).
- C5: 결함 1 로 불가.
- B2c 딜러 방문형: 결함 2 로 불가.
- F2 전부, 703·705 스킬 회귀, 거래 비밀번호 클라이언트 UI 에서 직접 입력, NPC 52 대화창 화면, 소유 검사 인덱스형 처리기 5종은 시간 부족 또는 지시 범위 밖.
