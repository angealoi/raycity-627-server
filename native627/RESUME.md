# 재개 지점 (2026-11-25 아침 기준, 지휘 세션 작성)

**한 줄 요약**: Frida·서버 주입 없이 패치본 EXE 6종 + 네이티브 DLL 로 627 클라이언트가 로그인~레이스 정상 완주까지 실기 통과. 남은 큰 결함은 "레벨업 순간 강제 로그아웃"(DB, 수정 중).

## 배치 상태 (`server\`, 고정 사본 `dist\pinned-0.8.0\`)
GS `rc627gs.dll` 0.8.0(패치 101), AA 0.4.0(11), RA 0.3.0(23), TA/MA/CA 패치본 EXE + DLL(11/8/7). CenterServer 는 원본. `rc627.ini` 없음(전부 켬). `CenterServer\event.xml` 에 luckyRainEvent(매일 20시대, 임의), `Agent\Race` 에 match@kr.xml·matchtour@kr.xml·channel.xml(채널 3 추가). 사용자 지시(2026-11-25): 승인 묻지 말고 진행(CLAUDE.md 반영).

## 실기 확인 (verify-20261125
ative-stage2..6-live.md, 화면 캡처 shots\)
기동 7종, 로그인(정식 ID/비밀번호, 신규 계정 첫 로그인 등록), 캐릭터 생성, 필드 21분 유지, 낮밤, 2클라 채팅·귓속말·주행, TA 교통 차량, **레이스 정상 완주**(RA goal_in accepted, 경험치 지급; 2~5차의 "완주"는 RA 가 거부한 것이었음), 경매(등록·구매·정산·수수료), 거래, 개인 상점 구매, 우편, 선물(게임머니), 차량 획득, 캐시 상점(아이템·차), 강화 변경·되돌리기, 싱글플레이, 보너스 캡슐(그림·20분 적립·아이템/레인 보상), 필드 럭키 스팟·럭키레인, 플레이 이벤트, 체크 타이틀, 핵 의심 신고, 창고 비밀번호, 퀘스트 수락·자동완료 보상, 48슬롯 로그인 로드.

## 실기에서 실패·미검증으로 남은 것
- **레벨업 직후 ForcedLogOut(UserInfo.cpp 937)**: 차고 유형 10 인벤토리 행 부재 → sql-impl 이 `live-fixes627d.sql` 로 수정·설치 중.
- KR 전용 캐시 선물(GiftItem 이 580 상품표로 검사), 상품 26921 구매(0x16): 같은 작업에 포함.
- 미검증: 미션 목표 달성~MrSuccess, NPC 주행 퀘스트, 48슬롯 장착 요청·AA, 매치(보상 선택), RUN 이벤트(매일 00:00), 셧다운(23:50), 룬 제거, MA 치트 차단, OS 시계(관리자 권한 필요), 보상 선택 꺼진 방, 클라이언트 UI 가 만드는 거래 해시·개인 상점 요청, 원본(패킹) 클라이언트(GameGuard 미구현 방침).
- 런처 `dist\launcher
c627server.exe`: 가짜 서버 시험만 통과, 실제 7종 기동 미검증(specs-20261125\launcher.md 9절).

## 아직 구현 안 된 것
RA 방 오브젝트(E18), RA/AA 48슬롯 완전판, 캐시 선물 일부·캡슐 랜덤 구매, 퀘스트·미션 정의 전체(표본 10+5 만), 정의 데이터 나머지 캐시 맞춤(아이템·상점·레시피만 끝), 590 전용 아이템 67개 삭제, D6 GS 무권한 처리기(G10~G16), 에이전트 수신 쪽 DestinationItem, PlayAlone 그룹 정의 파일화, `enable` 류 임의 규칙 문서(arbitrary-rules.csv) 반영.

## 문서
명세·구현 보고: `..\specs-20261125\*.md`, 설치 기록: `..erify-20261125\sql-install.md`, 재분석: `..\..nalysis-v2\INDEX.md`.

## 2026-11-26 (round 22) `rc627gs.dll` 0.26.0-round22 — 변환 결과 "받기" 거절 수정, 새 메일·선물 확인 5초 주기. 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`dist\pinned-0.26.0\`(GS SHA256 `1F7007DC70EAFD677F5F0E8EFF4C5EF9A0A70F3A8AA5FD32CEA0FB7D8B45F86A`, 패치 175, `anticheat=0`이면 191; `rc627.ini.sample` `2B4CFBA8…E99A` 갱신; aa/ca/ma/ra/ta DLL·`MissionEatItem.txt`·`pcbangadv.xml` 은 pinned-0.24.0 과 바이트 동일한 사본. `server\`·`dist\gs\rc627gs.dll`·`dist\ta|ma|ca|cs` 는 건드리지 않음 — 빌드가 덮어쓴 `dist\ta|ma|ca|cs` DLL 은 빌드 전 파일로 되돌렸다). 명세 `..\specs-20261125\round29-defects.md` 3절·2.5절.
- **"받기" 거절(3절)** — 영역 `invmove`, 새 스위치 `move_box_stack`(기본 켬, 17차 게이트 `move_serial_gate` 의 규칙이라 자체 패치는 없음. 게이트가 꺼져 있으면 효과 없음). 원인(정적 확인, 580 GS 바이트 직접 확인): 검증기 `0x535D70` 꼬리 `0x536093` 은 target == 0 이면 1, 아니면 `출발 코드 − 1 > 3 → 0x53610C(xor al,al)` 이라 출발이 결과 보관함(코드 5)인 target 이동은 무조건 거절이다. "받기"는 보관함 → 차고의 같은 아이템 칸(target = 그 아이템)이고, 580 은 일련번호 경로에서 검증기를 부르지 않았는데 17차 게이트가 부르게 만들어 거절됐다. 수정: 게이트가 **보관함 → 차고일 때만** 검증기를 target = 0 으로 부른다(`wire_invmove.h` `move_validator_target`). 출발·도착 표와 빈 칸 이동에 적용되는 검사는 그대로, 더미 가능 여부(같은 아이템·귀속·한도)는 580 과 같이 처리기 일련번호 경로와 `MergeCarInventoryItem` 이 판정. 다른 조합은 target 을 그대로 넘긴다(장착 출발의 교체 칸 검사 유지 — 이미지 시험으로 확인). 일련번호 없는 요청(`0x55F065` 의 서버 자체 호출)은 바뀌지 않는다: 그 경로의 "받기"는 580 대로 거절.
- **새 메일 확인 주기(2.5절, 임의 규칙)** — 새 영역 `mailpoll`(`h_mailpoll.cpp`, `hook_table_mailpoll.h`, `wire_mailpoll.h`), 스위치 `mail_poll_fast`(기본 켬), 값 `rc627.ini [mail] poll_ms`(기본 5000, 500 단위 반올림, 500..59500 밖이면 가까운 끝값 + WARNING 줄, 기동 때 한 번 읽음). 세션 타이머 함수 `0x566870` 의 6101(500 ms) 분기 `0x566E6A call 0x664CA0` 을 교체: 세션별 틱을 세어 N번째(기본 10)마다 서버의 `0x566780(세션)` 을 부르고 이어서 `0x664CA0` 을 그대로 부른다. 60초 타이머 6100 의 확인(`0x566E37`)은 그대로 돈다. 캐릭터 없는 세션은 세지 않는다. 선물(`PcUpdateGift`)도 같은 함수라 함께 5초가 된다.
  - 중복 통지 안전성(정적 확인 + 이미지에서 서버의 `0x566780` 실행): `0x566780` 은 `GetRecentIDX` 결과를 세션 `+0xE34`(메일)·`+0xE38`(선물)과 비교해 **다를 때만, 먼저 저장한 뒤** `0x5723C0`/`0x572E00` 을 부른다(`0x5667E2..0x566817`, `0x566825..0x56685A`). 같은 최신 번호로 다시 불려도 아무것도 보내지 않는다. 두 필드를 건드리는 명령은 초기화(`0x5502D6`/`0x5502E6`)와 이 함수뿐(코드 섹션 스캔). 호출자는 `0x566E37`(60초)·`0x56F88C`(캐릭터 선택) 둘, DLL 호출은 같은 `0x566870`(세션 타이머 이벤트) 안에서 나간다. 6100·6101 이벤트가 한 세션에 대해 동시에 실행되지 않는다는 것은 **추론**(둘 다 같은 세션 `+0xCE0` 객체의 함수를 부른다: `0x566E12`, `0x566E6A`; 그 안의 잠금 여부와 이벤트 배분 코드는 읽지 않았다); 만약 겹치면 최악이 같은 목록의 `PcUpdateMail` 2회다.
  - 비용: 접속 캐릭터당 5초마다 `GetRecentIDX` 1회. 프로시저 실행 실패 시 동작은 60초 확인과 같다(비교·전송 없음).
