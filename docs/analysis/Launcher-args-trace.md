# 627 실행 인수 2개 — 동봉 Pmang 런처 추적

대상: `627 original clients/Launcher/*` (Pstall.exe, launchern.exe, launcher.exe)
클라이언트: `627 original clients/RayCity/Raycity.exe`
분석 도구: re_tools REA (Ghidra 12.2 / IDA), 증거 번들 [rea-launcher-args-evidence.json](rea-launcher-args-evidence.json)

---

## 1. 결론

Raycity.exe는 **argc == 3**(exe + 인수 2개)일 때만 정규 런처 입력으로 판정하고 파서를 호출한다.
그 인수 2개는 게임 설정 파일이 아니라 **피망(Pmang) 게임시작 파라미터**에서 나오며, 다음 경로로 전달된다.

```
웹(피망) ── "PmangLauncher:<...>" URI ──▶ Pstall.exe
                                            │  URI에서 PST$ 토큰 추출
                                            │  GET pstall_service.nwz?grtk=<토큰>
                                            │  응답 레코드에서 ExecuteParam 문자열 선택
                                            ▼
                    launchern.exe  <ExecuteParam><extArgs> <token>
                                            │  (또는 웹 ActiveX SayAX 패킷 0x66/0x67)
                                            │  패킷 트림 → "New szParam"
                                            ▼
                    CreateProcessA(""<InstallPath>\<ClientExe> " + szParam")
                                            ▼
                    Raycity.exe  <argv[1]>  <argv[2]>
```

- **argv[1]** = `|`로 구분된 8~10필드 파라미터 문자열 (클라이언트 파서 `0x59D6C4`가 소비)
- **argv[2]** = 같은 패킷에서 함께 넘어오는 두 번째 토큰(토큰/extArgs). 파서 본문에서는 사용하지 않음
- 값의 최초 출처는 **`pstall_service.nwz?grtk=` 서버 응답**과 **웹 페이지의 SayAX 시작 패킷**이며,
  로컬 INI/레지스트리에는 실행 인수가 없다(`version.ini`에는 `ClientExe`, `InstallPath`만 있음, `[CRYPTARGS] Use=FALSE`).

---

## 2. 클라이언트가 요구하는 인수 (확인됨)

`Raycity.exe`(분석 이미지 `627-original-analysis/executable/Raycity627KR-analysis.pe`, SHA-256 `b6967faa…`)의
MainAppShell 초기화 `sub_4D9612` 안:

| 주소 | 동작 |
| --- | --- |
| `0x4D9D2B` | `(argv_end - argv_begin) >> 2 == 3` — **인수 벡터 길이가 3일 때만** 진입 |
| `0x4D9D50` / `0x4D9D69` | `argv[1]` → 문자열 A, `argv[2]` → 문자열 B |
| `0x4D9DD3` | `sub_59D6C4(param_1, A, B, 0)` 호출 |

파서 `sub_59D6C4` (`0x59D6C4`, 0xB7A 바이트):

- 문자열 A에서 `'|'`(0x7C) 개수를 세어 **7~9개**일 때만 처리 (`0x59D72A`, `0x59D73F`)
- `|` 토큰 인덱스별 분기: 0·1·4·5·6·8·9 → 문자열 저장, 2·3·7 → 정수 변환, 9 → 32자 hex를 16바이트로 디코드(`this+292`)
- 문자열 B는 본문에서 읽지 않고 소멸자만 호출 → **두 번째 인수는 이 파서의 입력이 아님**

> 따라서 "627 실행 인수 2개"는 `argv[1]`(세로막대 파라미터) + `argv[2]`(동반 토큰) 구성이다.

---

## 3. 1단계 — Pstall.exe (URI 진입점)

`Pstall.exe` `FUN_00408E20` (0x408E20) — 실질적 main.

1. 인수 문자열을 0x1000 버퍼로 복사, 비어 있으면 `parameter.dat`에서 읽음
2. `"PmangLauncher:"` 접두 제거 (`0x4090F8` 부근, `FUN_004053F0`)
3. `"PST$"` 뒤 토큰 추출 (`FUN_0040E630`), 로그:
   - `Pstall Token : %s`, `Pstall tempToken : %s`, `Pstall extArgs : [%s]`, `Pstall str_argument : %s`
4. **`http://www.pmang.com/gamepub/application/pstall_service.nwz?grtk=%s`** 다운로드 → `tmp_grtk_file.tmz`
5. 응답을 0x1C 스트라이드 레코드로 파싱, **길이 10 초과 첫 레코드**를 ExecuteParam으로 선택
   - `Pstall Execute Param : %s` / 실패 시 `Pstall Execute Param : str_cmdLine empty`
