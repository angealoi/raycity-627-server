# native627 8차 실기 검증 (2026-11-25 08:26-08:35): 정의 데이터 2차 설치 직후 기동

판정: **기동 실패 — GameServer 가 기동 중 매번(4/4) 크래시(0xE06D7363, `std::bad_alloc`). 로그인·필드 이하 A~E 전부 미실시.** 원인은 정의 동기화 2차가 새로 쓴 `GameDefinition.dbo.GetRoadFightRivalNPC` 의 결과 열 `Nvarchar5` 가 `nvarchar(max)`(`RC627_RoadFightRivalText.Dialog` 가 `nvarchar(max)`)라서 GS 의 행 버퍼 할당이 터지는 것. (실기 확인 + 정적 확인 + DB 확인으로 좁힘. 수정·되돌리기는 하지 않았다.)

표기: 실기 = 런처로 서버 기동해서 직접 본 것. 정적 = 덤프/의사코드. DB = 쿼리.

## 판정표

| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| A0 | 배치 확인: 서버 폴더의 DLL = `pinned-0.9.0` | 실기(해시) | 통과 | SHA256 앞 12자리 일치: gs 3A065276BD2F, aa 20E0AC016025, ra 59AD2B7954D8, ta 2C80CEC17277, ma 65CC1D7FB12D, ca 0B8397DFEA7C (서버 폴더·pinned 동일). 서버 폴더에 `rc627.ini` 없음 |
| A1 | 런처 `--check` | 실기 | 통과 | 오류 0, 경고 0, 종료 0(필수 프로시저 10개·로그인 자격 저장소·내장 중계 모두 [확인]). `rc627server.ini` 의 `on_exit` 는 시작 때 `restart` 였고 `stop` 으로 바꿨다(아래 남긴 변경) |
| A2 | 7종 기동 | 실기 | **실패** | 4회 기동 모두 GameServer 만 죽음: `native-stage8-live-1\launcher-boot1-crash.log`(= `native627\dist\launcher\log\rc627_launcher.log` 08:27:13~18)에 `[종료] GameServer (PID 26616): 크래시 0xE06D7363`, `기동에 실패해 정지합니다(코드 3)`. 같은 시도 08:28:10, 08:30:46, 08:31:18(PID 21984). 5~6초 뒤 죽음(정상 기동은 GS 준비가 약 6.4초) |
| A2a | 모듈별 `ready: N patches applied` | 실기 | 통과(7차와 동일 수치) | gs `ready: 119 patches applied`(예상 119, `server\GameServer\log\rc627_gs.log` 08:27:13.469, 08:28:05, 08:30:42, 08:31:13.730), aa 16, ra 26, ta 14, ma 11, ca 10 (`server\Agent\*\log\rc627_*.log` 08:31:13). CenterServer·에이전트 5종은 `준비됨`(런처 상태표 08:27:18.766). 패치 실패 0 |
| A2b | 새 `.dmp` 0 | 실기 | **실패** | `server\GameServer\` 에 4개 늘었다(8→12): `GameServer_20261125_082718.dmp`, `_082810`, `_083046`, `_083118`(각 약 98MB). 에이전트·CenterServer 는 0 |
| A2c | GS 기동 중 정의 적재 오류·`db_*.log` 실행 실패 | 실기 | 실패(원인은 아래) | `db_0002.log` 에 `Execute failed` 줄은 없다. GS 가 로그를 남기지 못하고 예외로 죽음. `rc627_gs.log` 마지막 줄은 `item_level_ranges … applied (26 of 26)`(08:27:14.570), 이후 정상 기동이면 나오는 `stock cache: StockCarDef written …`(7차 08:23:09.497)와 `init ring`(08:23:09.671)이 없다 |
| A3 | 로그인 2계정, 필드 5분, 채팅(금칙어), 귓속말, 교통, 레이스, 경매, 거래, 캡슐 창 | – | **미실시** | GS 가 안 떠서 클라이언트를 띄우지 않았다 |
| B | 스킬 사용·목록·스킬 창·707/708·`GetCarSkill` KR화 뒤 701~706 | – | **미실시** | 동일 |
| C | 0.9.0 신규 6개 지점(무권한 처리기·거래 비밀번호·창고·빙고 상한·재수신·DestinationItem) | – | **미실시** | 동일 |
| D | 7차 미실시 잔여(선물 수령, 미션, NPC 퀘스트, 보상 선택, 룬, 매치, AA 칸 42-47, 유형 10) | – | **미실시** | 동일 |
| E | 로그 전수 점검 | 실기(부분) | 아래 표 | 서버가 안 떠 로그인 이후 로그는 없다 |

## 실패 원인 (A2): `GetRoadFightRivalNPC` 의 nvarchar(max) 열

1. **실기 확인 — 죽기 직전 GS 가 부른 프로시저.** 확장 이벤트(XE) 세션 `s8trace`(`rpc_completed`, `sql_batch_completed`; 시험 뒤 DROP 함)를 켜고 한 번 더 기동했다(`native-stage8-live-1\xe.xml`, 타임스탬프는 UTC=KST-9). GS 접속(client_pid 21984, 08:31:13 기동)의 마지막 호출이 `exec sp_prepexecrpc @p1 output,N'dbo.GetRoadFightRivalNPC'` (23:31:18.381, `GameDefinition`)이고, 그 앞의 프로시저들(`GetQuestMissionReward`, `GetChainQuestList`, `GetQuestOJTList`, `GetQuestRewardList`, `GetRoadFight`, `GetRoadFightMission`, `GetRoadFightArea`)은 모두 `sp_unprepare` 로 끝났는데 이것만 `sp_unprepare` 가 없다 = 이 결과셋을 읽다가 프로세스가 죽었다. GS 가 이 프로시저를 부르는 코드는 `0x6A21D0`(`DbSpGetRoadFightRivalNPC` 생성자, 이름 문자열 `0x8FC7CC`).
2. **정적 확인 — 덤프.** `GameServer_20261125_082810.dmp` 예외 레코드: code 0xE06D7363, 메인 스레드(tid 9120), 예외 객체 문자열 `bad allocation`(MSVC `std::bad_alloc`). 스택 안쪽 프레임 반환 주소 `0x770593` 은 `sub_770140`(OLE DB 행 집합 초기화: `DB GetColumnInfo`/`CreateAccessor` 오류 문구가 있는 함수) 안, `0x770596` 의 `operator new(v8[10])` 바로 뒤이다. `v8[10]` 은 열마다 `0x770452~0x7704F9` 가 더한 바이트 수(`DBTYPE_WSTR`(130)이면 `2*ColumnSize+2`)의 합이다. 즉 열 하나의 ColumnSize 가 비정상적으로 크면 합이 `new` 한도를 넘어 `bad_alloc`. (그 위쪽 프레임들 `0x7230E0` 등은 죽은 스택의 잔재라 의미 없다.)
3. **DB 확인 — 새 프로시저의 결과 열.** 설치 전(`pre-install-kr-definition-sync-2\RC627H231127\20261125-082517\proc-GetRoadFightRivalNPC.sql`): `SELECT * from RoadFightRivalNPC`(`Nvarchar5` = `nvarchar(100)`). 설치 후(`…\20261125-082525`, 현재 DB 본문과 동일): `COALESCE(T.Dialog, R.Nvarchar5) AS Nvarchar5` 이고 `RC627_RoadFightRivalText.Dialog` 가 `nvarchar(max)`. `sys.dm_exec_describe_first_result_set_for_object` 결과: `Nvarchar5  ntext  max_length -1`. 7개 DB 의 프로시저 507개 전수 조사에서 MAX/LOB 결과 열을 가진 프로시저는 **이것 하나뿐**이다(`GameDefinition` 99개, `GameDB00` 260, `GlobalAccount` 140, `GameEvent` 45, `GameStat` 12, `GameCoupon` 1; 설명 실패 0). 2차 설치(08:25:26)가 바꾼 프로시저는 `GetBlockKeywordList`(`nvarchar(255)` 한 열, 이상 없음)와 `GetRoadFightRivalNPC` 둘뿐이다.
4. **결정성 4/4**: 같은 정의로 4번 기동해 4번 같은 크래시. 7차(08:23, 설치 전)에는 정상 기동. 간헐 `0xC0000409` 가 아니라 종료 코드도 다르다(`0xE06D7363`).

수정 방향(추론, 구현은 하지 않음): GS 는 `Nvarchar5` 를 `DbNvarcharCol`(`std::wstring`, 생성자 `0x6A2250`)로 받으므로 열 길이가 문제가 아니라 **선언 폭이 MAX 인 것**이 문제다. `RC627_RoadFightRivalText.Dialog` 의 최대 길이는 293자(최소 199, 4행). 프로시저에서 `CAST(COALESCE(T.Dialog, R.Nvarchar5) AS nvarchar(300~400))` 처럼 유한한 폭으로 돌려주면 될 것으로 본다(미시험). 이 수정 뒤에도 GS 가 이후 적재 단계에서 더 막힐 수 있다(이 프로시저 뒤에 GS 가 부르는 정의 프로시저는 이번에 못 봤다). 다른 정의 변경(스킬 14개·100개, 구역 219, 세트, 금칙어 643, `GetCarSkill` KR화, 퀘스트 NPC 96개, 길드 레벨표, 로드파이트)이 GS 기동을 깬다는 증거는 없다: 죽기 전까지 GS 는 `GameDefinition` 의 퀘스트·로드파이트 프로시저들을 정상 완료했다.

## E. 로그 점검 표 (이번 실기 전체, 08:26~08:35)

| 시각 | 로그 | 줄 | 원인 추정 |
| --- | --- | --- | --- |
| 08:27:18.766 | 런처 | `[종료] GameServer (PID 26616): 크래시 0xE06D7363` | 위 A2 원인. 정상 흐름이 아니라 결함(회귀) |
| 08:28:10, 08:30:46, 08:31:18 | 런처 `rc627_launcher.log` | 같은 크래시 | 같은 원인 |
| 08:27:18~08:31:18 | `server\GameServer\*.dmp` 4개 | 새 덤프 | 같은 원인 |
| (전 구간) | GS `rc627_gs.log` | `REFUSED` / `dropped` / `error` | 0 (이 구간 기동 로그에 없음) |
| (전 구간) | GS/에이전트 `ForcedLogOut`, `decode packet … failed`, `length mismatch`, `DB Execute failed`, `Unhandled` | – | 클라이언트를 띄우지 않아 해당 없음. 에이전트는 기동만 했고 이 줄들 없음 |

## 실행 명령 (Git Bash, `. verify-20261125\env3.sh`)
```
rc627server.exe --check                                  (오류 0, 경고 0)
rc627server.exe   (nohup, 4회; 출력 native-stage8-live-1\launcher.out, launcher2.out, launcher3.out)
rc627server.exe --status                                 (전부 "미기동": 런처가 GS 크래시로 스스로 종료)
python qq.py GameDB00 "select …"                         (시험 전 값 기록, 아래)
python xe.py create|read|drop                            (XE 세션 s8trace; 스크래치패드 스크립트, 프로시저·데이터 변경 없음)
python maxcols2.py                                       (7개 DB 프로시저 결과 열 MAX/LOB 전수 점검)
python dmp.py <dmp> 9120                                 (미니덤프 예외·스택 해석)
```
IDA(`ray-re\par\gs-o\GameServer.exe.i64`, idasql 세션 sql-12, 읽기 전용): `sub_770140`, `sub_6A21D0`, `sub_6A2250` 디컴파일.

## 시험 전 값 (복원 필요 없음: 이번에 아무것도 바꾸지 않았다)
`native-stage8-live-1\pretest-db.txt` 에 기록. 12579(계정 42576) 레벨 1/경험치 0/소지금 0/현재 RP 2968/누적 RP 4452/마일리지 24661, 차량 34079 = 레벨 34/경험치 3418. 12585(42577) 1/0/0/RP 1664/2704/마일리지 1471, 차량 34085 = 레벨 33/경험치 3328. 12669 1/0/0/RP 0. 12690(42596 nativetest2) 레벨 6/경험치 636, 차량 36420 = 레벨 4/경험치 424. `RAY_CashBalance` 42576 = 900(LastDailyKey 20261125), 42596 = 2000. `RAY_CashLog` 26행.

## 남긴 변경·행
- DB 데이터·프로시저 변경 없음. XE 세션 `s8trace` 는 만들고 `DROP` 했다(서버 수준 임시 객체, 지금 없음).
- 파일: `native627\dist\launcher\rc627server.ini` 의 `on_exit` 를 `restart` → `stop` 으로 바꿨다(7차가 `restart` 로 남겼음; 이번 시험용). `native627\dist\launcher\log\` 에 기동 로그 추가. `server\GameServer\GameServer_20261125_082718/082810/083046/083118.dmp` 4개(약 98MB씩, 크래시 증거라 지우지 않았다). `server\*\log\` 에 기동 로그 추가.
- 시험 폴더: `native-stage8-live-1\`(`pretest-db.txt`, `launcher-boot1-crash.log`, `launcher*.out`, `xe.xml`), 스크래치 스크립트는 세션 스크래치패드(`dmp.py`, `xe.py`, `maxcols2.py`).
- `native627\src\`, 서버 EXE·DLL·설정, SQL·설치 스크립트 수정 없음. 화면 캡처 없음(클라이언트 미기동).

## 정리 상태
런처·서버 7종 모두 내려갔다(`--status` 전부 미기동, tasklist 에 Server/Agent 없음). 내가 띄운 클라이언트·frida·파이썬 없음. 이전부터 있던 frida `bridge-service.py`(PID 27288, 1172)와 LocalDB `sqlservr`(PID 30628)는 건드리지 않았다. 서버 `Frida` 주입 0.

## 다음 단계 (호출자 몫)
`GetRoadFightRivalNPC` 의 `Nvarchar5` 를 유한 폭 `nvarchar(N)`(N ≥ 293)으로 캐스트하도록 `sql-impl` 에 돌려주고, 설치 뒤 `rc627server.exe` 로 GS 가 뜨는지부터 다시 확인한다. 같은 일(MAX/LOB 결과 열 전수 점검 `maxcols2.py`)을 설치 스크립트의 검증 단계에 넣는 것을 권한다. 그 뒤 8차의 A→B→C→E→D 를 새로 돌린다.


---

# 재시험 (2026-11-25 08:40-09:22): `GetRoadFightRivalNPC` 열 5 = nvarchar(300) 설치 뒤

판정: **GS 가 기동을 끝까지 통과한다(7종 준비, 새 `.dmp` 0). 정의 데이터 2차 설치가 로그인·필드·레이스·경매·거래·캐시 구매·선물 수령·채팅·친구 목록·스킬 창을 깨지 않았다(실기, 서버 프로세스 Frida 0).** 결함 후보 3건: 거래 비밀번호 *생성*(PcDealPwdCreate)에 소유 검사가 없음, 707·708 `PqUseSkill` 이 부적 없이 result 1(추론), 금칙어 처리 위치가 불분명. D 의 퀘스트·미션·보상 선택·룬·매치·AA 칸 42–47·유형 10 UI 는 이번에도 미실시.

표기: 실기 = 627 클라이언트로 직접 봄(클라이언트 쪽 Frida 만). 화면 = D3D9 백버퍼 덤프(`verify-20261125\shots\s8-*.png`). 패킷 주입 = 클라이언트의 자기 패킷 생성·송신 함수에 필드를 넣어 보냄(UI 가 아님).

## 재시험 판정표

| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| R-A1 | 런처 `--check`, 7종 기동 | 실기 | **통과** | `--check` 오류 0·경고 0. 08:40:24 기동, `기동 완료` 08:40:30.953(약 6.5초), GameServer 준비 + 첫 패킷 확인(`native-stage8-live-1\launcher-run-ok.log`). 이전 실패 4회의 `0xE06D7363` 없음 |
| R-A2 | 모듈별 patches applied·실패 0·새 dmp 0 | 실기 | 통과 | `rc627gs ready: 119 patches applied`(08:40:24.858), aa 16, ca 10, ma 11, ra 26, ta 14. `expect FAIL`·`REFUSED` 0. `.dmp` 12 → 12(앞선 크래시 4개만, 재시험 중 증가 0) |
| R-A3 | GS 기동 중 정의 적재 오류·`db_*.log` 실행 실패 | 실기 | 통과 | `logsince.py` 전 구간(08:40~09:22): `Execute failed`·`Execution Failed` 0, `item_kind_dispatch … 0 of the 77 kinds … unhandled`. GS 는 `GetRoadFightRivalNPC` 뒤 단계까지 가서 30초마다 `GetEventList` 를 부른다(아래 R-X2) |
| R-A4 | 로그인 2계정 + 필드 | 실기+화면 | 통과 | `native-stage8-d1\cmd01.out`: 두 클라 `PrUserLogin`·`PrEnterField`·`PcAddNpc`·`PcAddLuckySpot`·`PcFriendList` 수신, detached false. 화면 `s8-field-a.png`(NPC 2명이 이름표와 함께 제자리, 흰 교통 차량, 미니맵 지역 표기 정상). ready 40.7초 |
| R-A5 | 필드 유지 | 실기 | 통과 | d4 세션: 로그인 뒤 약 10분(홀드 270초 포함) detached [false,false], 오류 이벤트 0(`native-stage8-d4\cmd02.out`) |
| R-A6 | 레이스 정상 완주 1회 + 레벨업 세션 유지 | 실기+화면+DB | 통과 | `native-stage8-d1\cmd02.out`: 둘 다 레벨 1→6(12579 경험치 636, 12585 624), `PrRaceGoalIn`·`PcRaceVictoryInfo`·`PcRaceChooseReward`·`PcUpdateMoney`·`PcUpdateCarExp` 수신, 해킹 의심 0, detached [false,false]. 화면 `s8-menu-a.png`(레벨 6, "Car Level Up!!/User Level Up!!", 경험치 +636/+424). 서버 `ForcedLogOut` 0 |
| R-A7 | 채팅(일반 문장)·귓속말 | 실기 | 통과 | `native-stage8-chat\multiplayer-verification.json`: 4/4 submitted·received·display true(필드 2, 귓속말 2), 예상 외 TCP 0 |
| R-A8 | 금칙어 필터(KR 금칙어 1개) | 실기 | **부분(처리 위치 미확정)** | `s8chat.py … 3`(`RC627_BlockKeyword` 유형 1 서수 3, 643개 중). 일반 문장은 통과. 금칙어 포함 필드 채팅: 받는 클라이언트의 `chat_native_read` 에 **원문이 그대로** 도착했으나 `chat_display_handler`·줄 표시는 없음(`native-stage8-chat2\client-b.ndjson`). 금칙어 포함 귓속말: 받는 쪽에 도달 안 함(`received false`). ChatAgent 가 필드 채팅 원문을 치환하지는 않았고 화면에는 안 보였다 → 클라이언트 표시 필터이거나 CA 가 귓속말만 거르는 것. 어느 쪽인지 미확정 |
| R-A9 | 교통 차량 | 화면 | 통과 | `s8-field-a.png`(흰 승용차), `s8-bonus-capsule-dialog.png`(파란 트럭) |
| R-A10 | 경매 | 실기 | 통과 | `native-stage8-auc\auction-live-result.json`: 등록 listing 62 result 0, 구매 result 0, 잔액 [1700,20000], 수익 메일 [12579,12585,8800], 도착 아이템 6724 |
| R-A11 | 거래 | 실기 | 통과 | `native-stage8-trade\trade-result.json`: 금액 1000/1000 → 970/1030, 아이템 6724 가 12585 로 이동, `PcTradeOpen`·`PcTradeInventoryChange`·`PcTradeMoney`, detached [false,false] |
| R-A12 | 캡슐 창 | 실기+화면 | 통과 | `s8-bonus-capsule-dialog.png`("유나의 보너스캡슐", 캡슐 점수 0), `capsuleOpen` state 1 |
| R-B1 | 스킬 목록 수신·스킬 창 | 실기+화면 | 통과 | 스킬 창(메뉴→스킬) 주행 탭 `s8-skill-window-a.png`, 차량 탭 `s8-skill-car-tab-a.png`, 레전드 탭 `s8-skill-legend-tab-a.png`(밝은 아이콘 6 + 흐린 2칸; 707·708 이 흐린 두 칸인지는 확인 못 함 = 추론). `PcUpdateCacheData` 10개 수신 |
| R-B2 | `PqUseSkill` 비부적 스킬(501) | 패킷 주입 | 통과 | `native-stage8-d3\cmd04.out`: 레이아웃은 `analysis-v2\10-server580\GameServer\handler-details\handlers-part3.md` 행 237(+20 캐릭터, +24 스킬 ID …). `PrUseSkill`(0x1f5, result 0) + `PcUpdateSkillExecuting` + `PcUpdateSkillUsing`, DB `SkillUsingInfo`(12579, 501, 지속 300) 행 생성, 화면 우하단에 버프 아이콘과 "4분" 표시. 서버 로그 오류 0 |
| R-B3 | 부적 스킬 705·706·707·708 (`GetCarSkill` KR화 뒤) | 패킷 주입 | 705·706 통과(정의 해석), 707·708 **의심** | 부적 아이템(14017) 없이 보냄: 705→`PrUseSkill` result 3(소모 아이템 부족), 706→3, **707→1, 708→1**. 705·706 의 3 은 스킬 정의 조회와 `LegendSkill.ItemID` 일치 검사를 지나 개수 검사에서 걸렸다는 뜻이고 ForcedLogOut 564/600 없음. 707·708 의 1("사용 불가")은 개수 검사까지 못 가고 나왔다(추론: 580 처리기 본 처리 분기가 `501–510·705, 701·706, 702–704` 뿐이라 "그 밖 → result 1" 이거나 707·708 부적 매개변수 조회 실패. 아이템을 가진 상태로 재시험해야 구별: GS 가 로그인 때 읽은 인벤토리라 DB 직접 삽입이 보이지 않아 못 함) |
| R-B4 | 701(차량 2001 전용)·702–704 | – | 미실시 | `GetCarSkill` 이 701→2001 만 남김. 시험 캐릭터 차는 803 이라 701 은 580 논리상 ForcedLogOut 584 가 맞아 의도적으로 보내지 않음. 702–704 는 부적 없이 결과 3 일 것이라 생략 |
| R-B5 | 부스터(Ctrl) 등 필드 스킬 | 실기 | 미확인 | 주행(↑)+부스터 키를 클라이언트 입력 큐에 넣었으나(`s8keys.py`, 바인딩 0x10004 동작 확인) 클라이언트가 `PqUseSkill` 을 보내지 않음(`tx` 는 `PcPlayCarMove` 뿐). 기본 스킬은 서버 요청이 아님으로 보임 |
| R-C1 | 거래 비밀번호 변경: 정상 사용에서 `dropped` 없음 + 반영 | 패킷 주입(C2S `PcDealPwdChange`: +20 캐릭터 ID, +24 새 값) | 통과 | `native-stage8-d3\cmd09.out`: 본인 변경 → `PcDealPwdMsg` 수신, `RC_CharacterPassword`(12579)가 새 값으로 바뀜. `security: PcDealPwdChange … dropped` 는 **비소유 ID(+20=12585) 요청에만** 2건(08:59:05, 08:59:58). 클라이언트 자체 UI 로 보낸 것은 아님(`미확인`: GeDealPwdDlg 가 +20 에 자기 ID 를 넣는지) |
| R-C2 | 거래 비밀번호 소유 검사 | 패킷 주입 | 변경 통과 / **생성 결함 후보** | 비소유 변경은 무응답·DB 불변. 그러나 **`PcDealPwdCreate`(+20=12585)를 12579 연결로 보내면 `PcDealPwdMsg` 응답과 함께 12585 의 비밀번호 행이 생성됨**(`pwd rows after foreign`: `(12585, '1111…')`), `security` 로그 없음. 스펙 G15 는 `PcDealPwdChange` 만 막음. 시험 뒤 삭제 |
| R-C3 | 본인 검증 요청(`PqDealPwdVerifytoChange`) | 패킷 주입 | 통과 | `PrDealPwdVerifytoChange` 응답, 연결 유지 |
| R-C4 | 창고 비밀번호 | 패킷 주입 | 통과 | 설정 → `PrChangeStoragePwd` 0 + `RC627_WarehousePassword`(12579) 행, 틀린 이전 값 → 1, 맞는 이전 값 → 변경(DB '8412'). 행 삭제. 창고 창 열기는 안 함 |
| R-C5 | GM 비트 없는 계정의 `PqUserKick` | 패킷 주입 | 통과 | `security: PqUserKick #1 dropped (… account state 0x0005 …)` 1건, 연결 유지(이후 요청 정상). 클라이언트가 응답을 기다리며 멈추는지는 UI 경로가 아니라 `미확인` |
| R-C6 | 빙고 조회 | 패킷 주입 | 통과 | `PqGetBingoCardCellInfo`(+20=0,1) → `PrGetBingoCardCellInfo` 응답. 빙고 상한 20(카드 11장째 사용)은 **미실시** |
| R-C7 | 에이전트 `recv: … length mismatch … from a client` | 실기 | 통과(0건) | 에이전트 5종 로그 전 구간 `length mismatch` 0. GS 쪽 1건 `0x1D2104A1`(PqCheckTitle, 8바이트)은 **내가 빈 필드로 보낸 시험 패킷**이고 그 뒤 연결은 계속 수신(스펙 5번 "재개" 동작을 우연히 확인) |
| R-C8 | DestinationItem 읽기 | – | 미실시 | `destination: …`·`quest: DestinationItem …` 줄 0건(해당 상황을 만들지 못함) |
| R-X1 | 로드파이트 라이벌 대사 293자 | 실기(메모리) | 통과(수신) / 표시 미확인 | 클라이언트 프로세스 메모리 스캔(`native-stage8-d4\cmd01.out`): 대사 4건(293, 215, 207, 199자) 각각 UTF-16 전문이 **전부 일치**(잘림 없음). 대화 말풍선으로 화면에 보인 것은 아님 |
| R-X2 | `GameEvent.GetEventList`(서버 11열 읽음, 2열 냄) | 실기(XE) | 이상 없음 | 캐시 상품 25092 구매 1회(`PrBuyStock` 0, `PcBuyCashPending`·`PcUpdateInventory`·`PrGetCashBalance`, 캐시 -3600, 로그 69). XE(`native-stage8-d2\xe.xml`)로 보니 `GetEventList @EventID=0` 은 **GS 타이머가 30초마다** 호출(UTC 23:49:00, :30, 23:50:00 …), 구매 시각(23:51:27 `NW_BuyCashItem`) 전후로 같은 결과(1행 2열 `'1','Test'`)·result 0, GS `db_*.log` 실패 0, 크래시 없음. 쓰레기 열 2~11 의 영향은 관찰 못 함 |
| R-X3 | 친구 목록(`GetFriendList` 열 3 타입 불일치) | 실기+화면 | 통과 | 시험용 친구 행 2개(12579↔12585, 상태 6) 삽입 뒤 로그인: 두 클라 `PcFriendList` 수신, 세션 유지. 화면 `s8-friend-a.png`(메신저 창 오프라인 항목 "한글레이서(수락 대기중)", 이름은 DB 행 값이 아니라 캐릭터 이름 조회 결과 = 계약의 "이름 읽지 않음"과 일치). MA 로그 오류 0. 행 삭제 |
| R-D1 | 선물 수령(받는 쪽, PqAcceptGift) | 패킷 주입 | 통과 | 12585 가 선물 120(25092) 수령: `PrAcceptGift` 0 + `PcUpdateInventory`, 상태 3→1, 아이템 20099 가 칸 1(행 1273068), 같은 선물 재수령 → `PrAcceptGift` 1(거절) |
| R-D2 | 미션 수락→달성, NPC 대화 퀘스트, 보상 선택 꺼진 방, 룬 제거, 매치 참가, AA 칸 42–47 차량 등록, 유형 10 UI | – | **미실시** | 하니스에 주행·거리 입력·방 생성 인자·AA 질의 조건이 없음(7차와 같음). 이번에도 새 경로를 만들지 못함 |