- 시험: `build.cmd test` 통과 — gs_tests 86,736(`invmove_box_stack`·`invmove_box_stack_exe`·`mailpoll_ticks`·`mailpoll_counter`·`mailpoll_exe_bytes` 추가), 이미지 5,154(+anticheat0 214; `tests\gs_image_round22.inc`: 패치된 `0x55F029` 를 처리기 프레임으로 실행해 보관함 → 차고 칸 18 target 11838 이 일련번호 경로로 진행, 서버 검증기를 직접 부르면 여전히 거절, 보관함 → 창고·장착·트렁크와 차고 → 보관함은 거절, 장착 41 → 차고의 target 판정 유지; 교체된 `0x566E6A` 호출 대상을 6101 분기처럼 호출해 10틱마다 1회·세션별·캐릭터 없으면 0회, 서버의 `0x566780` 을 실행해 60초 확인과 빠른 확인이 어느 순서로 와도 최신 번호 하나에 목록 1회), check_hooks 45표 597곳(pe-review 인터프리터로 디투어 93곳 해독 통과), 에이전트 시험 그대로 통과. 수동 확인: `move_box_stack=0` → 175 패치·보관함 더미 거절, `mail_poll_fast=0` → 174 패치, `poll_ms=2000` → 4틱, `poll_ms=99999` → WARNING + 119틱.
- **실기에서 볼 로그(`rc627_gs.log`)**: 기동 `rc627gs loaded: version=0.26.0-round22`, `invmove: move_box_stack=1: …`, `mailpoll: mail_poll_fast=1: … every 10 ticks = 5000 ms`, `switches: … move_box_stack=1 … mail_poll_fast=1`, `rc627gs ready: 175 patches applied`(anticheat=0 이면 191). "받기": `invmove: box -> garage stack #n (character …): item 11838, 1 serial(s) from inventory … cell 0 onto garage … cell 18, target item 11838: the validator 0x535D70 was asked without the target and accepts` 와 같은 요청의 `passes the gate`, `refused` 없음. 메일: `mailpoll: check #1..3 (character …)`(처음 3회만), 새 메일·선물을 빠른 확인이 찾으면 `mailpoll: news #n for character … found by the fast check: newest mail index a -> b (PcUpdateMail sent by 0x5723C0), newest gift index …`(60초 확인이 먼저 찾은 것은 이 줄이 없다).
- 실기로 남은 것(전부): 명세 3.5 V1(같은 아이템 칸에 "받기" → `PrMoveInventoryItem` 결과 1, 결과칸 비움, DB 행 이동)·V2(칸이 한도로 꽉 찬 경우 `MergeCarInventoryItem` 거절 → 결과 0)·V3(보관함 → 창고 거절), 다른 일련번호 이동 회귀(차고 내 합치기·나누기, Shift 끌기, 창고 넣기); 명세 2.6 V5(송신 뒤 수신자 `PcUpdateMail` 이 5초 안, `PcTimeSync_GS` 와 다른 ms), 같은 메일에 `PcUpdateMail` 이 한 번만 오는지, 선물 수신도 5초 안인지, 캐릭터 선택 직후·채널 이동 뒤 동작, 다수 접속 시 DB 부하. 2.4절 SQL(`GetMailList` 11열)은 이 DLL 범위 밖.