6. 실행 명령 조립 (`0x409D7D`, `0x409DD8`):

```c
if (extArgs == 0)
    sprintf(buf, "%slaunchern.exe %s",        dir, executeParam);              // 0x424C14
else
    sprintf(buf, "%slaunchern.exe %s%s %s",   dir, executeParam, extArgs, token); // 0x424C28
log("GameStartArgument: %s", buf);
CreateProcessA(NULL, buf, ..., cwd);
```

- 즉 **런처 자신의 명령줄**이 `launchern.exe <ExecuteParam><extArgs> <token>` 형태로 만들어진다.
- 실행 실패 시 `ShellExecuteA(..., "launchern.exe", param, ...)` 2차 시도.
- 프로토콜 등록 문자열(launcher.exe/launchern.exe 내): `Pstall.exe "<Neowiz\Pmang\Launcher 경로>" "%1"` → `PmangLauncher` URL 핸들러.

---

## 4. 2단계 — launchern.exe (GameManager 8.41)

### 4-1. 두 가지 수신 경로

| 경로 | 함수 | 내용 |
| --- | --- | --- |
| 명령줄 | (Pstall이 전달) | `this+0xC4` = "szParam"으로 사용. GRTK 분기에서 `Old szParam:%s`로 로그 |
| 웹 SayAX | `FUN_00414800` (`0x414800`) | `WM_COPYDATA`(0x4A) → AppManager+0x3C 저장 → `0x401` → `NewCommandRecv = %s` (`FUN_0040BA20`) 후 타입 0x66/0x67 패킷 처리 |

`FUN_0040BA20` (WndProc) `WM_COPYDATA` 처리:

```c
AppManager[0x58] = AppManager[0x3C];
AppManager[0x3C] = lpData;          // 수신 명령 문자열
PostMessage(hwnd, 0x401, 0, 0);
```

### 4-2. GRTK(커스텀 URI) 분기 — `FUN_004119A0` (OnInitDialog)

SayAX 세션이 없을 때(`GetInfo(usn, SESSIONID_LAUNCHER)` 실패):

1. `pstall_service.nwz?grtk=<AppManager+0x194>` 재다운로드 → 레코드 파싱 → 문자열 선택
2. `Trimmed Packet:%s` → `Old szParam:%s` (= `this+0xC4`, 런처가 받은 명령줄)
3. `szExtArgs:[%s]` ← Old szParam의 **첫 공백 뒤 부분**
4. 패킷에 extArgs가 없으면 `"%s %s"`로 **덧붙임**
5. `spaceCount = (Old szParam의 공백 수) + 1`, `substrIndex = 패킷에서 spaceCount번째 공백 위치`
6. `New szParam = 패킷.substr(substrIndex+1)` → `this+0xC4`에 저장
7. `New CmdLine = FUN_0040A820(AppManager, New szParam)` → `AppManager+0x3C`
8. `FUN_00409DC0(AppManager, 100)` 후 `FUN_00412B00`(RunGame)

`FUN_0040A820`가 만드는 "New CmdLine" 형식:

```
<AppManager+0xD8> <AppManager+0xF4> <0|1(AppManager+0x110)> <AppManager+0x114> <param 또는 AppManager+0x138>
```
(`+0xD8`이 `"0"`이면 생략, 공백 1개씩 구분)

### 4-3. SayAX 패킷 분기 — `FUN_00414800`

- 타입 `0x66`: `Trimmed Packet:%s` → `Old szParam:%s` → `New szParam:%s` → `New CmdLine:%s` → `this+0xC4 = New szParam`
- 타입 `0x67`: 패킷 `"1|<cmd>"` 형태를 파싱해 동일하게 `New CmdLine` 구성 + `MessageBoxA`

### 4-4. 최종 실행 — `FUN_00410C40` (ExecuteGame)

```c
FUN_00413AF0(this, argbuf, 0x1EFA);       // this+0xC4 → argbuf (또는 "-<flag>\"<param>\"")
sprintf_s(cmd, 0x1FFF, "%s%s %s", dir + "\\", exeName, argbuf);
log("ExeCmd = [%s][%s]");
CreateProcessA(NULL, cmd, ..., cwd = 설치 디렉터리);
// 실패 0x2E4(ERROR_BAD_EXE_FORMAT)면 ShellExecuteExA로 재시도
```

