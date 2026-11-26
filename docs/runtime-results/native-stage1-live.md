# native627 1단계 실기 검증 (2026-11-25 01:35-01:55)

판정: 실패. 배치된 rc627gs.dll 0.2.1(sha256 0e3eea2f...5555d)로는 GameServer 가 기동 직후 죽는다(0xC0000005, 덤프 생성). 원인은 두 가지다. (A) DLL 의 kFrameDecode 후킹 시그니처 오류(h_play.cpp:52,117-120) — 정적·실기 모두 확인. (B) Frida 외형 로더가 하던 장비 분기표 패치(0x4D5C10+125/126)를 네이티브가 대신하지 않아 작업 DB 로는 GameServer 가 못 뜬다 — 실기 확인(DLL 과 무관하게 0단계 DLL 로도 재현). (A)를 피하려고 play_event=0 으로 돌리면 서버는 뜨고 로그인·캐릭터 선택·필드 입장까지는 되지만, 입장 약 2.7초 뒤 서버가 연결을 끊어 로그인 화면으로 돌아간다(5분 유지 불가). 필드 유지·왕복·2클라·캐릭터 생성은 모두 판정 불가.

표기: 실기 확인 = 이번에 직접 서버 7종과 627 클라이언트를 띄워 본 것, 정적 확인 = 의사코드/디스어셈블에서 직접 읽음, 추론 = 위 둘로 연결한 것.