## 2026-11-26 (round 27) `rc627server.exe` 빌링 창 — 캐시 잔액 0 표시·캐시 상품 구입 불가(KR 클라가 피망 런처 창에서 받는 것). 빌드·단위 시험·DB 읽기 시험만 통과, 미배치·실기 미검증
`dist\pinned-0.25.0\`(`rc627server.exe` SHA256 `679814FB5021F43BC1BFFC2BEBAE809DB95F644CA8BE92D17ACDA56541BA09AC`, `rc627server.ini.sample` `C191AC70…C622`; DLL 은 pinned-0.24.0 그대로이고 이 폴더에는 런처만 있다. `server\`, 실행 중이던 `dist\launcher\rc627server.exe`(`3F224EAA…6AFA`)는 건드리지 않음). 명세 `..\specs-20261125\round27-cash-shop-balance.md` 5.1절. GS/MA/RA DLL·SQL 은 바꾸지 않았다.
- **무엇**: 런처가 제목 `D7CD782E-A5B6-471d-9564-72F87BA18BDF` 인 보이지 않는 최상위 창을 띄운다(`launcher\billing.cpp/.h`). 클라의 `WM_COPYDATA` 요청 중 잔액(`52401F44-…`)과 구입(`6487A280-…=`)은 자기 HWND 를 돌려주고 나중에 `CASH=<n>` / `RESULT=1|RETMSG=OK|CASH=<n>` 을 `wParam`=자기 HWND 로 회신, 그 밖은 0. 잔액은 `GameDB00.dbo.RAY_GetCashBalance`(일일 +500 도 여기서만 실행됨).
- **띄우는 법(둘 중 하나, 반드시 클라보다 먼저 — 클라는 기동 때 한 번만 창을 찾는다)**: ① `rc627server.exe` 로 서버를 띄우면 점검 통과 직후 같이 뜬다(`[billing] enable=1` 기본, 콘솔에 "빌링 창 준비됨"). ② 서버를 다른 방법으로 띄웠거나 클라 PC 가 따로면 `rc627server.exe --config <ini> --billing-only`(종료: Ctrl+C 또는 `<stop_file>.billing` 파일). 떠 있는지는 `--status` 의 "빌링 창" 줄. 클라와 같은 Windows 세션·같은 권한 수준(관리자 여부)으로 띄울 것(낮은 쪽이면 클라 메모리를 못 읽어 명령줄 경로로 넘어간다).
- **배치**: `dist\pinned-0.25.0\rc627server.exe` 를 `dist\launcher\rc627server.exe` 자리에 덮어쓴다(런처를 내린 뒤). 기존 `rc627server.ini` 는 그대로 써도 된다(`[billing]` 절이 없으면 기본값). DLL·서버 EXE·SQL 배치 없음.
- **로그**: `<런처 log 폴더>\rc627_billing.log`(지금 배치라면 `dist\launcher\log\rc627_billing.log`). 줄마다 `#번호`: `request kind=BALANCE|BUY|REFUSED from hwnd= pid= text="…" -> return 0x…`, `account=<AccountID> pid= by <찾은 방법> login="…"`, `reply kind= … balance= granted= text="…" wParam= after N ms: delivered|NOT delivered`. DB 가 죽어도 창은 살아 있고 `balance lookup failed, answering 0` / `db=…` 를 남기고 0 으로 회신한다.
- **계정 찾기 순서**(요청의 `wParam` 게임 창 → PID): ① 클라 메모리 `0x0118E864` 의 CStringW(명세 4절), 안 맞으면 같은 자리를 CStringA 로 ② 클라 명령줄 첫 인자의 `|` 앞(`Raycity.exe testuserkr|0|0|…` — 지금 시험 기동 방식) ③ 구입 요청의 캐릭터 ID → `RC_CharacterInfo.AccountID` ④ 클라 PID 의 GS 연결 로컬 IP:포트 → `GameDB00.dbo.RC627_BillingSession`(명세 7.2 대안의 빌링 창 쪽 절반만; 이 테이블과 GS 쪽 기록은 없음 → 지금은 항상 건너뜀) ⑤ 그 게임 창에서 마지막으로 찾았던 계정. 전부 실패하면 `CASH=0`.
- **명세와 다르게 정한 것(임의 규칙)**: (a) 회신 작업을 창 스레드가 아니라 작업 스레드에서 한다(구입 회신 대기 중에도 다른 클라의 요청이 막히지 않게). 회신은 요청 뒤 최소 `reply_delay_ms`(50) 지나서 보낸다. (b) 구입 회신 대기: 그 계정에 마지막으로 회신한 뒤 `RAY_CashLog` 에 새 행이 이미 있으면 바로 회신(서버가 `PcBuyCashPending` 전에 차감을 끝내는 것이 보통), 없으면 명세대로 최대 `buy_wait_ms`(1500) 동안 `buy_poll_ms`(250) 간격으로 기다린다. (c) 같은 제목 창이 이미 있으면 시작하지 않고 경고만(서버 기동은 계속).
- **시험**: `build_launcher.cmd test` — `launcher_tests` 146, `billing_tests` 57(프로토콜 함수 + 실제 창을 시험용 제목으로 띄우고 가짜 클라 5개를 동시에: 창 찾기, 반환값=HWND, 회신 형식·wParam·NUL·SendMessage 복귀 뒤 도착, 그 밖 요청 8종 0·무회신, 계정 찾기 ①②③⑤와 CStringA, DB 실패 시 0, 구입 대기 3경우). `launcher\tests\billing_e2e.ps1` — 실제 `rc627server.exe --billing-only`(시험용 제목 `RC627_BILLING_TEST_TITLE`) + 실제 LocalDB + 가짜 클라: `testuserkr` → AccountID 42577 → `CASH=100500`, 로그 파일, 정지 파일 종료 통과(그날 일일 지급이 끝난 계정이라 DB 쓰기 없음). `--billing-query <id> --dry-run` 은 창 없이 DB 쪽만 확인(롤백).
- **미검증(실기 몫)**: 실제 클라가 창을 찾고 요청을 보내는지(명세 6절 V1~V7 전부), 실제 클라의 `0x0118E864` 가 CStringW 인지(가짜 프로세스로 읽기 기제만 확인; 틀려도 ②로 넘어감 — 로그 `by memory-utf16` / `by command-line` 으로 판정), 실제 제목으로 띄운 창(시험은 전부 시험용 제목), 런처가 서버와 함께 띄우는 경로(e2e_fake 는 `[billing] enable=0` 으로 돌게 했고 이번엔 실행하지 않음), 관리자 권한 클라, 대기 규칙 (b)가 실제 구입 순서와 맞는지.

## 2026-11-26 (round 21) `rc627gs.dll` 0.24.0-round21 + `rc627ma.dll` 0.5.0-round21 — `PrImproveSkill` 결과 코드를 627 번호로(강화 성공인데 "스킬 배우기 실패 / 획득한 스킬입니다"가 뜨던 것). 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`dist\pinned-0.24.0\`(GS SHA256 `DEF201F2…D082`, 패치 174, `anticheat=0`이면 190; MA `C9C662CE…B995`, 패치 15; `rc627.ini.sample` 갱신; 나머지 파일은 pinned-0.23.0 과 동일. `server\` 는 건드리지 않음). 명세 `..\specs-20261125\round25-defects.md` 3절, 대응표·근거 주소·실기 절차 `..\specs-20261125\native-round21-skill-result-remap.md`.
- 대응표 확정(정적 확인, 590 클라 `0xB2FCA3` ↔ 627 KR 클라 `0xBA034F` 의 switch·점프 표 직접 대조): 0~5 같음, 627 이 6 = `stLearnedSkill` 을 끼워 넣어 **580 6 → 7(강화 성공), 7 → 8(강화 실패), 8 → 9(`stNoPower`), 9 → 10(`stShowMeTheGP`)**. 성공 판정도 590 `cmp eax,6`(`0x563C37`) → 627 `cmp eax,7`(`0x57E0C6`).
- 6 이상을 내는 패킷은 `PrImproveSkill` 뿐이다: GS `0x6533D0`(4·6·7), MA `0x481D20`(4·6·7·8·9). `PrAcquireUserSkill`(0~4)·`PrAcquireCarSkill`(0·4·5)·`PrAcquireGuildSkill`(0~4, 두 클라 모두 같은 자체 switch)은 어긋나지 않아 건드리지 않았다.
- GS 새 영역 `skillresult`(`h_skillresult.cpp`, `hook_table_skillresult.h`, `wire_skillresult.h`), MA `h_skill_result.cpp`. 스위치 `skill_result_remap`(기본 켬, 두 서버 각자의 `rc627.ini`). `PrImproveSkill` 쓰기 함수(GS `0x435400`, MA `0x422320`; thiscall 인자 1, 참조는 vtable 2번 칸뿐) 디투어: 18h 바이트 객체의 **사본**에서 +16h 만 바꿔 원본 쓰기 함수를 부른다(패킷 객체 불변, 두 번 써도 같은 바이트). vtable 이 다른 객체는 변환 없음. 변환마다 로그(`skillresult:` / `skill_result:` … `result 6 -> 7 … (converted #n)`).
- 시험: gs_tests 84,296, 이미지 4,428(+anticheat0 214), check_hooks 44표 579곳; ta_tests 1,704, 이미지 ma 180 + `guild_login_notify0` 176 + `guild_keys0` 180 + `skill_result0` 180, check_hooks ma 74곳(21차 관계 검사 추가). `dist\ta`·`dist\ca`·`dist\cs` 는 빌드 전 파일로 되돌림, `dist\ma` 는 새 DLL.
- 실기로 남은 것(전부): 기동 `ready: 174` / `ready: 15`, 길드 스킬 강화 성공 문구(+16h = 7, MA 로그 6 -> 7)와 스킬 창 갱신, 차량 스킬 강화 성공 문구·강화 포인트 갱신, GP 부족(10)·직위 부족(9)·강화 실패(8) 문구, 습득 3종 회귀. 길드 강화 직후 차량 탭 강화 포인트 표시(클라가 +14h 를 같은 칸에 저장: 590 도 같은 코드)는 미확인.

