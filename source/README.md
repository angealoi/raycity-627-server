# 소스 코드

`server-627/`에 들어 있는 627용 DLL 6개와 런처(`rc627server.exe`)의 소스입니다. 서버를 받아서 돌리기만 할 거라면 이 폴더는 필요 없습니다. 고쳐서 다시 빌드하려는 사람을 위한 것입니다.

## 무엇을 하는 코드인가

580 서버 실행 파일은 627 클라이언트와 주고받는 메시지 형식이 군데군데 다르고, 627에서 새로 생긴 기능은 아예 모릅니다. 이 차이를 메우는 방법은 다음과 같습니다.

1. 서버 실행 파일에는 "켜질 때 이 DLL도 같이 불러와라"는 한 줄만 추가합니다. 나머지 바이트는 원본 그대로입니다.
2. 불려 온 DLL이 서버가 일을 시작하기 전에 메모리 안의 코드를 고칩니다. 메시지를 읽고 쓰는 부분을 627 형식으로 바꾸고, 627에만 있는 요청을 처리하는 코드를 덧붙입니다.
3. DLL은 고치기 전에 그 자리의 바이트가 예상과 같은지 먼저 확인합니다. 하나라도 다르면 서버를 켜지 않고 멈춥니다. 엉뚱한 실행 파일에 붙어서 조용히 망가지는 일을 막기 위해서입니다.

서버 프로그램마다 DLL이 하나씩 있습니다.

| DLL | 붙는 서버 | 주로 하는 일 |
| --- | --- | --- |
| `rc627gs.dll` | GameServer | 로그인, 필드, 물품, 상점, 미션, 퀘스트 등 대부분. 가장 큽니다. |
| `rc627ra.dll` | RaceAgent | 레이스 방, 매치, 경기 결과 |
| `rc627aa.dll` | AuctionAgent | 오픈마켓(경매) |
| `rc627ma.dll` | MessengerAgent | 길드, 친구 |
| `rc627ca.dll` | ChatAgent | 채팅 |
| `rc627ta.dll` | TrafficAgent | 교통 차량 |

CenterServer용 `rc627cs.dll`도 소스는 있지만 쓰지 않습니다. CenterServer는 원본 그대로 돌립니다.

런처는 서버 7개를 순서대로 켜고 지켜보는 프로그램입니다. LocalDB 연결 중계, 계정 만들기, 캐시 상점용 창도 맡습니다.

## 폴더

| 경로 | 내용 |
| --- | --- |
| `src/common/` | DLL들이 함께 쓰는 기본 부품: 코드 고치기(훅), 기록, 설정 읽기 |
| `src/codec/` | 580 형식과 627 형식 사이의 메시지 변환 함수. Windows에 기대지 않는 순수 함수라서 단위 시험이 쉽습니다. |
| `src/gs/`, `src/ra/`, `src/aa/`, `src/ma/`, `src/ca/`, `src/ta/`, `src/cs/` | 서버별 DLL. 파일 이름이 `h_기능.cpp`이면 그 기능을 맡은 코드입니다. |
| `launcher/` | 런처 소스와 설정 견본 |
| `tests/` | 단위 시험과, 원본 실행 파일 이미지 위에 DLL을 올려 보는 시험 |
| `tools/` | 빌드를 돕는 파이썬 도구(아래 참고) |
| `sql/` | 로그인 비밀번호 검사용 저장 프로시저 원본. `database/`의 백업에 이미 들어 있습니다. |
| `patched/hashes.json` | 원본 실행 파일과 고친 실행 파일의 해시 |
| `build*.cmd` | 빌드 스크립트 |

`tools/`의 도구는 다음과 같습니다.

| 파일 | 하는 일 |
| --- | --- |
| `make_patched.py` | `server/`의 원본 실행 파일에 "DLL 불러오기" 한 줄을 추가해 `patched/`에 고친 실행 파일을 만듭니다. 원본 해시가 다르면 아무것도 쓰지 않습니다. |
| `pe_add_import.py` | 위 도구가 쓰는, 실행 파일에 불러오기 항목을 추가하는 부분 |
| `check_hooks.py`, `check_hooks_ra.py`, `check_hooks_agents.py` | DLL이 고치려는 자리의 예상 바이트가 실제 실행 파일과 같은지 미리 대조합니다. |
| `peview.py` | 위 도구들이 쓰는, 실행 파일을 주소로 읽는 부분 |
| `smoke.ps1` | 고친 실행 파일이 DLL을 불러오는지 간단히 켜 보는 스크립트 |