## 로그 전수 점검 (08:40:24~09:22, `verify-20261125\logsince.py`)

| 시각 | 로그 | 줄 | 원인 추정 |
| --- | --- | --- | --- |
| 08:59:05, 08:59:58 | GS `rc627_gs.log` | `security: PcDealPwdChange #1/#2 dropped (… +20 = 0x3129)` | 내 시험: 비소유 캐릭터(12585) ID 로 변경 요청. 기대된 동작 |
| 08:59:17 | GS | `security: PqUserKick #1 dropped (… account state 0x0005)` | 내 시험(GM 비트 없음). 기대된 동작 |
| 08:59:23 | GS `rc627_gs.log`, `workmanager_0001.log` | `recv: length mismatch opcode 0x1D2104A1, 8 bytes … packet dropped, connection keeps receiving` | 내가 필드 없이 보낸 PqCheckTitle. 정상 흐름 아님(결함 아님) |
| 09:00, 09:20 | GS `db_0002.log` | `Profile … SetCharacterPasswordError 1 2 2 0`, `SetInventoryErrorState 2 2 1 0` | 프로파일 통계 표의 한 줄(마지막 열 Failed 0). 오류 아님 |
| (전 구간) | 에이전트 5종·CenterServer | `[Error]` 헤더 줄 | 표 머리글(`Err. Code Error Description`). 실제 오류 줄 0 |
| (전 구간) | `ForcedLogOut`, `decode packet … failed`, `DB Execute failed`, `Unhandled`, `REFUSED`, `0xC0000409` | – | 0건. 정상 흐름에서 나온 결함 후보 줄은 없음 |