## 2026-11-26 (round 20) `rc627ma.dll` 0.4.0-round20 — 콘텐츠 키 `hasNewGuild2010`·`hasNewGuild2011` 항상 참(길드 스킬 목록이 빈 채로 가던 것). 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`dist\pinned-0.23.0\rc627ma.dll`(SHA256 `601A87A9…CF6B`, 패치 14; 나머지 파일은 pinned-0.22.0 과 동일 — GS 0.22.0-round19. `server\Agent\Messenger\` 의 DLL 은 0.3.0-round18 `AE85E91B…` 그대로). 명세 `..\specs-20261125\round22-guild-skill-ui.md` 1절, 원인·결과·실기 절차 `..\specs-20261125\native-round20-ma-guild-keys.md`.
- 원인(정적 확인 + 로그 확인): CS 는 `GetContentRelease` 를 ConfigSystem 스레드(1초 주기 `CS 0x44B6D0`)에서 읽고, 7종이 같은 초에 뜨므로 messenger hello 때 보내는 `PcUpdateContentsSetting` 은 빈 맵(8바이트)이다. 대상 분기에서 MA 가 빠진 것이 아니다. MA 는 hello 직후 길드 시스템 시작(`0x49F800` → `0x4A2BF0`)에서 구역 주인 길드를 적재(`0x490D60`)하는데 이때 키가 없어 스킬 표(`+204`)가 비고, 맵이 나중에 와도 재적재하지 않는다. (선행 명세의 "첫 10초 타이머 적재"보다 이른 기동 중 적재다. 실제 시각은 추론.)
- 새 영역 `h_guild_keys.cpp` + `guild_keys.h`, 스위치 `guild_keys_forced`·`content_setting_log`(기본 켬): 조회 함수 `0x473F50`(thiscall, 인자 2, `ret 8`) 디투어 — 두 키만 1, 다른 키는 서버 함수 그대로. MA 가 읽는 키는 이 둘뿐(호출 9곳 전수, `check_hooks_agents.py` 가 파일 스캔으로 확인). `PcUpdateContentsSetting` 처리기 `0x473340` 은 로그 전용 디투어(항목 수, 맵의 두 키 값).
- 택한 안은 명세의 대안 (b). (a) CS 가 hello 전에 맵을 읽게 하는 수정은 하지 않았다: `rc627cs.dll` 에 첫 디투어 + 원본으로 도는 CenterServer 를 패치본으로 교체해야 하고, MA 안의 스레드 순서도 남는다. GS `PrFirstPacket` 맵이 기동 직후 비는 문제는 그대로.
- 키가 기동 첫 적재부터 참이므로 "키 없이 적재된 캐시" 자체가 생기지 않는다(재적재 불필요).
- 시험: `build_agents.cmd test`(ta_tests 1440, 이미지 ma 150 + `guild_login_notify0` 146 + `guild_keys0` 150, check_hooks ma 58곳). `dist\ta`·`dist\ca`·`dist\cs` 는 빌드 전 파일로 되돌림.
- 실기로 남은 것(전부): MA 기동 `ready: 14`, 로그 `content: PcUpdateContentsSetting #1 with 0 entries` → `guild_keys: #1 … (the content map answered 0)` → `#2 with 19 entries`(원인 확인 겸 두 번째 패킷 도착 시각), 12579 로그인 시 `PcUpdateGuildSkill` 13개, 길드 버프 탭 "사용" 표시, UI 로 801 사용(`PrUseSkill{801,0}`), 길드 없는 캐릭터·2클라·주유소 길드 줄 회귀.

## 2026-11-26 (round 19) `rc627gs.dll` 0.22.0-round19 — 외형 칸 열쇠의 4번째 칸(glass2 = 장착 칸 44 = 비트 8). 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`dist\pinned-0.22.0\`(GS SHA256 `B96A093D…02CD`, 패치 173, `anticheat=0`이면 189; MA 0.3.0 `AE85E91B…46AF` 포함, 나머지는 pinned-0.21.0 과 동일. `server\`의 GS DLL 은 0.20.0-round17 그대로). 명세 `..\specs-20261125\round21-defects.md` 3절, 결과·실기 절차 `..\specs-20261125\native-round19-ext2-key.md`.
- 새 영역 `extcell`(`h_extcell.cpp`, `hook_table_extcell.h`, `wire_extcell.h`), 스위치 `ext2_key_slot44`(기본 켬): 칸 → 잠금 비트 `0x480500`(cdecl, 인자 1, 호출처 `0x5ABD8E`·`0x535FDB` 둘뿐) 디투어. 칸 44 → 8, 나머지는 서버 함수 그대로(36/37/38 → 1/2/4).
- 효과: `PqOpenExteriorCell{44}`(처리기 `0x5AB7A0`)가 결과 2 대신 서버의 성공 경로(`SetCarExtState` 상태|8 → `0x52F9D0` 재조회·`PcUpdateCarExtState` → 열쇠 제거)를 탄다. 이동 검증 `0x535D70`은 장착 칸 44에 비트 8을 요구한다(580: 잠금 없음 — 상태 7인 차는 glass2 장착 불가가 된다, 627 규칙이라는 것은 추론).
- 처리기·재조회·로그인 적재(`0x5304EB`) 어디에도 `& 7` 류 마스크가 없다(정적 확인) → 추가 패치 없음. 차량 `+54h`를 클라로 보내는 직렬화는 다시 읽지 않았다(미확인).
- **SQL 쪽 `SetCarExtState`가 15까지 받아야 한다**(설치본은 7 초과 THROW → 결과 4). 다른 에이전트 담당.
- 무역 구입 한도 창은 건드리지 않았다(580의 5분).
- 시험: gs_tests 83,713, 이미지 3,123(+anticheat0 214), check_hooks 43표 568곳. `build_agents` 가 다시 빌드한 `dist\ma\rc627ma.dll` 은 pinned-0.21.0 사본으로 되돌림.
- 실기로 남은 것(전부): `ready: 173`, 상태 7 차에서 열쇠로 glass2 열기(결과 0, 상태 15, 열쇠 소모), 재로그인 뒤 열림 표시, 잠긴 칸 44 장착 거절·열린 뒤 장착, 칸 44 해제, 36~38 회귀.