`FUN_00413AF0` (`0x413AF0`):

```c
if (strlen(DAT_0048F66C) == 0) sprintf(buf, "%s", this+0xC4);
else                          sprintf(buf, "-%s\"%s\"", DAT_0048F66C, this+0xC4);
```

`launcher.exe`(8.35, 구버전)도 동일 구조: ExecuteGame `0x410050`, 인수 조립 `0x412320`, RunGame `0x411640`
(`sprintf("%s%s %s", dir+"\\", exe, param)` → `CreateProcessA`). 627 동봉본은 Pstall이 `launchern.exe`를 호출하므로 **8.41 쪽이 실제 경로**다.

---

## 5. 근거 주소 요약

| 파일 | 함수/주소 | 역할 |
| --- | --- | --- |
| Pstall.exe | `FUN_00408E20` | URI 파싱, GRTK 다운로드, ExecuteParam 선택, `launchern.exe` 실행 |
| Pstall.exe | `0x424C14` / `0x424C28` | `"%slaunchern.exe %s"` / `"%slaunchern.exe %s%s %s"` |
| Pstall.exe | `0x424BFC` | `"GameStartArgument: %s"` |
| launchern.exe | `FUN_0040BA20` | WndProc, WM_COPYDATA → `NewCommandRecv` |
| launchern.exe | `FUN_004119A0` | OnInitDialog, GRTK/커스텀 URI 분기, szExtArgs·spaceCount·New szParam |
| launchern.exe | `FUN_00414800` | GetSayAxData, 타입 0x66/0x67 패킷 처리 |
| launchern.exe | `FUN_0040A820` | New CmdLine 조립 (`d8 f4 0|1 114 param`) |
| launchern.exe | `FUN_00412B00` | RunGame |
| launchern.exe | `FUN_00410C40` | ExecuteGame (`ExeCmd`, CreateProcessA) |
| launchern.exe | `FUN_00413AF0` | 게임 인수 문자열 조립 |
| launcher.exe | `0x410050` / `0x412320` / `0x411640` | 구버전 ExecuteGame/인수/RunGame |
| Raycity.exe | `0x4D9D2B`, `0x59D6C4` | argc==3 판정, `|` 파서 |

---

## 6. 확인된 것 / 추론 / 미확인

**확인(정적 증거)**
- 클라이언트는 argc==3 + `|` 7~9개 파라미터를 요구한다.
- Pstall은 `PmangLauncher:` URI → `PST$` 토큰 → `pstall_service.nwz?grtk=` 응답 → `launchern.exe <ExecuteParam><extArgs> <token>` 순으로 넘긴다.
- launchern은 GRTK 재다운로드/SayAX 패킷을 트림해 `this+0xC4`(szParam)를 만들고, `"%s%s %s"`(dir+exe+szParam)로 `CreateProcessA` 한다.
- 인수는 INI/레지스트리에 저장되지 않는다(설정에는 ClientExe/InstallPath만 존재).

**추론**
- `this+0xC4`의 초기값은 Pstall이 넘긴 런처 자신의 명령줄이며, 그래서 GRTK 분기가 이를 `Old szParam`으로 읽고 첫 공백 뒤를 `szExtArgs`(토큰)로 본다.
- `argv[2]`는 이 게임시작 토큰(GRTK/extArgs)일 가능성이 높다. 파서는 사용하지 않으므로 로그인 계층에서 별도 소비될 것으로 보이나, 그 소비 지점은 아직 특정하지 못했다.

**미확인**
- `pstall_service.nwz` 실제 응답 문자열(네트워크 캡처 없음) → 최종 2토큰의 실제 값·순서는 런타임 데이터에 의존.
- `New CmdLine`(AppManager+0x3C)과 게임 인수(`this+0xC4`)의 소비 주체 차이(PIS/패처 쪽으로 보이나 미확정).
- `Raycity.exe`가 `argv[2]`를 실제로 어디에서 읽는지(로그인/세션 초기화 경로) 미추적.

---

## 7. 재현

```
re_tools REA → open_binary(provider=ghidra)
  "627 original clients/Launcher/Pstall.exe"      → FUN_00408E20
  "627 original clients/Launcher/launchern.exe"   → FUN_004119A0, FUN_00414800, FUN_00410C40, FUN_00413AF0
open_binary(provider=ida)
  "627-original-analysis/executable/Raycity627KR-analysis.pe" → sub_4D9612, sub_59D6C4
```
증거 레코드 58건: [rea-launcher-args-evidence.json](rea-launcher-args-evidence.json)