## 빌드

필요한 것은 Visual Studio의 C++ 컴파일러(x86)와, 시험까지 돌리려면 파이썬 3입니다.

빌드 스크립트 맨 위에는 컴파일러 환경을 잡는 줄이 개발하던 PC의 경로로 적혀 있습니다.

```
call "C:\Users\...\TOOLS\msvc\setup_x86.bat"
```

이 줄을 자기 PC의 Visual Studio 환경 설정 파일(`vcvars32.bat`)로 바꾸거나, "x86 Native Tools Command Prompt"에서 이 줄을 지우고 실행하면 됩니다. `build_ra.cmd`와 `build_agents.cmd`의 시험 단계에도 파이썬 경로가 같은 식으로 적혀 있으니 함께 바꿉니다.

| 명령 | 만드는 것 | 결과물 위치 |
| --- | --- | --- |
| `build.cmd` | `rc627gs.dll`, `rc627ra.dll`, `rc627aa.dll`과 시험 프로그램 | `build\bin\` |
| `build_ra.cmd` | `rc627ra.dll`만 따로 | `build\bin-ra\` |
| `build_agents.cmd` | `rc627ta.dll`, `rc627ma.dll`, `rc627ca.dll`, `rc627cs.dll` | `build\bin-agents\` |
| `build_launcher.cmd` | `rc627server.exe` | `build\bin-launcher\` |

각 명령 뒤에 `test`를 붙이면 시험까지 돌립니다(예: `build.cmd test`). 시험은 원본 서버 실행 파일을 읽으므로 먼저 다음을 해 둡니다.

1. 저장소의 `server\` 폴더를 `source\backup-original\`로 복사합니다.
2. `python tools\make_patched.py`로 `patched\`에 고친 실행 파일을 만듭니다. 이미 만들어진 것을 쓰려면 `server-627\`의 실행 파일 6개를 `patched\`에 복사해도 됩니다.

빌드 스크립트는 끝에 결과물을 `dist\` 아래로 복사합니다. 새로 만든 DLL을 쓰려면 서버를 끈 뒤 `server-627\`의 해당 서버 폴더에 있는 DLL을 바꿔 넣으면 됩니다. `build\`, `dist\`, `backup-original\`은 저장소에 올라가지 않게 해 두었습니다.

## 설정 파일 (rc627.ini)

DLL은 설정 파일 없이도 모든 기능이 켜진 채로 돕니다. 그게 기본이고 권장하는 상태입니다.

`server-627\GameServer\rc627.ini.sample`에는 기능을 하나씩 끌 수 있는 개발용 스위치와, 낮밤 주기나 PC방 계정 같은 몇 가지 게임 규칙 설정이 설명과 함께 들어 있습니다. 바꾸고 싶은 것이 있을 때만 `rc627.ini`로 복사해 고칩니다.

`[test] anticheat=0`은 시험할 때 서버의 이동 속도·거리 검사를 끄는 스위치입니다. 다른 사람이 접속하는 서버에서는 쓰면 안 됩니다.

## 더 자세한 자료

- [REFERENCE.md](REFERENCE.md): 기능(스위치)마다 DLL이 실행 파일의 어디를 어떻게 고치는지 정리한 표. 영어이고 내부 주소가 그대로 나옵니다.
- [DESIGN.md](DESIGN.md): 처음에 세운 설계. 왜 DLL 방식을 골랐는지, 실행 파일의 구조가 어떤지.
- [RESUME.md](RESUME.md): 개발 기록. 회차마다 무엇을 고쳤고 어떤 시험을 통과했는지 시간순으로 적혀 있습니다.
- [../docs/README.md](../docs/README.md): 명세와 시험 기록 안내, 문서에 나오는 용어 풀이.

이 문서들은 개발하던 때의 기록이라 경로가 예전 구조로 적혀 있습니다. `native627\`은 지금의 `source\`, `dist\`와 `WORK\server\`는 지금의 `server-627\`에 해당합니다.

`tests\golden\`의 `.tsv` 파일은 변환 결과의 기준값입니다. 이 값을 만든 스크립트(`gen_golden*.js`)는 예전 방식의 원형 코드가 있어야 돌아가는데, 그 코드는 이제 저장소에 없습니다(git 이력에는 남아 있습니다). 기준값 자체는 그대로 쓰면 됩니다.