## 2026-11-26 (round 18) `rc627ma.dll` 0.3.0-round18 — 로그인 직후 길드 상태(NP) 밀어 주기. 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`dist\pinned-0.21.0\rc627ma.dll`(SHA256 `AE85E91B…46AF`, 패치 12; 나머지 파일은 pinned-0.20.0 과 동일. `server\Agent\Messenger\` 의 DLL 은 0.2.0 `A9E84293…` 그대로). 명세 `..\specs-20261125\round20-skill-remaining.md` 1절, 결과·실기 절차 `..\specs-20261125\native-round18-ma-guild-np.md`.
- 원인(정적 확인): MA 수신 게이트 `0x474D30` 이 세션 `+0x908`==0 인 동안 `PqLoginAgent` 외 패킷을 응답 없이 해제한다. `+0x908` 은 로그인 잡 처리기 `0x475220` 의 `0x4757BC` 에서만 1 이 된다 → `PrLoginAgent` 보다 먼저 도착한 클라의 `PqNotifyConnect`·`PqGetGuildGP` 가 사라진다(실제 도착 여부는 추론).
- 새 영역 `h_guild_login.cpp`(스위치 `guild_login_notify`, 기본 켬): `0x475220` 디투어. 원본이 `+0x908` 을 0→1 로 바꾼 호출 뒤에만 서버의 `PqNotifyConnect` 처리기 `0x47ED50(세션, null)` 을 한 번 부른다(null 패킷 허용 `0x47EF2B`). 길드 맵 등록·`PrGetGuildGP`·`PcUpdateGuildSkill`·일일 보너스는 전부 580 코드.
- **SQL 쪽 `GetContentRelease` 의 `hasNewGuild2010/2011` 이 있어야 패킷이 나간다**(없으면 `0x4A0360` 이 바로 끝남 — 이 DLL 은 건드리지 않음).
- GS 쪽 `PrGetGuildInfo` 추가 전송(G3)은 하지 않았다: 두 도착 순서 모두 MA 만으로 NP 가 들어간다(명세 2.3·3절).
- 시험: `build_agents.cmd test`(ta_tests 1429, 이미지 ma 86 + 스위치 끔 82, check_hooks ma 39곳). `agent_image_host … guild_login_notify0` 추가.
- 실기로 남은 것(전부): MA 기동 `ready: 12`, 길드원 로그인 시 `guild_login: … (guild 2)` 와 클라 `PrGetGuildGP`·NP 표시, 길드 스킬 `PrUseSkill{801,0}`, 길드 없는 캐릭터·재로그인·2클라 동시 로그인 회귀, 일일 보너스 프로시저 동작.

## 2026-11-26 (round 17) `rc627gs.dll` 0.20.0-round17 — 세이버(칸 41) 해제, 일련번호 이동 게이트, 트렁크 비딜품 건너뛰기. 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`dist\pinned-0.20.0\rc627gs.dll`(SHA256 `FAE74E3E…440D`, 패치 172, `anticheat=0`이면 188; `server\`의 DLL 은 0.19.0-round16 그대로). 명세 `..\specs-20261125\inventory-move-failures.md` 1·2·6절, 결과·실기 절차 `..\specs-20261125\native-round17-saber-unequip-gate.md`.
- 새 영역 `invmove`(`h_invmove.cpp`, `hook_table_invmove.h`, `wire_invmove.h`), 스위치 3개(기본 켬), 전부 `PqMoveInventoryItem`(`0x55EC20`) 주변:
  - `saber_unequip`: 검증 함수 `0x535D70`의 `0x535EB1` `75 07`→`EB 07`. 장착 칸 41 출발 거절 제거(차고로만 나감). 해제 무료(**임의**). 능력치는 처리기가 이동 뒤 재조회한 장착 인벤토리로 `0x5A80E0`을 부르므로(`0x5611D8`) 보완 패치 없이 칸 41 옵션이 빠진다(정적 확인, 실기 미확인).
  - `move_serial_gate`: `0x55F029` `je 55FDE3` → 스텁. 일련번호가 붙은 요청도 출발·도착 조합 표 + (페인트 덮어쓰기 외에는) 원본 `0x535D70` 전체로 검사, 거절은 서버의 실패 응답 `0x55F075`(결과 0). 580과 다른 동작. **창고 → 차고를 일련번호로 보내면 거절된다**(정식 경로는 `PqDrawStorageItem`; 선행 명세 4절 5번의 "차고 ↔ 창고 유지"와 다름 — 실기에서 `refused` 로그 감시, 문제 시 `move_serial_gate=0`).
  - `trunk_nondeal_skip`: 트렁크 적재 `0x531D90`의 행 개수 계산 `0x531EB1` → 스텁. 딜품(종류 3)이 아니거나 정의 없는 행을 뒤로 밀고 개수에서 뺀다(`int 3` `0x532165`·null 읽기 `0x532108` 회피). 행은 DB에 남고 보이지 않는다.
- 실기로 남은 것(전부): 칸 41 더블클릭 해제·재장착과 능력치 변화, Shift 끌기 통과, 창고 입출고에서 `refused` 로그가 없는지, 페인트 가게 도색 회귀, 하니스의 일련번호 포함 차고 → 트렁크 / 차고 → 장착 42 결과 0, 비딜품 행이 남은 트렁크 적재에서 GS 생존.

## 2026-11-26 (round 16) `rc627gs.dll` 0.19.0-round16 — VIP 카드 스킬 603/604, 사용 중 스킬 타이머 중복 제거. 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`dist\pinned-0.19.0\rc627gs.dll`(SHA256 `22C77303…22DF`, 패치 169, `anticheat=0`이면 185; `server\`의 DLL 은 0.18.0-round15 그대로, 13~15차 기록은 `..\specs-20261125\native-round13/14/15-*.md`). 명세 `..\specs-20261125\charm-use-failures.md` 2·3절, 결과·실기 절차 `..\specs-20261125\native-round16-vip-skills.md`.
- 새 영역 `vipskill`(`h_vipskill.cpp`, `hook_table_vipskill.h`, `wire_vipskill.h`), 스위치 3개(기본 켬):
  - `vip_charm_limit`: `0x657CF7`(PqUseCharmItem 지속 상한 100시간 비교 13바이트) → 스텁. 스킬 603·604만 상한 **14일(임의 값)**, 나머지는 100시간 그대로.
  - `vip_skill_class`: 스킬 분류 `0x4A8EF0` 디투어. 603·604는 **1(임의: 부적 스킬과 같은 분류)** → 사용 중 재사용이 `{6}` 대신 시간 합산, `PqUnuseSkill`로 취소 가능. 다른 ID는 서버 함수 그대로.
  - `skill_timer_dedupe`: `0x656FE7`(`0x656930`의 타이머 10000 등록)과 `0x566E7E`(이벤트 처리기의 `0x656930` 호출) 교체. 세션에 늦지 않게 올 타이머가 이미 대기 중이면 등록을 건너뛴다. 580과 다른 동작(같은 만료 순간의 `PcUpdateSkillUsing` N건 → 1건).
- `VIPSystem` 설정 키(SQL, `GetContentRelease`)가 없으면 클라이언트가 VIP 카드를 송신하지 않는다 — 이 DLL 범위 밖.
- 실기로 남은 것(전부): 20071/20072 첫 사용·재사용(14일 합산)·세 번째 `{8}`·취소, 100시간 넘는 항목의 5분 주기 갱신·재로그인(남은 시간 계산과 DB 쓰기는 정적으로 읽지 않음), 일반 부적 회귀, 만료 순간 `PcUpdateSkillUsing` 1건과 만료 통지 누락 없음(문제 시 `skill_timer_dedupe=0`).

