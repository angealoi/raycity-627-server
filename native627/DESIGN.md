# native627 — 580 서버 EXE의 627 전용 영구 개조 설계 (2026-11-24)

목표: Frida 없이 서버 EXE만 켜면 원본 627 KR 클라이언트가 동작한다. 580 클라이언트 호환은 버린다. 원본(`580server/`, `raycity-627-server/server/`)은 보존하고 `WORK\server\` 복사본만 고친다.
표기: `[정]` 정적 확인, `[추]` 추론, `[미]` 미확인.

## 결정

1. **방식: 프로세스별 네이티브 DLL + EXE 임포트 한 줄 추가.** `rc627gs.dll`(GameServer), `rc627ra.dll`(RaceAgent), `rc627aa.dll`(AuctionAgent). 모든 변환과 바이트 패치는 DLL이 로드 시(DllMain, EXE 진입점 전, 단일 스레드) 메모리에 적용한다. 기대 바이트가 다르면 기동을 중단한다. EXE 파일의 변경은 새 섹션 `.rc627`과 임포트 디렉터리 포인터뿐이다.
2. **런처: `rc627server.exe` 하나가 7개 프로세스를 띄우고 감시한다.** 7개를 한 프로세스로 합치지는 않는다(전부 ImageBase 0x400000 고정, 각자 TLS·cwd·싱글턴·창 클래스 [정]).
3. **로그인: 게임 내 ID/비밀번호 폼을 정식 경로로.** `ClientTcpCommunicator` vtable 0x8EA9A4 슬롯 27(0x554B20)을 0x627240(`InitFromAS` 경로)으로 돌리는 데이터 패치. DB에는 계정별 salt + verifier. 테스트 계정 전용 우회(`localTestUsers`, `RC627_TestCredential`, arm 때마다의 ALTER)는 제거한다.
4. **Frida JS는 규칙의 원형.** 각 변환은 JS와 같은 입력에 같은 바이트를 내는지 골든 비교로 확인한 뒤 옮긴다. 병행 중에는 한 기능을 한쪽만 잡는다(DLL 기능을 켜면 arm 에 `--no-<x>-compat`).

## PE 특성 (복사본 직접 파싱 [정])

- 7종 모두 링커 8.0(VS2005), ImageBase 0x400000, DllCharacteristics 0(ASLR·NX 없음), 재배치 있음, bound import·인증서 없음, TLS 디렉터리 있음.
- GameServer: 섹션 7개, 섹션 헤더 5개 추가 여유, `.text` 코드 케이브 0xED 바이트뿐(→ 새 섹션 필요), 임포트 기술자 18개(RVA 0x547F18, 뒤에 데이터가 이어져 제자리 확장 불가), Load Config 없음(SafeSEH 표 없음).
- RaceAgent: 임포트 16개(RVA 0x3D4B68), FileAlignment 0x1000.
- 훅 대상 프롤로그(GS 66개 + RA 4개)는 모두 `55 8B EC` 뒤 위치 독립 명령이라 5바이트 JMP 디투어가 성립한다.

## 폴더

```
WORK\native627\
  src\common\  hook.cpp(5바이트 디투어 + 기대 바이트 검사), stream.h(서버 직렬화 스트림 접근), log.cpp(UTF-8), ini.cpp
  src\codec\   Win32 비의존 순수 변환 함수 (단위 시험 대상)
  src\gs\ src\ra\ src\aa\
  tests\       codec_tests.cpp, golden\
  tools\       pe_add_import.py, verify_patch.py
  sql\  launcher\  patched\(패치된 EXE와 원본·패치본 sha256)
