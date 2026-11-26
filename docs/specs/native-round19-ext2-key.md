# rc627gs 0.22.0-round19 — 외형 칸 열쇠의 4번째 칸(glass2 = 장착 칸 44 = 비트 8) (새 영역 `extcell`)

작성 2026-11-26. 선행 명세: `round21-defects.md` 3절. 이전 판: GS 0.20.0-round17(배치본), `pinned-0.21.0`(MA 0.3.0만 바뀐 폴더).
상태 표기: `정적 확인`(원본 EXE 바이트를 capstone으로 직접 디스어셈블) / `시험 확인`(이미지 시험에서 실제 서버 코드를 실행) / `추론` / `미확인`.
주소는 전부 580 `GameServer.exe`(ImageBase 0x400000, `native627\backup-original\GameServer\GameServer.exe`).

## 0. 상태

- **실기 확인: 없음.** 서버·클라이언트를 띄우지 않았고 `server\` 아래는 건드리지 않았다(배치본 GS는 0.20.0-round17 `FAE74E3E…440D` 그대로). DB 쓰기 없음, IDA 쓰기 없음.
- 빌드·시험: `native627\build.cmd test` → `BUILD OK`. `gs_tests` 83,713 검사 0 실패(195개 시험), `gs_image_test` 3,123 검사 0 실패, `anticheat0` 214 검사 0 실패. `check_hooks`(pe-review 인터프리터, capstone 있음): 43표 568곳(디투어 92, 기대 476) 전부 일치, 디투어 프롤로그 92개 해독 통과. 에이전트 쪽(`build_agents.cmd test`) 변화 없음.
- 패치 수: **173**(0.20.0의 172 + 디투어 1). `[test] anticheat=0`이면 189.
- 산출물: `native627\dist\pinned-0.22.0\`(5절). `dist\gs\rc627gs.dll`은 건드리지 않았다(`dist\gs\rc627.ini.sample`에 스위치 설명만 추가).
- 무역 구입 한도 창(`round21-defects.md` 4절)은 건드리지 않았다(580의 5분 그대로).
- **SQL 선행 조건(이 DLL 범위 밖, 다른 에이전트 담당)**: 설치본 `SetCarExtState`는 `(@CarExtState & ~7) <> 0`이면 THROW한다. 범위를 15까지 넓히기 전에는 이 DLL을 배치해도 열쇠 결과가 2에서 4로 바뀔 뿐 칸은 열리지 않는다(둘 다 클라 메시지 없음).
- **580과 달라지는 동작 2개**: ① `PqOpenExteriorCell{칸 44}`가 결과 2 대신 성공 경로를 탄다. ② 장착 칸 44로 들어오는 이동은 차량 상태에 비트 8이 있어야 통과한다(580은 칸 44에 잠금이 없었다). ②는 상태가 7인 기존 차량에서 glass2 장착을 막는다 — 627 규칙이라는 것은 `추론`(클라가 비트 8이 없는 칸 44를 잠김으로 그린다는 21차 실기 관찰이 근거).

## 1. 패치 표

| 스위치(기본 1) | 주소 | 원본 바이트 | 바뀐 뒤 | 종류 |
|---|---|---|---|---|
| `ext2_key_slot44` | `0x480500` (7) | `55 8B EC 51 8A 45 08` = `push ebp / mov ebp,esp / push ecx / mov al,[ebp+8]` | `E9 rel32`(DLL `hook_cell_bit`) + `90 90`, 원본 7바이트는 트램펄린으로 | 디투어 |

DLL 함수: 칸(스택 인자의 하위 바이트)이 44면 8을 돌려주고, 그 밖에는 원본을 그대로 부른다(36/37/38 → 1/2/4, 나머지 0).
기대 바이트(패치 전에 전부 대조, 하나라도 다르면 프로세스 종료 0x627): `hook_table_extcell.h` 14곳 + `hook_table_invmove.h`의 `kMvValidateRet`.

## 2. 디스어셈블로 다시 확인한 것 — 전부 `정적 확인`

### 2.1 칸 → 비트 `0x480500`
- cdecl, 스택 인자 1개(바이트로 읽음 `mov al,[ebp+8]`), 답은 `al`, 끝은 평범한 `ret`(`0x48052F`). 48바이트이고 바로 뒤 `0x480530`이 다음 함수다(자리 없음 → 인라인 패치 대신 디투어).
- 본문: `cmp byte [ebp-4],24h / je → mov al,1`, `25h → 2`, `26h → 4`, 그 밖 `xor al,al`. 2Ch(44) 비교는 없다.
- 호출처는 EXE 전체에서 둘뿐이다: `0x5ABD8E`(열쇠 처리기), `0x535FDB`(이동 검증 함수). 둘 다 `add esp,4` 뒤 `al`만 저장한다. 함수 주소를 담은 dword는 파일에 없다(표를 통한 호출 없음). 호출 뒤 `ecx`/`edx`를 다시 적재하기 전에 읽는 곳이 없어 C 함수로 대체해도 된다.

### 2.2 열쇠 처리기 `0x5AB7A0`(`PqOpenExteriorCell`, thiscall, `retn 4`)
순서: 차고 인벤토리에서 요청 일련번호 찾기(없으면 결과 3) → `GetCarInventoryItemIDX2CarInventoryItem` 대조(4) → 아이템 정의 종류 `== 17h`(23, 외형 열쇠; `0x5ABC64`) → 아래.

| 주소 | 내용 |
|---|---|
| `0x5ABD84` | `mov al,[요청+2Ch] / push / call 480500 / mov [ebp-3E1h],al / test / jne 5ABE68` |
| `0x5ABDAB` | 비트 0 → 응답 `+15h = 2`, 그대로 끝(프로시저 호출·아이템 소모 없음) |
| `0x5ABE68` | 현재 차량(세션 +0B20h) 없음 → 4 |
| `0x5ABF67` | `mov al,[차량+54h] → [ebp-3E2h]`, `and ecx,edx`(상태 & 비트, movzx한 바이트끼리) ≠ 0 → 결과 1 |
| `0x5AC0D6` | `@CarOLDExtState = [ebp-3E2h]`(잡 +14Ch), `@CarExtState = 상태 or 비트`(잡 +174h). 둘 다 tinyint 인자(`0x7638F0`)에 바이트 전체를 넣는다 |
| `0x5AC111` | `SetCarExtState` 실행(`0x551300`). 실패 → 결과 4 |
| `0x5AC1E7` | `0x52F9D0`: `GetCarExtState` 재조회 → OUT tinyint를 `차량+54h`에 그대로 → `PcUpdateCarExtState{+14h 차량, +18h 상태 바이트}` 송신 |
| `0x5AC226` | `0x5396C0`: 열쇠를 메모리 인벤토리에서 제거 → 결과 0 |

**마스크 없음**: 처리기 `0x5ABD84..0x5AC2FB`, 재조회 `0x52F9D0..0x52FBEA`, 검증 함수의 잠금 검사 `0x535FD7..0x536020` 어디에도 `and reg,7`/`and reg,0Fh`가 없다(단위 시험이 바이트로 고정). `.text` 전체에서 `[reg+54h]` 바이트 읽기 뒤 6명령 안에 즉치값 `and`/`test`가 오는 곳도 없다(일회성 스캔). 따라서 비트 8은 처리기 → 프로시저 인자 → 차량 객체 → 통지까지 잘리지 않으며, 같이 고칠 곳은 없다.

### 2.3 로그인 때의 잠금 상태
- 차량 적재 `0x52FBF0`(로그인·차량 변경)이 `GetCarExtState`의 OUT tinyint를 `차량+54h`에 그대로 쓴다(`0x5304EB mov dl,[ebp-0A0Dh] / mov [ecx+54h],dl`). 마스크 없음.
- 차량 객체의 `+54h`가 클라로 나가는 직렬화 함수 자체는 이번에 다시 읽지 않았다(`미확인`). 21차 실기에서 DB 값 7인 차의 glass2만 잠겨 보인 것은 값이 그대로 전달된다는 관찰과 맞는다. 15가 그대로 가는지는 실기 절차 4번에서 본다.

### 2.4 장착 사전 검증 `0x535D70`
목적지가 장착 인벤토리일 때만: `0x47FC90`(아이템 종류와 칸) 통과 뒤 `0x535FDB call 480500(toCell)` → 비트 0이면 잠금 없음(`0x535FFF je 536020`), 아니면 `movzx edx,[차량+54h] / and edx,비트 / jne 536020`, 0이면 거절(`xor al,al`).
- 디투어 뒤 칸 44는 비트 8을 본다. 580은 칸 44를 항상 통과시켰다.
- 장착 칸에서 **빼는** 방향(목적지 차고)은 이 검사를 지나지 않는다 → 잠긴 칸 44에 이미 들어 있는 아이템은 뺄 수 있다(`시험 확인`).
- 일련번호가 붙은 요청은 `move_serial_gate`(영역 `invmove`)가 같은 검증 함수를 부르므로 같은 규칙이 적용된다. `move_serial_gate=0`이면 일련번호 경로는 580처럼 검사 없이 지나간다.

## 3. 시험

- `tests\gs_tests_extcell.cpp`: 규칙(256개 칸 값, 결과 0/1/2, 잠금 판정), EXE 바이트 고정 — 함수 길이·`ret`, 세 칸의 비교와 비트, 호출처 2곳과 `add esp,4`, 처리기의 결과 1/2/0 지점, `and`/`or`, 잡 인자 오프셋, `0x52F9D0`의 유일한 호출처, 마스크 부재, 검증 함수의 분기 목적지.
- `tests\gs_image_round19.inc`(원본 이미지 + DLL 패치, 실제 서버 코드 실행):
  - `0x480500`을 256개 값 × 상위 바이트 쓰레기 유무로 호출 → 44만 8.
  - 처리기 조각 `0x5ABD84`를 처리기 프레임으로 실행: 칸 44 → 비트 8로 계속(`0x5ABE68`), 36/37/38 → 1/2/4, 그 밖 13개 값 → `0x5ABDAB`(결과 2). 스택·ebx/esi/edi 보존.
  - 검증 함수 `0x535D70` 실행(17차의 가짜 세션): 상태 0/7/8/15/1/14에서 차고 → 장착 44는 비트 8이 있을 때만, 차고 → 장착 36은 비트 1이 있을 때만 통과, 장착 44·36 → 차고는 항상 통과, 잠금 비트 없는 칸 1은 상태 0에서도 통과.
  - 로드 로그와 호출 로그 문구.
- 시험하지 않은 것: 처리기의 DB 구간(SetCarExtState, GetCarExtState, 아이템 제거), 스위치를 끈 상태의 이미지 시험(호스트에 그 옵션이 없다. 끄면 디투어가 설치되지 않을 뿐이다).

## 4. 실기 확인 절차 (전부 남음)

선행: SQL `SetCarExtState` 범위 확대(15) 설치, 서버 정지 후 `pinned-0.22.0\rc627gs.dll` 배치.
1. GS 로그 `rc627gs ready: 173 patches applied`, `extcell: ext2_key_slot44=1: …`.
2. 상태 7인 차(34079)에서 열쇠 13961로 glass2 칸 클릭 → 예. 기대: `PrOpenExteriorCell` 결과 0, `PcUpdateCarExtState{34079, 15}`, 열쇠 행 삭제, 성공 메시지와 칸 열림. GS 로그 `extcell: PqOpenExteriorCell names cell 44 (glass2) #1: lock bit 8`. DB `RC627_CarExt` = 15.
3. 같은 칸 재클릭 → 클라가 보내지 않고 "이미 열림"(하니스로 직접 보내면 결과 1).
4. 재로그인 뒤에도 glass2가 열려 보이는지(로그인 경로가 15를 그대로 보내는지, 2.3의 미확인).
5. 상태 7인 다른 차에서 glass2 아이템을 칸 44로 끌기 → 거절(결과 0; 일련번호 경로면 로그 `invmove: … refused … the validator 0x535D70 refuses it`), 로그 `extcell: move onto the equipped cell 44`. 상태 15인 차에서는 장착 성공.
6. 잠긴 칸 44에 이미 장착돼 있던 아이템 해제가 되는지, 36/37/38 열쇠·장착 회귀.
7. 문제 시 `rc627.ini [features] ext2_key_slot44=0`(580 동작으로 복귀: 칸 44는 열 수 없고 잠금도 없음).