## 2026-11-25 (round 12) `rc627gs.dll` 0.15.0-round12, `rc627ra.dll` 0.5.0 — 안티치트 시험 스위치, 미션 성공 주행 거리 규칙. 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`build\bin\rc627gs.dll`(SHA256 `4DEF5BEC…90C2`, 패치 160; server\·dist\gs 의 DLL 은 그대로), `dist\ra\rc627ra.dll`(`6AFE270B…DABC`, 패치 26). 결과·검사 전수 표 `..\specs-20261125\native-round12-anticheat-switch.md`.
- **시험 스위치** `rc627.ini` `[test] anticheat=0|1`(GS·RA 각각, 기본 1 = 패치 없음). 0이면 서버의 위치·거리·속도·시간·파일 해시 검사가 통과로 처리된다: GS 16곳(MqSuccess 1196/1218/1242·주행 거리, 게이지 불일치, 목적지 도착 4, 럭키 스팟 2, PqMoveField 2, 필드 정보, PcPlayCarMove MIL, PqDealSellItem) + DLL 2개(PqHackSuspect 강제 종료, PlayAlone 500ms), RA 4곳(체크포인트·골인의 Speed Hack / speedhack suspected). 로그 `TEST MODE: anti-cheat checks disabled (N sites)`, `anticheat off: skipped …`. 배치용 `dist\gs\rc627.ini.test`, `dist\ra\rc627.ini.test`(rc627.ini 로 이름을 바꿔 복사). 권한·프로토콜 상태 검사는 스위치 밖.
- 새 영역 `missiondist`(스위치 `mission_mileage_rule`, `mission_mileage_log`): `0x676DEC` 필요 주행 거리 계산을 DLL 규칙으로(임의: 수락 거리 d > 0 이면 max(0.7×기대, min(300, 0.7×d)), 이동 목표(종류 1·30) 없으면 0.7×기대 = 0) — 미션 1이 일반 플레이에서 성공 가능. `position hack suspect` 로그의 int64 서식 수정.
- 시험: `gs_image_host … anticheat0`, `ra_image_test … anticheat0`(자기 폴더에 rc627.ini 를 썼다 지움)이 build.cmd / build_ra.cmd 에 추가됨.
- 실기로 남은 것: `anticheat=0` 으로 텔레포트 미션·럭키 스팟·레이스 통과, 스위치 없이 미션 1 MrSuccess, 241·6200 회귀.

## 2026-11-25 (round 9) `rc627gs.dll` 0.12.0-round9 — 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`build\bin\rc627gs.dll`(server\·dist\ 는 그대로). 명세·결과: `..\specs-20261125\native-mission-kind30.md`, `..\specs-20261125\native-round9-fixes.md`.
- 미션 목표 종류 30 기동 크래시: `0x6684B3` 9바이트 → `call stub`(종류 30을 MiObjectiveDeal 분기로). `0x68BA80` 우회와 한 쌍이며 `mission_eat_item` 스위치와 무관하게 설치. `0x6870AA` 패치는 효과 없음(핸디캡 팩터리)으로 주석 정정.
- 아이템 먹기 상태: MqMakeMission 밖에서 만든 파라미터 객체도 상태를 만들고, 상태 없는 McEvent type 4는 아이템 ID의 salt로 그 자리에서 상태를 만든다.
- 새 영역 `defguard`(스위치 없음): 딜러 퀘스트 목록의 정의 없는 ID를 건너뜀 — `0x6DEB2D`(int 3), `0x6E4DC4`(null 읽기).
- 실기로 남은 것: 종류 30 행이 있는 DB로 GS 기동 30초 이상 생존과 로그 `eat item: objective of kind 30 built`, 6200~6202 미션 진행, 딜러 NPC 대화 회귀.

## 2026-11-25 (round 11c) `rc627gs.dll` 0.14.2-round11c — 아이템 먹기 미션 감점 아이템(폭탄) 부호·비율. 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`build\bin\rc627gs.dll`(SHA256 `3E488743…9D93`; server\·dist\gs 의 DLL 은 그대로, `dist\gs\MissionEatItem.txt` 는 다시 생성 `1E61196C…EDD5`). 명세 `..\specs-20261125\missioneat-item-kinds.md`, 결과 `..\specs-20261125\native-round11c-fixes.md`.
- 폭탄(종류 2)의 지점 원소 +36 과 `McEatItemPoint` +56(shown, int32)을 음수로 보낸다(클라이언트는 부호로 감점 글꼴을 고른다). 점수 0에서 밟아도 shown 은 −points.
- `parse_eat_defs`: 폭탄만 음수 표기 허용(절댓값 저장), 종류 0·1 음수는 오류.
- 내장 종류·생성기 `spot_type()`: 폭탄 `i%5==2`(10/48), 상자 4·10·19·25·34·44, 꾸러미 32. 폭탄은 차선 중앙에서 0.80 m 옆(좌우 번갈아). 임의 규칙.
- 실기로 남은 것: 폭탄 위 `-20` 감점 글꼴, 밟을 때 떠오르는 `-20` 과 감소 연출, 점수 0에서 `-20`, 폭탄을 피해 300점 성공, 0.80 m 비킨 폭탄을 실제로 피할 수 있는지.

## 2026-11-25 (round 11b) `rc627gs.dll` 0.14.1-round11b — 아이템 줍기 미션 제한 시간. 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`build\bin\rc627gs.dll`(SHA256 `B97C288F…`, 패치 158; server\·dist\gs 의 DLL 은 그대로). 명세 `..\specs-20261125\mission-time-limit.md`(D1, D2), 결과 `..\specs-20261125\native-round11b-fixes.md`.
- 영역 `eatitem`, 새 스위치 `mission_eat_time`. McTimeout 처리기 `0x677230` 우회: 종류 30 목표가 있는 미션이면 580 본문 대신 미션 락 안에서 서버의 `0x66C630`으로 보낸 팀을 실패 처리(임의 규칙). 미션 상태 4·팀 상태 3 이하·팀 목표 미완료일 때만.
- McEvent type 4(아이템 먹기) 경로: 서버 시계로 시작(+644)부터 제한(+648) + 5초를 넘긴 뒤의 아이템은 점수 없이 같은 실패 처리. McUpdateTime +5000 을 보낼 때 +648 도 같이 늘린다.
- 수락 시간 계산 `0x66CA70` 우회: 종류 30 미션이고 거리(+656)가 0이면 경로 길이(6200 2107 m, 6201 2005 m, 6202 1963 m)를 넣는다.
- **SQL 쪽 S3·S4(플래그 2, 방식 2)가 설치돼 있어야 의미가 있다**: 방식 3이면 클라이언트 타이머가 없고, 플래그 &2 가 아니면 McTimeout 이 오지 않는다.
- 실기로 남은 것: 6200 시간 초과 → tx McTimeout → rx McFailed 와 로그 `McTimeout (limit … ms): team failed`; 성공 보상이 2.1 km 기준인지(방식 2 에서는 MrAccept `+40` 이 항상 0 이라 수락 패킷으로는 거리를 볼 수 없다 — DLL 로그 `route length … m used` 로 확인); MqSuccess 의 450 km/h 검사(1218)가 17초 안쪽 성공에서 걸리는지.

## 2026-11-25 (round 11) `rc627gs.dll` 0.14.0-round11 — PC방 판정·605 버프·PcUserInPcBang·뻥튀기 문구. 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`build\bin\rc627gs.dll`(패치 156; server\·dist\gs 의 DLL 은 그대로) + `dist\cs\pcbangadv.xml`(→ `server\CenterServer\`). 명세 `..\specs-20261125\reward-chat-pcbang-talisman.md`, 결과 `..\specs-20261125\native-round11-fixes.md`.
- 새 영역 `pcbang`(스위치 `pcbang`, `popping_notice`): 클라이언트 PC방 문자열을 믿지 않는다(`0x555A41`). PC방 = `rc627.ini [pcbang] logins=`(로그인마다 다시 읽음) 또는 CS `pcbangadv.xml` IP 목록. PC방이면 사용 중 스킬 목록에 605 합성 항목(`0x656D14`, DB 갱신 제외 `0x656A21`), 캐릭터 입장 때 `PcUserInPcBang{1, minutes}`(`0x55D5C9`).
- `MrSuccess +69`: `0x67059F` 01→00, `0x670932` 00→01 — 뻥튀기만 있고 경험치 부적 몫이 0일 때만 문구.
- 실기로 남은 것: 일반 계정(보너스 줄·아이콘·문구 없음), `logins=` 지정 계정(PcUserInPcBang, 605 아이콘, 보너스 줄, 1.2배), 605 상태 로그아웃·재로그인, 5분 주기 갱신 뒤 ForcedClose 없음.