```

빌드: `TOOLS\msvc\setup_x86.bat` 후 `cl /nologo /LD /MT /O2 /EHa /W4 /Zi ... /link /DEF:... /SAFESEH`. 정적 CRT. DLL과 EXE 사이에서 new/delete 교차 금지 — 서버 객체는 서버 함수로만 만들고 해제한다.

`pe_add_import.py` 요구사항: 입력 해시가 기대값일 때만 동작, 출력은 새 경로. 새 섹션 `.rc627`(RW)을 `.reloc` 뒤에 추가해 기존 기술자 N개 + 새 1개 + 종결, ILT/IAT, 이름을 넣는다. 데이터 디렉터리 [1]만 고치고 [12](IAT)와 기존 FirstThunk는 그대로. SizeOfImage·NumberOfSections 갱신, CheckSum 재계산. FileAlignment 0x200/0x1000 지원. 헤더 여유 없으면 실패. 이미 패치된 파일 감지. `--verify`는 원본과 섹션 단위 비교로 추가 섹션·헤더 필드 외 차이 0 확인.

## 이식 대상 (원형 파일 → 네이티브)

GameServer:
- 연결 문맥: login627-server.js 의 0x761AE0(수신), 0x7626A0(송신) → 래퍼 + TLS 스택. "클라이언트 연결인가"(vtable 0x8EA9A4) 판별은 유지(서버 간에도 흐르는 클래스가 있다).
- 수신 정규화 공용 `adapt_incoming(reader, normalize)`: Login(0x41D250), NewCharacter(0x41F160), BuyCar(0x43F080), QqReward(0x433260), ChangeStage(0x43B630), AcquireCar(0x43F3A0), GiftCar(0x43F7F0), MqAccept(0x429030), 경매 등록(0x4E09D0), 거래 4종(0x4472F0, 0x44D110, 0x438350, 0x4143D0), 미구현분 McEvent(0x42A5F0), PcPerfomanceLog(0x41BB40), PqNotifyMatchFee(0x40B3A0).
- 송신 덧붙이기 공용 `append_after(writer, emit)`: QuestInfo(0x49F960), PrUserLogin(0x41E1E0), MrMakeMission(0x4232C0), McObjectiveSuccess(0x4296C0), MrSuccess(0x429E60), PcNotifyRaceResult(0x40BAA0), DestinationItem(0x775A30), McEvent 쓰기(0x42A7D0), PcRUNApplyCount(0x45C6D0, 위치 대조 필요 [미]).
- 함수 대체: MrAccept(0x4292A0), 미션 멤버 원소(0x494590), PrAcquireCar/MrMakeMissionFail(0x45F1A0, vtable 검사), PcAddNpc(0x417740 + 0x415DE0).
- 바이트 패치: 거래 토큰 3곳(0x598B5C/0x598D1D/0x598EFD `74 36→EB 36`), nonce 2곳(0x438A93/0x4387B5 `FF D0→58 90`), 장비 분기표, 0x40289D 호출 교체(opcode 선택기: 시간 변경 0x40FE06EB, 플레이 이벤트 2종, 쥬얼 제거 0x8DB194→0x2367052E).
- 경매 수수료: 0x59F3B4 호출 교체로 KR 공식 `max(price/100,300)` 수용.
- 시간대: 0x566870 타이머 등(time-change627-server.js), 시계는 시스템 시각, 주기는 ini.
- 스톡 캐시: StockCarDef 쓰기 0x4AC6C0 을 대체해 서버가 처음부터 장비 슬롯 48개를 쓰게 한다 [추: 캐시 8 생성 경로에서 실제로 불리는지 확인 필요]. Python 변환본과 바이트 비교.
- 채널 목록 `timeEnvironment`: 목록 트리 생성 지점에서 속성 추가 [미], 안 되면 miniz + repack 이식.
- 플레이 이벤트 DB: 서버 자체 DB 계층(0x764010, 0x763A30/0x763C20/0x763A80, 실행 0x551300)으로 프로시저 호출 [미], 예비안 DLL 안 ODBC.
- 게임 로직: quest627-bind, cook627-lookup, bingo/mail-gift 소유 검사(프로시저로 옮길 수 있으면 훅 삭제), kr-appearance-options/loader.
RaceAgent: race627-agent.js 의 0x6954F0(연결 판별), 0x4CBBC0, 0x510B50, 0x428C50.
AuctionAgent: 외형 타입 126/127 로더 패치(kr-appearance-loader.py).
CenterServer·ChatAgent·MessengerAgent·TrafficAgent: EXE 수정 없음(패킷 차이 0 [정]).

파이썬 런타임 의존 제거: 자격 증명 준비 → 1회 SQL 설치. 스톡 캐시·채널 목록 → DLL. 시간 주기 → `rc627.ini`. 로그 → `log\rc627_*.log`(UTF-8). SQL 중계 → 고정 TCP 포트 SQL Server 권장, LocalDB 유지 시 런처가 중계 내장.

## 단계

| 단계 | 내용 | 완료 기준 |
| --- | --- | --- |
| 0 | 임포트 패치 도구 + 빈 DLL(로그만) | 패치본 7종 기동, 포트 열림, 기존 Frida 회귀 통과 |
| 1 | 연결 문맥, 로그인 3종, 로그인 경로, 플레이 이벤트 최소판, 자격 증명 SQL | Frida 없이 로그인·생성·선택·필드 입장·5분 유지 |
| 2 | 필드 필수(NPC, QuestInfo, 시간, opcode 선택기, ChangeStage, BuyCar, QqReward, 스톡 캐시, 채널 목록, 플레이 이벤트 DB) | arm 없이 주행·낮밤·마을 왕복·상점 |
| 3 | packets627, trade, auction, sweep 미구현분 | 기존 verify-live 통과, length mismatch 0 |
| 4 | 게임 로직(quest bind, cook, bingo, mail/gift, 외형 GS+AA) | verify-kr-*-native 통과 |
| 5 | RaceAgent | 레이스 완주 결과 화면 |
| 6 | 런처·설정·DB 정리 | `rc627server.exe` 하나로 기동·종료, Python·Frida 0 |
| 7 | 클라이언트 측 최소 조치 | 원본 `Raycity.exe` 접속 |
| 8 | QoL | 항목별 |

## 위험과 초기 확인

1. 임포트 패치본이 그대로 뜨는가(자체 무결성 검사, Center의 imageName 검사 [미]) → 0단계에서 훅 0개 DLL로 확인.
2. 예외 경로와 스레드 가정(판독기 예외 0xE0001103 이 래퍼를 통과할 때 복원, length mismatch 뒤 수신 지속 여부 [미]) → 1단계 직후 잘린 PqUserLogin, 비0 꼬리 QqReward 주입.
3. Python 코덱의 네이티브 대체가 같은 바이트를 내는가 → 구현 전 호출 여부 확인 + 바이트 비교.

## 원본 627 클라이언트

- "원본 EXE 파일 무수정"은 가능, "클라이언트 측 조치 0"은 불가.
- GameGuard: `CNProtect::Initialize` 실패 시 0x4DA719 에서 종료, 성공 플래그 0x118AEB9 [정]. 서비스가 끝난 GameGuard 가 스스로 초기화될 가능성은 낮다 [추]. 최소 조치: 런처가 일시 정지로 띄워 플래그 1바이트를 메모리에 기록(기존 rc627loader 방식, 파일 교체 없음).
- 실행 인수 2개(argc==3, 파서 0x59D6C4): 런처가 공급.
- 서버 주소: `Raycity.0m` 설정 파일 교체(EXE 아님). hosts 우회 가능 여부 [미].
- 원본 패킹 EXE로 로그인까지 간 실기는 아직 없다 [미].

## QoL 후보 (필수 뒤, 가치/비용 순)

계정 생성·비밀번호 변경 도구 → 단일 설정 파일과 기동 전 점검 → 일반 SQL Server 지원과 DB 설치 러너 일원화 → 0xC0000409 추적(미처리 예외 필터 + 미니덤프) → 로그 UTF-8 → 관리 명령 → 하드코딩 ID를 표로.
