# rc627server.exe — 서버 7종 통합 런처 (2026-11-25)

**상태 요약: 실제 서버 7종을 이 런처로 띄운 적은 없다.** 만드는 동안 `WORK\server\` 는 실기 검증자가 쓰고 있었다. 실제 서버 트리에 대해 실행한 것은 읽기 전용인 `--check` 와 `--status` 뿐이고, 기동·감시·종료 흐름은 가짜 서버 프로세스 7개로만 돌렸다. 627 클라이언트로 본 것(실기 확인)은 없다.

표기: `정적 확인` 원본(파이썬·설정·SQL)을 읽어 맞춤 / `단위 시험` launcher_tests.exe / `가짜 서버 실행` e2e_fake.ps1 또는 손으로 같은 구성 실행 / `실 DB 읽기` 공유 LocalDB 에 읽기만 / `미확인`.

## 1. 파일

| 경로 (`WORK\native627\` 아래) | 내용 |
| --- | --- |
| `dist\launcher\rc627server.exe` | 런처. x86, 정적 CRT, Windows 기본 DLL 외 의존 없음(ODBC 는 Windows 기본 `SQL Server` 드라이버). sha256 `3F224EAA19A39E017315BC8BFBDF39522FC6AD5470DA2DC0E64599382A466AFA` |
| `dist\launcher\rc627server.ini.sample` | 설정 견본(항목마다 한국어 설명) |
| `build_launcher.cmd` | 빌드. `build_launcher.cmd test` 는 단위 시험과 가짜 서버 시험(DB 없이)까지 돈다. `build\bin-launcher\`, `build\obj-launcher\` 만 쓴다 |
| `launcher\main.cpp` | 명령, 기동 전 점검, 기동·감시·종료 |
| `launcher\relay.*` | TCP ↔ 명명된 파이프 바이트 중계 |
| `launcher\config.*`, `status.*` | 설정·서버 XML 읽기, 모듈 표와 상태 판정(Win32 비의존, 시험 대상) |
| `launcher\util.*`, `db.*` | 콘솔·로그, PE 임포트, TCP 표, 프로세스·Job Object, ODBC, `sqllocaldb` |
| `launcher\tests\launcher_tests.cpp` | 단위 시험 142개 검사 |
| `launcher\tests\e2e_fake.ps1`, `fake_server.cpp`, `fake_dll.cpp` | 가짜 서버 7개로 런처 전체 흐름을 돌리는 시험 45개 검사(포트 32080번대, 중계 14431) |

`native627\src\`, `build.cmd`, 서버 EXE·DLL·설정, DB 는 건드리지 않았다.

## 2. 사용법

```
rc627server.exe [--config <ini>]                    점검 → 기동 → 감시. Ctrl+C / 창 닫기 / stop 파일로 종료
rc627server.exe --check                             기동 전 점검만(아무것도 띄우거나 바꾸지 않음)
rc627server.exe --status                            모듈별 PID·포트·상태(누가 띄웠든 EXE 경로로 찾는다)
rc627server.exe --stop                              실행 중인 런처에 정지 요청(stop 파일 생성 후 종료까지 대기)
rc627server.exe --account add <id> <password>       로그인 계정 등록
rc627server.exe --account passwd <id> <password>    비밀번호 변경
        (둘 다 --dry-run 을 붙이면 같은 SQL 을 실행한 뒤 롤백)
```

설정 파일은 실행 파일 옆의 `rc627server.ini`(없으면 견본을 복사하라고 알리고 끝난다). 상대 경로는 ini 가 있는 폴더 기준.

종료 코드: 실행 `0` 정지 요청으로 종료 / `1` 설정 오류·이미 실행 중 / `2` 점검 실패(아무것도 안 띄움) / `3` 기동 실패 / `4` 서버가 죽어 정지. `--check` 는 오류가 있으면 1, `--status` 는 7종 모두 준비됨이면 0.

### 설정 항목 (`rc627server.ini`, UTF-8, 주석은 줄 전체가 `;` `#`)