## 2026-11-25 (round 10b) `rc627gs.dll` 0.13.1-round10b — 아이템 줍기 미션 지점 위치. 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`build\bin\rc627gs.dll`(SHA256 `658CB1E1…`) + `dist\gs\MissionEatItem.txt`(→ `server\GameServer\`). 명세·결과: `..\specs-20261125\native-missioneat-positions.md`.
- 원인: 옛 기본 40점은 `road_kr.bin` `MRRoad.obj1` 을 중심선으로 잘못 읽은 좌표 — `obj1` 은 도로 영역 외곽선이라 전부 차도 밖(차선까지 4.8~15.3 m).
- 수정: `..\gen-missioneat627.py` 가 차선(`MRRoad.f1`)을 따라 미션 NPC 에서 출발하는 경로에 48점씩 생성 → `src\gs\eatitem_builtin.inc`(내장, 6200~6202 + 기본 = 6200 경로)와 `MissionEatItem.txt`. 파일 블록은 내장 정의를 대체.
- 같은 결함이 `LuckySpotList`(`gen-luckyspot627.py`)에도 있다 — 미수정.

## 2026-11-25 (round 10) `rc627gs.dll` 0.13.0-round10 — 빌드·단위·이미지 시험만 통과, 미배치·실기 미검증
`build\bin\rc627gs.dll`(SHA256 `55D436B7…`, 패치 150; server\·dist\gs 의 DLL 은 그대로). 명세·결과: `..\specs-20261125\native-round10-fixes.md`.
- 아이템 먹기 정의 키: 미션 초기화 `0x668C40`(thiscall, 인자 2, `ret 8`) 우회 → 정의 레코드 첫 dword(= 미션 +520 = MissionList ID)를 그 안에서 만들어지는 종류 30 목표마다 기록, `MissionEatItem.txt` 조회는 이 ID로(전에는 런타임 ID). McEvent 쪽 즉석 상태도 미션 +520 사용.
- 새 영역 `rowowner`(스위치 `row_owner`, `row_owner_enforce`): 행 번호형 처리기 6개(PqSetMailState, PqGetAttachItem, PqSetGiftState, PqDelShortcut, PqDeleteBingoCard, PqSetCarName)가 처리 전에 DLL 자체 DB 연결로 `RAY_RowOwner` 를 불러 행 소유자를 확인. 남의 행 → 요청 해제(`security: … dropped`), 조회 실패 → 통과(`not checked`). PqSetCarName 은 로그만(`would-drop`).
- **`..\install-ownership627.py` 미설치**(서버 정지 후 `--apply --servers-stopped`). 설치 전에는 6개 모두 580 그대로 동작한다.
- 실기로 남은 것: 설치 후 남의 MailIDX/GiftIDX 요청이 dropped 되는지, 정상 우편 읽기·삭제·선물 목록·단축키 삭제·빙고 카드 삭제에서 dropped 가 없는지, 6200 미션에서 로그 `built … for mission definition 6200`.

---
(아래는 이전 기록)

# 재개 지점 (2026-11-24 중단 시점)