## 시험 조건 (중요: 요청 조건과 다른 점)
- 서버 프로세스에 Frida 주입 0. 서버 7종은 모두 probe-headless.launch (subprocess) 로 기동. arm-login627 등 어댑터는 실행하지 않았다. 클라이언트 쪽 Frida(관찰·구동)만 사용.
- 기존 probe-with-db 는 `catalog_needs_appearance_slots()` 가 참이면 GS/AA 를 kr-appearance-loader(frida spawn+attach)로 띄운다 — 이 DB 에서는 참(실기: True). 그래서 새 래퍼 `verify-20261125\nf.py`/`nf2.py` 가 메모리에서 이 검사를 거짓으로 돌리고 loader.launch 를 예외로 막는다(저장소 파일 무수정).
- GameServer 가 (B) 때문에 `server\GameServer\GameServer.exe`(패치본)로는 못 떠서, 마지막 시험은 `verify-20261125\GameServer-tp\`(server\GameServer 의 복사본, 로그·덤프 제외)의 GameServer.exe 로 했다. server\ 의 EXE 는 건드리지 않았다. 복사본 EXE 는 패치본(sha 7e8ab364...)에서 장비 분기표 2바이트(VA 0x4D5C10+125,+126: 07 07 -> 05 05, kr-appearance-loader.enable() 과 같은 값)만 다르다. 복사본 sha256 b31d1b0b2bd20a8cd82b15a56b0108e89cd7f8634cccc0163e28006a95a25047. 패치 스크립트 `tp_patch.py`. 복사본의 DLL 은 배치본과 같은 0.2.1.
- 외형 슬롯 후킹(enableslots, 0x47F990)과 레벨 범위 후킹(enableranges)은 적용하지 않았다(Frida 전용). 영향은 평가하지 않음.
- 마지막 시험은 복사본 폴더에 `rc627.ini` ([features] play_event=0)를 두고 했다. `server\GameServer\` 에는 ini 를 남기지 않았다.

## 판정표

| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| 1a | 7종 기동 + DLL 패치 적용 줄·실패 0·종료코드 | 실기 | 실패 | 배치본 그대로(play_event=1): GS 가 기동 1.8초 뒤 0xC0000005 로 종료, 덤프 `server\GameServer\GameServer_20261125_013655.dmp`. DLL 로그 "ready: 25 patches applied", detour 실패 줄 0, 종료코드는 0x627 아님(0xC0000005). `native-stage1-live-1\server-readiness.json` steps 마지막 `'GS': '0xC0000005'` |
| 1b | 위 원인 (A) kFrameDecode 후킹 | 정적+실기 | 결함 | 덤프 예외 주소 0x4024FE, 쓰기 대상 0xB4384C5E(쓰레기). GameServer 0x4024D0 은 `FrameDecode(serializer, void** out)` 2인자 cdecl: 0x4024DA `mov ecx,[ebp+8]`, 0x4024FB `mov edx,[ebp+0xC]`, 0x4024FE `mov [edx],eax`; 호출자 0x4022B2-0x4022BF 가 `push [ebp+0xC]; push [ebp+8]; call; add esp,8`. DLL `native627\src\gs\h_play.cpp:52` 는 `typedef int(__cdecl* FrameFn)(void* serializer)` 이고 :117-120 `hook_frame(void*)` 가 `g_frame(serializer)` 만 부른다 -> 원본 함수가 쓰레기 out 포인터에 쓴다. 같은 주소 0x4024FE 가 덤프 2개(013655, 복사본 014120)에서 나옴. play_event=0(이 후킹 미설치)로 바꾸면 이 크래시가 사라진다(1d) |
| 1c | 위 원인 (B) 장비 분기표 | 실기+정적 | 결함(네이티브 미구현) | 0단계 빈 DLL(smoke, sha 8620d0dd...)로도, ini 로 play_event=0 으로도 GS 가 약 9초 뒤 0xC0000005 / 주소 0x6D18A2(`mov dx,[ecx+0x16]`, ecx=NULL) — 덤프 013823, 013921. 0x4D5C10+124.. 가 패치본 EXE 에서 `05 07 07 07`(원본과 동일, `server\GameServer\GameServer.exe` 와 `native627\backup-original`)이고, 이 DB 는 type 126/127 아이템을 포함(`catalog_needs_appearance_slots()` True). 표 2바이트를 고친 복사본은 같은 지점에서 안 죽음(1d). 이 분기표 패치는 DESIGN.md 4단계 몫으로 미구현 |
| 1d | 복사본 GS + play_event=0 기동 | 실기 | 통과(제한적) | `native-stage1-live-5`: "GameServer first packet verified", 7종 생존, 종료 시 `unexpected_exits {}`. DLL 로그 "ready: 20 patches applied" + WARNING(스위치 꺼짐). 이 상태에서만 이하 항목을 시험 |
| 2a | 로그인 -> 캐릭터 목록(V07), PrUserLogin | 실기 | 통과(play_event=0 한정) | 클라이언트 `native-stage1-client-1\client-a.ndjson`: native_login_result success true(15.83s), ReadUserLogin time_phase 3, ReadSelectCharacter. DB: sys.dm_exec_procedure_stats 에 Login, InitFromAS, GetCharacterList, EnterGame, GetCharacterInfo 실행(InitFromGS 는 없음). 비밀번호 경로(InitFromAS)로 로그인됨. ReadStockCarDef 196건/로그인 파싱 성공(클라 예외 0) |
| 2b | GS 로그 `length mismatch` 0, PcPerfomanceLog | 실기 | 통과(play_event=0 한정) | 복사본 GS 로그 전체(sysinfo, user, workmanager, rc627_gs 등) 검색: `length mismatch` 0건. DLL 로그 "adapt login: converted 204 -> 126 bytes". PcPerfomanceLog 가 로그인 직후 한 번 처리됐는지를 직접 보여 주는 줄은 없음(로그 없음) — 다만 mismatch 로 인한 끊김은 없었음 |
| 2c | `decode packet[...] failed` 0 | 실기 | 실패 | `verify-20261125\GameServer-tp\log\workmanager_0001.log`: `decode packet[3b6606bc] failed 172.23.192.1, 61643`(20261125-014452), 같은 줄 014723(포트 56994). 3b6606bc = kOpPlayEventRequest(gs.h:35). 이 줄은 play_event=0 시험에서 클라이언트가 PqUpdatePlayEvent 를 보낼 때마다 나왔다. 해당 후킹이 켜져 있으면 (A) 때문에 시험 자체가 불가 |
| 3a | 캐릭터 선택 -> 필드 입장 | 실기 | 통과(play_event=0 한정) | 클라 ReadEnterField field_words [0,1,32895], CharacterInfo_spawn xyz [-5,5,21], car_placement_result terrain true. WriteChangeStage(FieldGameStage) -> ReadChangeStage -> ReadEnterField. DLL 로그 "adapt change_stage: converted 104 -> 36 bytes" |
| 3b | 입장 후 로그인 화면 복귀 없음, 5분 유지(V09·V12) | 실기 | 실패 | 3회 모두(client-1/2/3) 필드 입장 약 1초 뒤 클라이언트가 PqUpdatePlayEvent(0x430793) 호출(`playevent_fn`, client-2 18.34s, client-3 18.43s), 약 1.8-2초 뒤(입장 후 2.6-2.8초) 연결이 끊기고 `login_stage 4,5,6,7` 로 로그인 화면 복귀(client-1 20.02s, client-2 20.15s, client-3 20.35s, 각각 local_socket_connect 2180 재접속 동반). 서버 `user_0001.log`: `AbnormalClose ... WiTcpCommunicator.cpp(521) cid=12579` 3건(014452, 014723, 014849), 직전 `decode packet[3b6606bc] failed`. 5분 유지 불가 |
| 3c | PcAddNpc 뒤 연결 유지(V10) | 실기 | 미검증 | 위 끊김 때문에 판정할 수 없음. 클라이언트에서 PcAddNpc 처리 이벤트(관찰기 spawn_only)를 못 봄 |
| 4 | 마을<->필드 PqChangeStage 왕복(V08) | 실기 | 미검증 | 필드 입장 직후 FieldGameStage 변경 1회(변환 로그 있음)만 확인. 클라이언트의 StageEx 갱신 함수(0x7247BD)가 입장 약 2.8초 뒤에야 호출되는데 그 전에 연결이 끊김(client-3: 입장 0.8초 뒤 Town, 1.9초 뒤 Field 요청을 걸었으나 stage_request_injected 는 FieldGameStage 1건, 20.349s, 이미 로그인 복귀 중). Town 왕복 불가 |
| 5a | 로그인 응답 시간 바이트(V62) | 실기 | 통과 | 클라 ReadUserLogin time_phase 3, ApplyTimeEnvironment phase 3, ReadTimeChange phase 3 prior 3(client-1). DLL "time change queued: phase 3" |
| 5b | 채널 목록 timeEnvironment(V84) | 실기 | 통과 | DLL "channel time: phase 3, list 192 -> 211 bytes"; 클라 CreateChannelTimeIcon phase 3 crop [63,0,79,16] |
| 5c | 낮/밤 전환 PcUpdateTimeChange 수신 | 실기 | 미검증 | 주기가 1500/300/1500/300초이고 필드 유지가 안 되어 전환을 보지 못함 |
| 6 | 스톡 캐시(0x004AC6C0 대체 호출, V17) | 실기 | 부분 | detour 설치는 로그에 있음("detour ok kStockCarDefWrite @0x004AC6C0"). 대체 함수 호출을 알리는 DLL 로그 줄은 없다(h_wire.cpp:161-165 hook_stockwrite 는 로그를 안 남김) — 호출 직접 확인 불가. 클라이언트는 로그인마다 ReadStockCarDef 196건을 오류 없이 읽음. 상점 데이터(캐시 08) 수신 여부는 못 봄(상점 화면 미조작) |
| 7 | 2클라(testuser, testuserkr) 동시 접속 채팅 | 실기 | 미실시 | 1클라도 입장 후 2.7초 뒤 끊겨 의미 없음 |
| 8 | 캐릭터 생성(PqNewCharacter) | 실기 | 미실시 | 두 테스트 계정은 슬롯이 차 있고(캐릭터 12579, 12585) 되돌릴 수 없어 시도 안 함. N04 의 슬롯 42-47 처리도 시험 못 함 |
| 9 | 새 .dmp 없음 | 실기 | 실패 | 새 덤프 4개: `server\GameServer\GameServer_20261125_013655.dmp`(0x4024FE, 배치본 DLL 기본값), `..._013823.dmp`(0x6D18A2, play_event=0), `..._013921.dmp`(0x6D18A2, 0단계 DLL), `verify-20261125\GameServer-tp\GameServer_20261125_014120.dmp`(0x4024FE, 분기표 패치+기본값). 시작 전 목록 `verify-20261125\dmp-before.txt`(5개) |
| 보 | 로그인 응답 `login route` 줄 | 실기 | 관찰 | DLL 의 login 후킹 로그("login route: PcDynamicP2PFreqPacket ...", 첫 3회 항상 기록)가 한 번도 없었다. 그런데 DB 에는 InitFromAS 실행이 있다 -> slot 27 래퍼(hook_login_route, h_wire.cpp)가 호출됐는지는 이 로그로 확인 불가. 원인 미확인 |

## 원인 분석
- (A) 확정(정적 확인 + 실기 확인). `hook_frame` 이 원본 2인자 중 두 번째(출력 포인터)를 전달하지 않는다. play_event 후킹이 켜져 있는 한(기본값) 첫 프레임 디코드에서 GS 가 죽는다. 고치려면 FrameFn 을 `int(__cdecl*)(void* serializer, void** out)` 로 하고 두 인자를 넘겨야 한다(소스 수정은 하지 않음). 단위 시험(`gs_tests`)은 이 호출 규약을 못 잡은 것으로 보인다(추론).
- (B) 확정(실기 확인: 표 패치 유무로 크래시 유무가 갈림). Frida 에 의존하는 `kr-appearance-loader.py` 의 `enable()` 이 하는 분기표 패치가 네이티브 쪽 계획에서 4단계로 미뤄져 있어, 1단계 DLL + 패치본 EXE 만으로는 이 작업 DB 에서 GS 가 시작하지 못한다. 목표(Frida 없이 EXE 만 켜면 동작)에 대한 선행 결함이다. 최소한 분기표 2바이트(및 GS 의 슬롯 조회 0x47F990, AuctionAgent 의 같은 표 0x4726A0+...)는 정적 패치로 옮겨야 한다. AuctionAgent 는 이번에 기동은 됐지만 표를 안 고친 AA 가 type 126/127 에서 어떻게 되는지는 평가하지 못했다(미검증).
- (C) play_event=0 일 때의 끊김은 설계된 결과로 보인다: 서버가 627 전용 스탬프 0x3B6606BC 를 못 풀어 `decode packet failed` 후 연결을 닫는다(workmanager 로그 + user_0001 AbnormalClose, 둘 다 실기 확인). 즉 play_event 후킹이 필수이고, (A) 가 고쳐지기 전에는 필드 유지가 불가능하다. play_event=1 이 고쳐졌을 때 h_play.cpp 의 나머지 경로(kPacketByStamp 의 반환 주소 0x4024FB 비교, kHandlePacket)는 이번에 실행되지 못했다 -> 미검증.

## 실행한 명령 (Git Bash, 샌드박스 해제)
```
# LocalDB 인스턴스 RC627H231127 가 꺼져 있었음 -> 내가 시작
sqllocaldb start RC627H231127          # pipe 가 LOCALDB#B70391A0 -> LOCALDB#9F019A50 으로 바뀜
python verify-20261125\setpipe.py "LOCALDB#9F019A50"   # sql-pipe.txt 갱신(원본 verify-20261125\sql-pipe.txt.orig)
python verify-20261125\dbcheck.py       # 자격 행 확인: 변경 없이 통과(아래)
# 시험 1: 배치본 EXE + 배치본 DLL (Frida 로더 우회)
python verify-20261125\nf.py native-stage1-live-1 --with-sql-relay --keep-server      # GS 0xC0000005
# 시험 2: server\GameServer\rc627.ini 에 play_event=0 (끝나고 삭제)       -> native-stage1-live-2, GS 0xC0000005 (0x6D18A2)
# 시험 3: 0단계 DLL 로 교체(끝나고 0.2.1 로 복원)                             -> native-stage1-live-3, GS 0xC0000005 (0x6D18A2)
# 시험 4: 분기표 패치 복사본 GS (nf2.py), 기본값                                -> native-stage1-live-4, GS 0xC0000005 (0x4024FE)
python verify-20261125\nf2.py native-stage1-live-5 --with-sql-relay --keep-server      # 복사본 GS + 복사본 ini play_event=0 : 기동 성공
python verify-20261125\client-run.py native-stage1-live-5 native-stage1-client-1 --hold 330 --stage   # 입장 후 끊김 확인 후 중단(PID 종료)
python verify-20261125\client-run.py native-stage1-live-5 native-stage1-client-2 --hold 40
ST1=0.8 ST2=1.9 python verify-20261125\client-run.py native-stage1-live-5 native-stage1-client-3 --hold 12 --stage
touch native-stage1-live-5\stop        # 정상 종료, unexpected_exits {}
```
환경: PYTHONPATH 에 frida-env, raycity-stack 의 site-packages(클라이언트 구동용). 서버 프로세스에는 attach 하지 않음.

## DB 상태
- 자격 행: GlobalAccount.dbo.RC627_TestCredential 에 testuser(42576)·testuserkr(42577)의 KrSalt/KrVerifier 가 이미 16/32 바이트로 있고, InitFromAS 에 KrVerifier 조건이 이미 들어 있으며, 두 계정의 md5 경로가 (0, id, 5) 로 통과·잘못된 값 거부. UPDATE 불필요 -> 하지 않음.
- 내가 쓴 행: 없음(의도적 쓰기 0). 부수 효과: dbcheck 가 InitFromAS 를 2회 호출, 클라이언트 3회 로그인이 Login/InitFromAS/EnterGame/GetBonusTime/GetLoginEvent 등을 실행(서버가 평소 하는 세션·로그인 기록, 계정·캐릭터 데이터 변경 아님으로 보이나 행 단위로 대조하지는 않았다).
- 캐릭터 슬롯, 테스트 계정 비밀번호 무변경.

## 남긴 것·정리
- 서버·클라이언트·릴레이 프로세스: 모두 종료 확인(tasklist 에 CenterServer/GameServer/Agent/Raycity/python 없음). 시험 중 내가 강제 종료한 것은 내 client-run.py(PID 11144)와 내 Raycity.exe(19212) 뿐.
- LocalDB 인스턴스 RC627H231127 는 내가 시작했다. 그대로 두었다(유휴 시 자동 종료). sqlservr 는 건드리지 않음.
- `sql-pipe.txt`: 새 LocalDB pipe 이름으로 갱신됨(백업 `verify-20261125\sql-pipe.txt.orig`). 이후 인스턴스가 재시작되면 다시 바뀐다.
- `server\GameServer\rc627gs.dll`: 시험 3 에서 0단계 DLL 로 바꿨다가 고정 사본(`native627\dist\pinned-0.2.1`)으로 복원, sha256 0e3eea2f71f2e9176635f5019fa71bc90d585b4bffef1082a30546d743f5555d 재확인. `server\GameServer\rc627.ini` 없음(삭제 확인). `server\` 의 EXE 무수정.
- 새 덤프 3개가 `server\GameServer\` 에 남아 있다(위 9번). 지우지 않았다.
- `server\GameServer\log\` 에 시험 1-3 의 줄이 추가됨(rc627_gs.log 포함).
- 시험 폴더(WORK 아래): native-stage1-live-2/-3/-4/-5, native-stage1-client-1/-2/-3 (live-1 은 첫 실패 후 다시 만들어 live-1 로 재사용됨). 복사본 GS: `verify-20261125\GameServer-tp\`(8MB, 덤프 1개 포함).
- 새 스크립트(모두 verify-20261125): nf.py, nf2.py, tp_patch.py, client-run.py, stage-scn.js, setpipe.py, dbcheck.py, procstats.py, ini-playevent0.ini.

## 호출자에게
1. `h_play.cpp` 의 FrameFn 을 2인자로 고친 뒤(out 포인터 전달) 다시 시험이 필요하다. 이 결함이 고쳐지기 전에는 필드 유지(V09·V12), V10, V08 은 판정할 수 없다.
2. 분기표 패치(0x4D5C10+125/126)와 슬롯 조회(0x47F990)·레벨 범위 후킹을 정적 패치/DLL 로 옮기지 않으면 Frida 없이는 GS 가 뜨지 않는다. 임시로 이번처럼 복사본으로 시험할 수 있으며, `verify-20261125\nf2.py` 가 재사용 가능하다(GS 경로를 복사본으로 돌림).
3. 재시험 시 래퍼: `python verify-20261125\nf2.py <폴더> --with-sql-relay --keep-server`, 클라이언트: `python verify-20261125\client-run.py <서버폴더> <출력폴더> --hold 330 --stage` (ST1/ST2 환경변수로 stage 요청 시각 조절).