| 절 | 키 | 기본값 | 뜻 |
| --- | --- | --- | --- |
| server | root | `.` | `CenterServer\`, `GameServer\`, `Agent\...` 가 있는 폴더 |
| | show_windows | 0 | 1 이면 서버 상태 창을 보인다 |
| db | mode | localdb | `localdb`: 인스턴스 자동 시작 + 내장 중계. `tcp`: 일반 SQL Server 직결(중계 없음) |
| | localdb_instance | RC627H231127 | |
| | relay_listen / relay_port | 127.0.0.1 / 14330 | 서버가 붙는 주소. `CenterServer\config.xml` 의 `ip='tcp:127.0.0.1,14330'` 과 같아야 한다(다르면 점검 오류) |
| | odbc_driver | SQL Server | |
| | admin_server, admin_auth, admin_user, admin_password | 빈 값 / windows | tcp 모드에서 런처 자신의 접속(직접 접속 점검, `--account`). localdb 모드는 파이프 + Windows 인증 |
| | check | 1 | 0 이면 DB 점검 생략 |
| | procedures | 10개(견본 참고) | 있어야 하는 프로시저 `DB.스키마.이름` 목록 |
| start | center_timeout | 30 | CenterServer 두 포트 대기(초) |
| | ready_timeout | 90 | 나머지 6종 대기(초) |
| | gs_first_packet | 1 | GameServer 첫 패킷 확인 |
| | strict_agents | 0 | 1 이면 에이전트가 늦어도 기동 실패 |
| watch | on_exit | stop | `stop`: 하나가 죽으면 전부 끝내고 종료. `restart`: 전부 끝내고 전체 재기동 |
| | restart_max / restart_delay / restart_reset | 3 / 5 / 600 | 재시작 한도, 대기(초), 이만큼 돌면 횟수 초기화(초) |
| | stop_file | stop | 이 파일이 생기면 종료 |
| log | dir | log | `rc627_launcher.log`(UTF-8), `rc627_launcher.state`, `children\<모듈>.stdout.log / .stderr.log` |

DB 계정·비밀번호는 ini 에 다시 적지 않는다. 런처가 `CenterServer\config.xml` 의 `<slaveNote>` 에서 읽어 서버와 같은 값으로 접속을 확인한다.

## 3. 기동 전 점검이 보는 것

1. 폴더 구조: 7종의 폴더, EXE, `config.xml`, `CenterServer\info_server.xml`.
2. EXE·DLL 짝: EXE 의 임포트 표를 직접 읽는다. `rc627*.dll` 을 가져오는데 그 파일이 옆에 없으면 오류(그대로 켜면 0xC0000135). GameServer·RaceAgent·AuctionAgent 가 `rc627*.dll` 을 가져오지 않으면 "패치되지 않은 원본 EXE" 오류, Chat·Messenger·Traffic 은 경고, CenterServer 는 묻지 않는다. `msvcr80.dll` 은 WinSxS 에 VC80 CRT 가 있는지로 본다.
3. 에이전트 `config.xml` 의 center 포트(GS = `<host port>`, 나머지 = +1)가 다르면 경고. 근거: `startup.md` 1절 3항.
4. 이미 떠 있는 서버 EXE(전체 경로 일치), 필요한 포트(center 2개, `info_server.xml` 의 6개, 중계 포트)를 쓰는 다른 프로세스(PID·이미지 경로 표시).
5. DB: LocalDB 인스턴스 상태(실행 때는 자동 시작, `--check` 는 시작하지 않고 경고), 런처 자신의 직접 접속, **서버 계정으로 중계를 거친 접속**을 DB 7개 각각, 프로시저 존재, `RC627_TestCredential.KrVerifier` 열과 `InitFromAS` 의 비밀번호 검사.
   `--check` 는 설정된 중계 포트 대신 임시 포트에 중계를 열어 확인한다(실행 중인 스택의 14330 과 겹치지 않게).

## 4. 기동 순서와 준비 판정 — 근거

| 단계 | 런처 | 근거 |
| --- | --- | --- |
| 중계 | `127.0.0.1:relay_port` 를 열고 `sqllocaldb info` 가 준 파이프로 넘긴다 | `local-sql-relay.py`(정적 확인) |
| CenterServer | 먼저 기동, 자기 PID 가 `<host port>` 와 +1 을 열 때까지 대기 | `probe-with-db.py` 100~106행, `startup.md` 1절(다른 6종은 CenterHello 뒤에야 DB 초기화) |
| 나머지 | GS, AA, CA, MA, RA, TA 순으로 연달아 기동 | `probe-with-db.py` 114행 |
| 준비 | 모듈 PID 가 자기 포트를 열면 준비됨. 포트는 `info_server.xml` 에서 읽는다(현재 GS 2180, TA 2181, CA 2182, MA 2183, RA 2184, AA 2185) | 포트 대응은 `native-stage5-live-2\server-readiness.json` 의 PID별 리스너와 일치(정적 확인). 파이썬은 GS 2180 만 본다 |
| 첫 패킷 | GS 리스너에 한 번 접속해 받은 바이트 4~7 이 `0B 05 1A 22` | `probe-with-db.py` 152행(`--keep-server`) |

리스너 판정은 `GetExtendedTcpTable` 의 상태 LISTEN 또는 "상태 0 + 상대 없음"(`probe-headless.py` 의 BOUND)이다. 실제 서버의 리스너는 뒤쪽 형태로 보인다.

프로세스 시작 방식은 `probe-headless.py launch()` 와 같다: 인자 없음, 현재 폴더 = EXE 폴더, 창 숨김, `CREATE_NO_WINDOW`, 환경 상속. 다른 점은 5절.

종료 코드 해석: `0x627` DLL 패치 실패, `0xC0000135` DLL 없음, `0xC0000005 / 0xC0000409 / 0xC…` 크래시, `1` 강제 종료. 죽은 모듈에 대해 `<EXE 폴더>\log\rc627_<xx>.log` 마지막 줄, 최신 `main_*.log`(UTF-16) 마지막 줄, stderr 마지막 줄을 함께 보인다. `0x627` 과 `0xC0000135` 는 `on_exit=restart` 여도 재시작하지 않는다. 기동 중 실패도 재시작하지 않는다.

종료 절차: 기동 역순으로 `TerminateProcess`, 각각 8초 대기, 중계 정지(`probe-with-db.py` 167~174행과 같다). 추가로 모든 자식이 `KILL_ON_JOB_CLOSE` Job Object 에 들어 있어 런처가 강제로 죽어도 서버가 남지 않는다.

## 5. 파이썬 기동과 다른 점

| 항목 | 파이썬 (`probe-with-db.py --with-sql-relay --keep-server`) | 런처 |
| --- | --- | --- |
| 파이프 이름 | `sql-pipe.txt` 를 읽는다(인스턴스 재시작 뒤 낡음) | 매번 `sqllocaldb info` 로 얻고 `sql-pipe.txt` 는 읽지도 쓰지도 않는다. **런처가 인스턴스를 새로 시작하면 파이프 이름이 바뀌므로 `sql-pipe.txt` 를 읽는 기존 파이썬 도구는 종전처럼 갱신이 필요하다** |
| LocalDB 시작 | 사람이 `sqllocaldb start` | 자동 |
| CenterServer 30초 초과 | 그대로 진행 | 기동 실패로 정지 |
| 에이전트 준비 | 보지 않음 | 포트로 확인, 늦으면 경고(`strict_agents=1` 이면 실패) |
| 서버가 죽으면 | 예외 → 전부 종료 | `on_exit=stop` 이면 같음. 사유와 마지막 로그 줄을 출력 |
| 외형 로더(GS·AA Frida 실행) | 조건부로 `kr-appearance-loader` 사용 | 없음(DLL 이 대신한다는 전제) |
| 증거 파일 | `server-readiness.json`, `server-evidence.json`, 클라이언트 데이터 해시 | 없음. `server-readiness.json` 을 기다리는 검증 스크립트는 `--status` 종료 코드 0 또는 로그의 "기동 완료" 로 바꿔야 한다 |
| stop 파일 | 시험 폴더의 `stop`, 1초 간격 | ini 옆 `stop`, 0.25초 간격, 읽은 뒤 삭제. 시작할 때 남아 있던 것도 삭제 |
| 표준 입출력 | 시험 폴더의 `<exe>.stdout.log` | `log\children\<모듈>.stdout.log`, stdin 은 NUL |
| 핸들 상속 | — | 표준 핸들 3개만 상속(중계 소켓이 서버로 넘어가지 않음) |
| 중계 | asyncio, 16384 바이트 단위 | 스레드 2개/연결, 같은 단위. 한쪽이 끝나면 양쪽을 닫는 동작은 같다 |
| 단일 실행 | 없음 | 서버 루트별 뮤텍스(두 번째 런처는 거절) |

## 6. `--account`

`credential627b.sql` 의 저장 형식 그대로다(정적 확인): `KrSalt` = 난수 16바이트, `KrVerifier = SHA2_256(KrSalt + UTF-16LE(@AsPassword))`, `@AsPassword` = 비밀번호의 소문자 MD5 16진 32자. 런처가 MD5 를 계산해 넘기고 salt·verifier 는 SQL 안에서 만든다. `AsSalt/AsVerifier/GsSalt/GsVerifier` 는 NOT NULL 이라 맞지 않는 난수를 넣는다(627b 의 등록 분기와 같음).

- `add`: 기존 `GlobalAccount.dbo.AddAccount`(0 생성, 2 이미 있음)를 부른다. 프로시저가 없으면 같은 모양의 행을 직접 넣는다. 이미 있는 계정이면 거절.
- `passwd`: 있는 계정의 `KrSalt/KrVerifier` 만 바꾼다. `testuser`, `testuserkr` 는 거절한다(검증 스크립트의 값 보호).
- 이름은 영문·숫자와 `_ . - @` 1~32자, 비밀번호는 공백 없는 ASCII 1~64자.
- 한 트랜잭션이고, 쓴 뒤 같은 식으로 다시 맞춰 본다.

참고: 627b 가 설치된 DB 에서는 자격이 없는 계정이 처음 로그인한 비밀번호로 등록된다. `--account add` 는 계정 행 자체를 만드는 용도다.

## 7. 시험한 것

| 대상 | 방법 | 결과 |
| --- | --- | --- |
| 설정 파싱(BOM, 주석, 기본값, 잘못된 값 8종, 명령줄로 가는 인스턴스 이름 검사) | 단위 시험 | 통과 |
| `config.xml` DB 항목·`info_server.xml` 포트·center 포트 읽기 | 단위 시험 + 실제 파일(`--check`) | 통과 |
| 종료 코드 분류, 준비 판정, 재시작 결정, 첫 패킷 규칙, 계정 이름·비밀번호 검사 | 단위 시험 | 통과 |
| 중계: 1바이트 / 16384 / 3MB+17 을 1~40000바이트 조각으로 양방향, 서버가 먼저 말하는 경우, 동시 6연결, 파이프 쪽 먼저 종료, 클라이언트 반닫힘, 열린 연결이 있는 채 stop, 파이프 없음, 포트 중복 | 단위 시험(시험이 만든 명명된 파이프 서버) | 통과 |
| 자식 시작(현재 폴더, 표준 출력 파일, Job 소속), Job 닫으면 자식 종료, 리스너 PID 탐지 | 단위 시험 | 통과 |
| 점검 실패 보고(DLL 없음, EXE 없음, 미패치 EXE, 포트 충돌) → 아무것도 안 띄움 | 가짜 서버 실행 | 통과 |
| 기동 순서, CenterServer 대기, 첫 패킷, 상태표, `--status`, 두 번째 런처 거절, `--stop`, 로그 | 가짜 서버 실행 | 통과 |
| 실행 중 크래시(0xC0000005) → 사유·마지막 로그 줄 → 전체 정지 / `restart` 1회 뒤 정지 / 기동 중 0x627 은 재시작 안 함 / CenterServer 포트 미개방 시 나머지 미기동 | 가짜 서버 실행 | 통과 |
| 런처 강제 종료 시 서버가 남지 않음 | 가짜 서버 실행 | 통과 |
| Ctrl+C 로 종료 | 가짜 서버 실행(다른 프로세스에서 `GenerateConsoleCtrlEvent`) | 종료 코드 0, 자식 0 |
| 내장 중계로 실제 LocalDB 접속: 포트 14431 에서 서버 계정(`config.xml` 의 값)으로 DB 7개 접속, 프로시저 10개 존재 확인 | 실 DB 읽기(가짜 서버 트리 + 실제 계정) | 통과. 세션 8개, 실패 0 |
| 실제 `WORK\server\` 에 `--check` | 실 DB 읽기 + 파일 읽기 | 오류 0. 경고 8개는 모두 그때 떠 있던 검증자의 서버 7종과 파이썬 중계(14330)였다 |
| 실제로 떠 있던 서버 7종에 `--status` | 읽기 | 7종 모두 준비됨으로 판정(포트 2080/2081, 2180~2185) |
| `--account add … --dry-run` | 사설 스크래치 인스턴스 `RC627W3Scratch`(공유 인스턴스 아님)에서 실행 후 롤백 | 계정·자격 행 쓰기와 검증식 일치 확인, 롤백 뒤 계정 없음 확인. 시험 뒤 인스턴스는 다시 중지했다 |

## 8. 못 한 것 (미확인)

- **실제 서버 7종을 런처로 기동·감시·종료.** 따라서 다음이 모두 미확인이다: 일시 정지로 만들어 Job Object 에 넣은 뒤 재개하는 시작 방식이 실제 서버(와 `rc627*.dll` 로드)에 문제가 없는지, 서버가 Job 안에서 정상 동작하는지, 실제 GameServer 의 준비 시간이 `ready_timeout=90` 안인지, 실제 GS 에 대한 첫 패킷 확인, 내장 중계로 서버 7종의 실제 부하(정의 적재 81개 프로시저, 장시간 연결)를 감당하는지.
- 627 클라이언트 접속(실기 확인) 전부.
- 창 닫기(`CTRL_CLOSE_EVENT`): Ctrl+C 와 같은 처리기지만 창을 닫는 시험은 못 했다(시험 환경에 콘솔 창 핸들이 없었다). Windows 가 주는 시간(약 5초) 안에 정리가 끝나지 않으면 Job Object 가 남은 서버를 끝낸다(추론).
- `on_exit=restart` 의 실제 서버 재기동(가짜 서버로만 확인). CenterServer 가 강제 종료 직후 같은 포트로 바로 다시 뜨는지 모른다.
- `db mode=tcp`(일반 SQL Server): 직접 접속 경로는 코드만 있고 실행해 보지 않았다.
- `--account` 를 작업 DB 에 실제로 쓰는 것(DB 수정 금지라 스크래치 인스턴스의 롤백 실행까지만), 그렇게 만든 계정으로 게임 로그인.
- LocalDB 가 실행 도중 멈추는 경우의 동작(중계 세션 실패로 기록될 뿐 인스턴스를 다시 시작하지는 않는다. 재시작 정책으로 전체가 다시 뜰 때만 파이프를 다시 얻는다).

## 9. 실기 검증자가 런처로 전체 기동을 시험하는 절차

사전: 기존 스택(서버 7종, 파이썬 중계)을 기존 절차로 모두 끝낸다. 14330 과 2080~2185 가 비어 있어야 한다.

1. `native627\dist\launcher\rc627server.ini.sample` 을 같은 폴더에 `rc627server.ini` 로 복사하고 `[server] root=..\..\..\server` 로 바꾼다(서버 트리에 파일을 추가하지 않는 배치). 나중의 최종 형태는 `rc627server.exe` 와 ini 를 서버 루트에 두고 `root=.`.
2. `rc627server.exe --check` → "점검 결과: 오류 0, 경고 0" 이어야 한다. LocalDB 가 꺼져 있으면 "중지 상태" 경고 1개가 나오고 DB 점검은 건너뛴다(정상).
3. `rc627server.exe` 실행. 기대 출력 순서: 점검 `[확인]` 줄들(중계 `127.0.0.1:14330 -> np:…`, 서버 계정 접속 7개 DB) → `기동: CenterServer` → `CenterServer 준비됨(포트 2080,2081)` → 6종 `기동:` → 모듈별 `준비됨:` → `GameServer 첫 패킷 확인` → 상태표 → `기동 완료`. 기록할 것: `기동 완료` 까지 걸린 시간(로그 타임스탬프), 경고 유무.
   - `ready_timeout` 안에 GS 가 안 열리면 기동 실패로 전부 정지한다. 실제 소요 시간을 보고 값을 조정한다.
4. 다른 창에서 `rc627server.exe --status`(종료 코드 0, 7종 준비됨, `SQL 중계 … rc627server.exe`). 각 서버의 `log\rc627_*.log` 에 DLL 기동 줄이 있는지, GS `main_*.log` 에 DB 오류가 없는지 본다.
5. 627 클라이언트로 로그인·필드 입장까지(기존 native 단계 시험과 같은 항목). 이것이 통과해야 "런처로 기동한 서버가 동작한다"가 실기 확인이 된다.
6. 감시: 런처가 띄운 RaceAgent 를 작업 관리자로 끝낸다 → `[종료] RaceAgent (PID …): 강제 종료됨 … 0x00000001` 과 마지막 로그 줄, 나머지 6종 종료, 런처 종료 코드 4. 14330 이 닫혔는지, 서버 프로세스가 0개인지 확인.
7. 종료 3가지를 각각: Ctrl+C / 콘솔 창 닫기 / `rc627server.exe --stop`. 매번 서버 프로세스 0개, 포트 닫힘, `log\rc627_launcher.log` 의 `rc627server 종료(코드 0)`.
8. (선택) `[watch] on_exit=restart` 로 6번을 반복해 전체 재기동 뒤 클라이언트 재접속.
9. (선택, DB 를 바꿔도 될 때) `rc627server.exe --account add <새 id> <비밀번호>` 후 그 계정으로 로그인. 먼저 `--dry-run` 으로 본다.
10. 끝난 뒤 `sql-pipe.txt` 를 읽는 파이썬 도구를 쓸 것이면 파이프 이름이 그대로인지 확인한다(런처가 인스턴스를 새로 시작했다면 바뀌었다).

문제가 나면 `log\rc627_launcher.log` 전체와 `log\children\*.stderr.log`, 해당 서버의 `log\rc627_*.log` 를 붙여 돌려준다.
