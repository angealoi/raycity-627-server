# 627 KR — GameGuard 없이 실행해서 로그인 화면까지

결과: **nProtect GameGuard를 전혀 로드하지 않고** 627 클라이언트가 서버/채널 선택(로그인 진입) 화면까지 올라왔다.
실행 중 GameMon/GameGuard 프로세스 없음, GameGuard 폴더에 새 로그·리포트 없음.
증거 화면: [rc627-login.png](rc627-login.png) · 전체 화면: [screen6.png](screen6.png)

---

## 1. 왜 "파일 패치"가 아니라 "로더"인가

`Raycity.exe`는 ASProtect 계열로 패킹되어 있다(주 코드 섹션 엔트로피 8.0, 엔트리 스텁이 LZMA 복호화).
검사 코드(`0x4DA719`의 `byte_118AEB9`)는 **런타임에만 복호화되는 섹션**에 있어서 파일 오프셋 패치가 성립하지 않는다.
그래서 동일 효과를 런타임 1바이트 패치로 구현했다.

### 실제 검사 구조 (IDA, `Raycity627KR-analysis.pe`)

| 주소 | 내용 |
| --- | --- |
| `0x5404E5` | `CNProtect::Initialize()` — `nprotect` 설정을 읽고 GameGuard를 초기화 |
| `0x54075x` | GameGuard 상태 코드 `1877`이면 `byte_118AEB9 = 1` (성공) |
| `0x540620` | `nprotect` 키가 **없으면** `sub_4DE596`(sosSection/nprotect 불리언)을 읽음. 0이면 플래그 미설정 |
| `0x4DA4CB` | 시작 루틴이 `CNProtect::Initialize()` 호출 |
| `0x4DA719` | `if (byte_118AEB9 == 0) { "stErGameRun" / "stErGameReinstall" }` → 여기서 막힘 |
| `0x118AEB9` | 위 성공 플래그 (image base 0x400000 → **base + 0xD8AEB9**) |

즉 GameGuard를 끄는 것만으로는 부족하고(`nprotect` 제거 시 위 에러),
**성공 플래그를 1로 만들어야** GameGuard가 성공한 것과 같은 경로로 진행한다.

---

## 2. 구성 요소

| 파일 | 역할 |
| --- | --- |
| `rc627loader/` | 런처 소스 + 빌드(`bin/Release/net8.0/rc627loader.exe`) |
| `rc627-run.cmd` | 더블클릭 실행용 |
| `repack_config.js` | `Raycity.0m`에서 `nprotect` 속성 제거(+채널 주소 변경) 후 재압축 |
| `client/RayCity/Raycity.0m` | `nprotect` 제거·채널 `127.0.0.1:2180`로 재작성된 사본 (원본 `.bak` 보존) |

로더 동작:
1. `CreateProcessW`로 클라이언트를 **suspend 상태**로 생성하고 작업 디렉터리를 게임 폴더로 지정
2. resume 후 20초 동안 20ms 간격으로 `base+0xD8AEB9`에 `1` 기록
3. 게임 프로세스를 계속 대기(종료하지 않음)

실행 명령:
```
rc627loader.exe <Raycity.exe> "<param>" "0"
```
`<param>`은 8~10필드 `|` 문자열(예: `testuser|0|0|0|0|0|0|00112233445566778899aabbccddeeff`).

---

## 3. 실행 방법

1. `rc627-run.cmd` 더블클릭 (또는 위 명령 직접 실행)
2. 약 5~10초 뒤 `Raycity` 창이 뜨고 **서버/채널 리스트** 화면이 나온다
3. 채널 선택 후 `접속하기` → 이때 설정된 채널 주소로 접속한다

원본 폴더를 그대로 쓰고 싶으면:
- 원본 `Raycity.0m` 백업 후, 사본의 `Raycity.0m`(nprotect 제거본)으로 교체
- 로더 인자만 원본 `Raycity.exe` 경로로 바꿔 실행

---

## 4. 남은 단계 — 실제 로그인

현재 채널은 로컬(`127.0.0.1:2180`)을 가리키며, 서버가 없으면 `접속하기`에서 실패한다.
로그인까지 가려면:

1. 복원된 580 서버 스택 기동 (`runtime-627-headless-20261123-112708/server`, 590 DB 복원 상태)
   - CenterServer 2080/2081, GameServer 채널 포트 2180
2. 채널 주소를 실제 서버 주소로 맞춤
   - 같은 PC면 `127.0.0.1:2180`, 가상 스위치를 쓰면 `172.17.208.1:2180`
   - `repack_config.js`의 `local`/`nonprotect` 모드가 채널을 `127.0.0.1:2180`으로 재작성한다
3. 클라이언트에서 `접속하기` → 계정/캐릭터 선택

> 참고: 클라이언트는 시작 시 `www.pmang.com:80`에 접속을 시도한다(뉴스/로그용, 하드코딩).
> 이 호출은 실패해도 채널 화면까지는 진행되는 것을 확인했다. 로그인/캐릭터 단계에서 문제가 되면
> 관리자 권한으로 hosts에 `127.0.0.1 www.pmang.com`을 추가하고 로컬 HTTP 스텁을 띄우면 된다.

---

## 5. 재현에 쓴 분석 근거

- `CNProtect::Initialize` `0x5404E5`, 시작 루틴 `0x4D9612` (IDA, `Raycity627KR-analysis.pe`)
- 설정 재압축: `Raycity.0m` = `u32 len` + `53 01` + adler32 + size + zlib(14바이트 프리픽스 + binary XML)
  - adler32는 Python `zlib.adler32(data, 0)` 변형(a=0 시작)이라 Node 구현을 맞춰야 한다
- 실행 검증: 로더 사용 시 `Raycity` 창 1030×797, 300MB+, 40~60 스레드, 응답 정상