**2026-11-25 (2): `rc627gs.dll` 0.3.0 + `rc627aa.dll` 0.1.0 — 구조 분할, 2단계 항목, 실기에서 나온 0.2.1 결함 수정. 빌드·단위·이미지 시험만 통과, 실기 미검증·미배치(`dist\gs\`, `dist\aa\`; `server\`와 `dist\pinned-0.2.1\`은 그대로).** (구조) 주소표를 영역별 `src\gs\hook_table_<영역>.h`로 나누고 영역마다 `install_<영역>()`과 자기 개발 전용 스위치(`dev_switch`)를 갖게 했다. `dllmain.cpp`는 영역 목록뿐이고 `build.cmd`는 `src\gs\*.cpp`·`src\codec\*.cpp`·`tests\gs_tests*.cpp`를 와일드카드로 빌드한다. 새 영역 추가 방법은 README "Adding an area". (0.2.1 결함, 실기 보고 `verify-20261125\native-stage1-live.md`) ① `kFrameDecode 0x004024D0`은 스택 인자 2개인 cdecl인데 1개로 후킹해 GS가 기동 직후 0x004024FE에서 죽던 것을 고쳤다. 모든 디투어·호출 대상 43곳의 `ret N`/인자 수를 원본 바이트로 다시 대조했고 다른 불일치는 없다. ② 장비 분기표 `0x004D5C10`+125/+126 `07 07→05 05`(GS, 그리고 AA `0x004726A0`)와 장비 칸→타입 조회 `0x0047F990` 대체(칸 42/43 = 126/127)를 네이티브로 옮겼다(영역 `appearance`). `kr-appearance-loader.py`의 `enableranges`(결속 재료 레벨 범위)는 옮기지 않았다. ③ 로그인 래퍼는 0.2.1에서 로그를 남기지 않았을 뿐이다(칸 27 패치는 적용됐고 InitFromAS 실행이 그 증거). 이제 호출 최초 3회를 기록한다. (2단계) 초기화 고리 `0x004EA989`(call 교체)와 클래스·처리기 등록 도우미 `reg.cpp`, D03 DestinationItem `0x00775A30` 끝 u16, C18 PcPartyMissionNpcState 원소 `0x00422EA0` 끝 10바이트, E11 `PqRemoveRuneItem`(0x354D0658)을 EXE의 PqRemoveJewelItem 팩터리·처리기 별칭으로 등록, N15 시간 주기 기본값 70/10/30/10분·서버 현지 시각 기준. (추가 지시) 수신 루프 length mismatch 꼬리 `0x00762122`를 스텁으로 돌려 클라이언트 연결은 패킷만 버리고 계속 수신(서버 간 연결은 원래 동작), 로그인 래퍼가 `0x00627240` 뒤 PcDynamicP2PFreqPacket을 보냄, `login_extras`·`p2p_freq` 스위치 삭제. 시험: `build.cmd test` 통과 — 골든 2267, gs_tests 703, 주소표 11개 61곳(capstone 프롤로그 해독 26곳), `gs_image_test` 26(원본 GameServer.exe 이미지를 0x400000에 올려 DLL의 패치 31개를 실제 바이트에 적용하고, 프레임 디코더 2인자 전달·mismatch 꼬리·로그인 래퍼와 P2P 참조 계수·칸 조회를 실제 서버 코드로 실행). **실기로 남은 것**: 패치본 EXE + 0.3.0으로 GS 기동(분기표 패치 뒤 0x006D18A2 크래시 없음), 필드 입장 뒤 PqUpdatePlayEvent 처리와 5분 유지, 로그인 직후 opcode 0x5C7D0830(320바이트) 수신, 초기화 고리에서의 등록 로그(`reg: class 'PqRemoveRuneItem' registered`)와 룬 제거 요청 처리(검증 함수 `0x00486550`이 룬을 받아들이는지 미확인 — 거부하면 실패 응답 1), length mismatch 뒤 같은 연결의 다음 요청 처리, 목적지형 퀘스트(D03)·파티 미션(C18), 낮밤 전환(주기가 바뀜), AA의 type 126/127 로딩. 초기화 고리의 등록 자체는 서버의 STLport 맵이 필요해 이미지 시험에 넣지 못했다.

**2026-11-25: 재분석 대조 후 1단계 선행 수정(N04, A03) 완료, 미배치.** N04: `PqNewCharacter`의 42–47번 장비 슬롯 값이 0이 아니어도 요청을 받아들인다(앞 42개는 그대로 580 판독기로, 뒤 6개는 읽고 버림, 0이 아니면 `rc627_gs.log`에 슬롯 번호와 값 한 줄; 실제 지급은 `TODO(stage7: 48-slot)`). JS 원형과 `cases.tsv`는 그대로이고 차이는 `tests\golden\cases_native.tsv`에 둔다. A03: `PcPerfomanceLog` 통계 하위 구조 판독기 `0x00476670`(유일한 호출 `0x0041BBEC`)을 디투어해 580 필드 104바이트 뒤의 u32 2개를 읽고 버린다(스위치 `perf_log`, 기본 켬). `build.cmd test` 통과(골든 2267, gs_tests 335, 후킹 표 37곳), `dist\gs\rc627gs.dll` 0.2.1 로 갱신. 서버를 띄우지 않았고 `server\`에 배치하지 않았다: 실기(로그인 직후 `length mismatch` 없음, 캐릭터 생성)는 검증 담당 몫. `rc627.ini` 스위치는 문제 분리용이며 배포 기본은 전부 켬이다(`login_extras`와 미구현 자리표시 2개만 꺼짐).

사용자 지시로 대기 중: 다른 채팅의 Claude 재분석(`analysis-v2\` 추정, 사용자 확인 필요)이 끝나면 그 결과로 명세를 다시 대조한 뒤 이어간다.

## 현재 상태
- 서버·클라이언트 꺼짐. LocalDB `RC627H231127` 켜짐.
- `server\` 의 GameServer·RaceAgent·AuctionAgent 는 **임포트 패치본 + 0단계 빈 DLL**. 원본은 `native627\backup-original\`. 패치본으로 7종 기동과 기존 회귀 통과(실기 확인, `verify-20261124\native-stage0-boot.md`).
- 기존 시험 스크립트 5개가 EXE 해시 고정값으로 패치본을 거부한다 → `verify-20261124\nh.py` 래퍼로 우회 중. 정리 필요.
- DEV 폴더 무결성 레이블은 Medium 으로 복구됨. IDA DB: `%LOCALAPPDATA%\ray-re\db\*.i64`.

## 설치됨 (DB)
contract-fixes, stub-restore, gift-accept(구버전), auction-escrow/settlement, car-acquire, character-mgmt, enchant-conversion. 실기 통과: 경매 등록·구매, 선물 수락 3종, 우편 발송, 차량 획득(`verify-20261124\live-verify-3.md`).

## 작성만 되고 미설치 (서버 꺼진 상태에서 설치)
1. `install-recovery-gift-accept627.py` — 확장 선물 강제 로그아웃 수정(GetCarInventoryList, GetInventoryItem 분기 포함). 주의: `character-selection.sql` 을 다시 돌리면 되돌아간다.
2. `install-recovery-trade-personalshop627.py` — 새 테이블 4개. 딜 5개는 미구현 껍데기.
3. `install-recovery-guild-membership627.py` — 새 테이블 6개, EnterGame 수정 포함(로그인 경로, 주의).
4. `install-recovery-car-ext-rent627.py` — 새 테이블 RC627_CarExt.
5. `native627\sql\credential627.sql` — 설치 시 테스트 계정 외 계정은 비밀번호 설정 전까지 로그인 불가. 기존 테이블 열 추가 부분은 사용자 확인 필요.

## 네이티브 (native627)
- 0단계 완료·실기 확인. 1·2단계 `rc627gs.dll` 빌드·단위 시험 통과, **미배치**(`dist\gs\`).
- 다음: credential SQL 설치 → `dist\gs\rc627gs.dll` 배치 → Frida 없이 로그인·필드 입장 실기. 스톡 캐시 쓰기 함수(0x4AC6C0)가 실제 호출되는지 실기로 확인.
- 미룬 것: 플레이 이벤트 DB 기록, PcDynamicP2PFreqPacket.
- 아직 네이티브로 안 옮긴 것: packets627, trade(바이트 패치 — Frida 로는 0x438A93/0x4387B5 후킹 불가였다), auction, quest/cook/bingo/mail-gift/외형, RaceAgent(race627-agent.js 원형 있음, 실기 미검증), sweep 에서 나온 새 차이(McEvent, PcPerfomanceLog, PqNotifyMatchFee, PcRUNApplyCount/Prepare/Result, PcPartyMissionNpcState, PcGetCarUpgradeInfo, OcParamCar).

## 실기 미검증으로 남은 것
레이스 완주(RaceAgent 어댑터 없이는 결과 패킷에서 막힐 것으로 추론), 거래 완료, 미션, NPC 대화(반경 5m 안에서 Enter), 강화·변환, 쥬얼 제거, 캐릭터 삭제, 2클라 주행, 원본(패킹) 클라이언트 접속, 580 전용 클래스 96개 중 서버가 클라이언트에 보내는 것이 있는지.

## 사용자 결정 대기
- 변환 실패 시 장비 파괴 여부(현재 파괴 안 함), 레이스 500ms 미만 차단 로직(현재 로그만), 경매 판매 수수료 공제(현재 공제 안 함).
- 기존 테이블 구조 변경이 필요한 것: 창고 비밀번호 영구 저장, credential SQL 의 열 추가.
- 길드 기존 회원 1행(11204) UPDATE.

## 사용자 지적 사항 (잊지 말 것)
- 2026-11-25 **유나의 보너스 캡슐**: 사용자가 실제 클라이언트 창을 보여 줌(`specs-20261125\user-shots\bonus-capsule-ui.png`). 캡슐 점수 0, 실버·골드 캡슐 그림이 둘 다 "No Image". 창에 적힌 규칙(클라이언트 문구, 원본 규칙의 근거): 접속 20분마다 1점(채널 변경 시 접속 시간 리셋), 실버 캡슐 열기 1점·골드 캡슐 열기 5점, 하루 최대 10점, 매일 새벽 4시 초기화. 보상 — 실버: 레인 100~1,000,000 / 쥬얼 조각·룬의 원석·황금 키트 조각 / 업그레이드 공구 상자 / 보석·물약·향수. 골드: 레인 600~6,000,000 / 쥬얼 / 룬의 원석·황금 키트 조각 / 스페셜 칩 / 보석 조각·물약·향수. → 그림이 나오게 하고(캡슐 아이템 ID), 아이템 보상까지 이 표대로 구현할 것. 현재 DLL 은 레인 보상만 있음.
- 2026-11-25 **필드에 럭키레인이 없다**: 필드에서 럭키 레인(럭키 스팟/레인 이벤트)이 나오지 않는다. 원인 조사 후 구현할 것.
- 2026-11-25 레이스는 창 포커스가 없으면 클라이언트가 스스로 이탈한다(게임 규칙). 2클라 실기는 포커스 스푸핑 필요.