## 결함 후보 (재시험에서 새로 본 것)
1. **`PcDealPwdCreate` 소유 검사 없음**(실기 확인): 12579 연결이 `+20 = 12585` 로 생성 요청 → 응답 후 12585 의 거래 비밀번호가 생김. 재현: d3 세션에서 `send(a,"PcDealPwdCreate",[u32(20,12585), sstr(24,"1111…")])`(`native-stage8-d3\cmd09.out` C2c). 기대: `PcDealPwdChange` 처럼 `dropped`. 남의 캐릭터에 비밀번호를 걸어 거래·창고를 잠글 수 있는지는 미확인.
2. **707·708 `PqUseSkill` result 1**(실기 + 추론): R-B3. 부적 아이템을 가진 상태의 재시험 필요.
3. **금칙어 처리 위치 불명**(실기 부분): R-A8. 필드 채팅은 서버가 원문 전달, 귓속말은 도달 안 함.
4. (시험 부작용) 클라이언트 UI 에 PostMessage 마우스 클릭을 보내면 단축 슬롯 위 클릭이 단축 삭제(`PqDelShortcut`)가 됨.

## 실행 명령 (Git Bash, `. verify-20261125\env3.sh`)
```
rc627server.exe --check ; rc627server.exe (nohup) ; rc627server.exe --status ; rc627server.exe --stop
python verify-20261125\s8xe.py create|read <xml>|drop        (XE 세션 s8trace)
python verify-20261125\d6.py native-stage8-live-1 native-stage8-d1 --race-scn    # cmd01 필드, cmd02 레이스(s7cmds\race1.py 사본), cmd03 UI 클릭
python verify-20261125\d6.py ... native-stage8-d2 --race-scn   # cmd03 친구 목록 UI, cmd04 캐시 상품 구매 (+XE)
python verify-20261125\d6.py ... native-stage8-d3 --race-scn   # s8keys.py(키 주입), PqUseSkill, 비밀번호, PqUserKick, 빙고
python verify-20261125\d6.py ... native-stage8-d4 --race-scn   # 라이벌 대사 메모리 스캔, 캡슐 창, 홀드 270초, 선물 수령
python verify-20261125\nrun.py --mod verify-live-multiplayer native-stage8-live-1 native-stage8-chat --chat
python verify-20261125\s8chat.py native-stage8-live-1 native-stage8-chat2 3               # 금칙어(서수 3)
AUC=12,10000,300,1200 python verify-20261125\nrun.py verify-20261124\auction-live.py native-stage8-live-1 native-stage8-auc
python verify-20261125\trade3.py native-stage8-live-1 native-stage8-trade
python verify-20261125\logsince.py "2026-11-25 08:40:24" [정규식]                          (서버 전 로그 시각 필터)
```
새 스크립트(모두 `verify-20261125\`): `s8xe.py`, `s8dmp.py`(덤프 해석), `s8maxcols.py`, `s8ui.py`, `s8keys.py`, `s8chat.py`, `logsince.py`. cmd 파일은 `native-stage8-d1..d4\cmd*.py`. 주의: d6 하니스는 `cmdNN.py` 를 0.3초마다 읽으므로 임시 이름(`.tmp`)으로 쓰고 이름을 바꿔야 한다(쓰는 도중 읽혀 앞부분만 실행된 일이 있었다).

## 화면 캡처 (`verify-20261125\shots\`)
`s8-field-a.png`, `s8-field-b.png`, `s8-d2-field-a.png`, `s8-race1-result-a0..a3.png`·`b0..b3`, `s8-after-race1-a.png`, `s8-after-race1-b.png`, `s8-menu-a.png`, `s8-skill-window-a.png`, `s8-skill-car-tab-a.png`, `s8-skill-legend-tab-a.png`, `s8-skill-racer-tab-a.png`, `s8-friend-a.png`, `s8-booster-a.png`, `s8-slotkeys-a.png`, `s8-slotclick-a.png`, `s8-bonus-capsule-dialog.png`, `s8-menu-state-a.png`.

## 시험 전 값과 복원 (모두 `RC627H231127`)
시험 전(`native-stage8-live-1\pretest-db.txt`) → 시험 뒤 → 복원 후:
- 12579: 레벨 1/경험치 0/소지금 0/RP 2968·4452/마일리지 24661 → 6/636/0/4028·5512/24691 → **복원함**(같은 값). 차량 34079: 34/3418/24661 → 38/3842/24691 → **복원함**.
- 12585: 1/0/0/RP 1664·2704/1471 → 6/624/0/1872·2912/1471 → **복원함**. 차량 34085: 33/3328 → 37/3744 → **복원함**.
- `RAY_CashBalance`: 42576 = 900 → 4300(레벨업 +2000, 시험용 +5000, 구매 -3600) → **900 으로 복원**. 42577 행(레벨업 보너스로 새로 생김) **삭제**. 42596 = 2000 그대로.
- `RC_GetFriendList` 34349·34350(시험용 친구 행) **삭제**. `RC_CharacterPassword`(12579, 12585)와 `RC627_WarehousePassword`(12579) 시험 행 **삭제**(시험 전 없었음). `SkillUsingInfo`(12579, 501)는 만료로 사라짐.
- `RC_Shortcut`: 12579 슬롯 1 의 단축(내 클릭이 지움)을 **추정값으로 복원** — 원래 값은 기록이 없어 남은 행(Id 11823: ShortcutId 3, 502)의 짝으로 `(12579, ShortcutId 2, 1, 501, 1)`(Id 11824)을 넣었다(화면의 빨강 아이콘 = 501 `redrpm` 과 맞음). 정확한 복원은 아님.

## 남은 것 (복원하지 않음)
- `RAY_CashLog` 26 → 30행(69 까지; 레벨업 보너스·구매 -3600 등). `RC_GetInventoryItem` 새 행: 1273064(12579, 칸 7, 아이템 20099 = 캐시 구매 25092), 1273068(12585, 칸 1, 20099 = 선물 120 수령). 경매·거래로 아이템 6724 가 12585 로 이동한 채. `RC627_StockGift` 120 상태 3→1(수령됨). 경매 listing 62 와 수익 메일 8800.
- 시험 폴더 `native-stage8-live-1`, `-d1..d4`, `-chat`, `-chat2`, `-auc`, `-trade`; `.dmp` 4개(08:27~08:31 크래시 증거); `native627\dist\launcher\rc627server.ini` 의 `on_exit=stop`; 서버 로그 추가.
- `native627\src\`·서버 EXE·DLL·설정·SQL·설치 스크립트 수정 없음.

## 정리 상태
`rc627server.exe --stop` → "런처가 종료됐습니다"(09:21:28, 코드 0), `--status` 전부 미기동, tasklist 에 서버·에이전트·Raycity 클라이언트 없음. XE 세션 `s8trace` 삭제(`RC627Boot`·`v3rpc` 등은 내 것이 아니라 그대로). 이전부터 있던 frida `bridge-service.py` 2개(PID 3108, 21800)와 LocalDB `sqlservr` 는 건드리지 않음. 내 파이썬은 모두 종료.