## 5. 산출물 `native627\dist\pinned-0.22.0\` (SHA256)

| 파일 | SHA256 | 비고 |
|---|---|---|
| `rc627gs.dll` | `B96A093D5886A44F7108DAD704464FF1437EB1669FF0B5BDC0790DF3B84C02CD` | 0.22.0-round19, 패치 173 |
| `rc627ma.dll` | `AE85E91BEC8760C1331135240B2EA5E260A6DE3049EAF2854684EA06B21046AF` | 0.3.0-round18, pinned-0.21.0에서 그대로 |
| `rc627aa.dll` | `A0B136F2D7E873642AAE50928B028F92BA416DBCF88ADBD9EE322E537AE02928` | 그대로 |
| `rc627ca.dll` | `F4AD9ADB801BA5FD7544558E19EA927487D46218E856F7EA71C005DC16F20646` | 그대로 |
| `rc627ra.dll` | `6AFE270B2A90B1DC26857A8C8871EEBC479876F19C0B2B1D0FF55200D1C9DABC` | 그대로 |
| `rc627ta.dll` | `5357FC45E2111B2B5FC80AE67E78EF53A2784AF68F0C89191BC812B2AAE925E1` | 그대로 |
| `rc627.ini.sample` | `11701CE9B54FEB1AFA76A1EFB4A4E1E46F77563C21902ED5C68DDE85998A6F14` | `ext2_key_slot44` 설명 추가 |
| `MissionEatItem.txt` | `1E61196C3AB0C440A913B1AF290B1B7C7A0308457ED4A2B790550FC49617EDD5` | 그대로 |
| `pcbangadv.xml` | `C523A56FB26A62434F16DC1CFA15320B86B4EFEAE0701F9BA70754A6B23FAA7F` | 그대로 |

`build_agents.cmd`가 `dist\ma\rc627ma.dll`을 다시 빌드해 해시가 달라졌으므로(빌드가 재현적이지 않다) pinned-0.21.0의 0.3.0 사본으로 되돌려 놓았다. `dist\ta`·`dist\ca`·`dist\cs`의 DLL은 다시 빌드된 것 그대로다(기준은 pinned 폴더).

## 6. 바뀐 소스

새 파일: `src\gs\h_extcell.cpp`, `src\gs\hook_table_extcell.h`, `src\gs\wire_extcell.h`, `tests\gs_tests_extcell.cpp`, `tests\gs_image_round19.inc`.
고친 파일: `src\gs\dllmain.cpp`(버전 문자열, 영역 한 줄), `tests\gs_image_test.cpp`(include와 호출 한 줄씩), `dist\gs\rc627.ini.sample`.
