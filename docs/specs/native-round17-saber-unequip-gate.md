# rc627gs 0.20.0-round17 — 세이버(칸 41) 해제, 일련번호 이동 게이트, 트렁크 비딜품 건너뛰기 (새 영역 `invmove`)

작성 2026-11-26. 선행 명세: `inventory-move-failures.md` 1·2절, 6절("추가 확인"). 이전 판: 0.19.0-round16.
상태 표기: `정적 확인`(원본 EXE 바이트를 capstone으로 직접 디스어셈블) / `시험 확인`(이미지 시험에서 실제 서버 코드를 실행) / `추론` / `미확인`.
주소는 전부 580 `GameServer.exe`(ImageBase 0x400000, `native627\backup-original\GameServer\GameServer.exe`).

## 0. 상태

- **실기 확인: 없음.** 서버·클라이언트를 띄우지 않았고 `server\` 아래는 건드리지 않았다(배치하지 않음: 배치본은 0.19.0-round16 그대로). DB 쓰기 없음, IDA 쓰기 없음.
- 빌드·시험: `native627\build.cmd test` → `BUILD OK`. `gs_tests` 83,346 검사 0 실패(0.19.0: 82,367), `gs_image_test` 2,482 검사 0 실패(0.19.0: 2,074), `anticheat0` 214 검사 0 실패. `check_hooks`(pe-review 인터프리터, capstone 있음): 42표 554곳(디투어 91, 기대 바이트 463) 일치, 디투어 91개 프롤로그 해독 통과.
- 패치 수: **172**(0.19.0의 169 + 바이트 패치 3). `[test] anticheat=0`이면 188.
- 산출물: `native627\dist\pinned-0.20.0\`(6절). `dist\gs\rc627gs.dll`은 건드리지 않았다(`dist\gs\rc627.ini.sample`만 스위치 3줄 추가).
- **임의 규칙 1개**: 세이버 해제는 무료(580은 `PqSaverRelease`에서 세이버 제거기를 소비했다. 627 클라는 제거기를 지정할 수단이 없다 — `추론`). 로그·주석·ini 예시에 `ARBITRARY`로 적었다.
- **580과 다른 동작 2개**: 일련번호가 붙은 이동 요청에 검증이 생긴다(M2), 트렁크의 비딜품 행이 서버를 멈추는 대신 적재에서 빠진다(M3).
- 선행 명세와 다른 점 하나: 명세 4절 5번은 "차고 ↔ 창고 묶음 이동(경로 C)은 결과 1 유지"라고 적었으나, **창고 → 차고는 `0x535D70` 규칙상 허용 조합이 아니다**(목적지 차고 ← 장착·차고·보상함만). 게이트는 이 방향을 거절한다. 창고에서 꺼내는 정식 경로는 수수료가 붙는 `PqDrawStorageItem`(처리기 `0x561BB0`, 627 송신 `CL627 0x00AC4DD1`)이고, 580에서는 일련번호만 붙이면 `PqMoveInventoryItem`으로 수수료 없이 꺼낼 수 있었다. 차고 → 창고(일련번호 포함, `CL627 0x00BAA9E6`이 겹침 이동 때 채움)와 창고 ↔ 창고는 통과한다. 3절 실기 4번에서 확인할 것.

## 1. 패치 표

| # | 스위치(기본 1) | 주소 | 원본 바이트 | 바뀐 뒤 | 종류 |
|---|---|---|---|---|---|
| M1 | `saber_unequip` | `0x535EB1` (2) | `75 07` = `jnz 535EBA` | `EB 07` = `jmp 535EBA` | 바이트 패치 |
| M2 | `move_serial_gate` | `0x55F029` (6) | `0F 84 B4 0D 00 00` = `je 55FDE3` | `E9 rel32`(DLL `stub_move_gate`) + `90` | 바이트 패치 |
| M3 | `trunk_nondeal_skip` | `0x531EB1` (6) | `8D 85 50 FF FF FF` = `lea eax,[ebp-0B0h]` | `E9 rel32`(DLL `stub_trunk_count`) + `90`, 뒤 32바이트(`531EB7..531ED6`)는 그대로 두되 도달 불가 | 바이트 패치 |

기대 바이트(패치 전에 전부 대조, 하나라도 다르면 프로세스 종료 0x627): `hook_table_invmove.h`의 19곳 + 다른 표의 `kItemDefFind`(0x483610), `kReleasePacket`(0x401CE0).

## 2. 디스어셈블로 다시 확인한 것 — 전부 `정적 확인`

### 2.1 검증 함수 `0x535D70`

thiscall(ecx = 세션 + 0xAE0), 스택 인자 6개(from, fromCell u8, itemId, to, toCell u8, target), `ret 18h`(`0x536115`). 호출자는 `0x55F065` 하나(코드 섹션 전수 검색).

| 주소 | 내용 |
|---|---|
| `535D79` | itemId == 0 → 거절. `535D8B` 차량 포인터(`this+40h`) == 0 → 거절 |
| `535DAE..535E17` | 출발 코드 `[ebp-5]`: `this[1]`(+4) = 2 차고, `this[17]`(+44h) = 1 장착, `this[18]`(+48h) = 3 트렁크, `this[5]`(+14h) = 5, `this[6..11]`(+18h..) = 4 |
| `535E1F..535E88` | 목적 코드 `[ebp-1Dh]`: 같은 순서. `535E57 C6 45 FB 05`는 코드 5를 **출발 변수**에 쓴다 → `this[5]`로 가는 이동은 목적 코드 0 → 거절(그대로 둠) |
| `535EA1` | `0F B6 55 FB 83 FA 01 75 10 / 0F B6 45 0C 83 F8 29 / 75 07 / 32 C0 E9 58 02 00 00` — 출발 코드 1이고 fromCell == 41이면 거절. **M1이 `75`를 `EB`로** |
| `535F86` | 점프 표 `0x536118`(목적 코드 − 1): 장착 `535F8D` ← 출발 1·2, 차고 `53603E` ← 1·2·5, 트렁크 `536062` ← 3, 창고 `536074` ← 2·4 |
| `535FA6..53603C` | 목적 장착일 때만: `0x47FC90`(정의 종류 == 칸 종류, 차종·레벨), `0x480500`(칸 36/37/38 열림 비트 & 차량 `+54h`), 차량 `+18h == 3`(렌터카) 거절 |
| `536093..536110` | target ≠ 0이고 출발이 장착이면 target 정의가 fromCell에 맞아야 함(`0x47FC90`), 렌터카 거절 |

`this[5]`(세션 `+0xAF4`)는 `analysis-v2\10-server580\GameServer\handler-details\handlers-part2.md` 행 58의 "보상/실패 보상 컨테이너", `this[6..11]`(세션 `+0xAF8..`)은 창고 6칸 배열이다(같은 문서 part1 행 70, `native-round14-pcbang-nw.md`: 인덱스 5 = PC방 인벤토리).

### 2.2 처리기 `0x55EC20` (thiscall(ecx = 세션, 패킷), `ret 4` at `0x56147E`)

프레임: `[ebp-0FD8h]` 세션, `[ebp-10h]` 요청, `[ebp-0Ch]` 응답 `PrMoveInventoryItem`(`55ECE2 C6 41 24 00` 결과 0), `[ebp-14h]` 옮길 아이템의 정의(`55EE0F`에서 null이면 실패 응답).

| 주소 | 내용 |
|---|---|
| `55F01A` | `mov eax,[ecx] / xor ecx,ecx / cmp eax,[edx+4] / sete cl / movzx edx,cl / test edx,edx` — 일련번호 벡터(요청 `+14h`/`+18h`)가 비었으면 edx = 1 |
| `55F029` | `je 55FDE3` — 일련번호가 있으면 검증 없이 `55FDE3`으로. **M2 자리** |
| `55F02F..55F065` | 일련번호 없음: target(`+40h`), toCell(`+3Ch`), to(`+38h`), item(`+28h`), fromCell(`+24h`), from(`+20h`) push, `call 535D70` |
| `55F06A` | `movzx eax,al / test eax,eax / jne 55F128` |
| `55F075..55F123` | 거절: 응답 객체를 그대로(결과 0) `0x7625A0`으로 송신, 참조 해제, `jmp 56147A`. 이 블록으로 들어오는 분기는 없다(낙하 진입만) |
| `55FDE3` | `mov eax,[ebp-14h] / movzx ecx,word [eax+16h] / cmp ecx,65h / jne 56046E` — 종류 101이고 from ≠ 장착(`+0B24h`), to == 장착이면 페인트 덮어쓰기(`OverwriteCarInventoryItem`, 일련번호 1개 또는 3개), 아니면 `56046E` 일련번호 병합(`MergeCarInventoryItem` / 트렁크 출발이면 `MergeDealInventoryItem`) |
| `560E46..56108F` | DB 단계 뒤 from 인벤토리 재조회(`from == +0B28h`면 `0x531D90`, 아니면 `0x531C10`) |
| `5611A2..5611D8` | `call 5C0530`(= `this+44h`, 장착 인벤토리 IDX) / `cmp [요청+20h],eax` / 같으면 재조회한 인벤토리로 **`call 5A80E0`**(능력치 재계산) |
| `5613D7..56140D` | to 인벤토리도 같은 방식(`cmp [요청+38h],eax` → `call 5A80E0`) |

**세이버 해제 뒤 능력치**: 해제는 from = 장착 인벤토리이므로 `5611D8`의 `0x5A80E0`이 항상 불린다. 인자는 DB에서 방금 다시 읽은 장착 인벤토리이고 칸 41 행은 이미 차고로 옮겨졌으므로, 0.18.0(round 15)의 칸 41 옵션 합산(`0x6C3393` 스텁, `hook_table_slot48.h`)은 그 행을 보지 못한다 → 세이버·룬 옵션이 빠진다. **보완 패치 없음.** `정적 확인`(코드 경로) / 재조회 결과가 실제로 칸 41을 뺀 목록인지는 `MoveCarInventoryItem`·`GetInventoryItem` 프로시저 몫이라 `미확인`(실기 3절 1번).

### 2.3 트렁크 적재 `0x531D90` (thiscall(ecx, out*, 캐릭터, 인벤토리), `ret 0Ch` at `0x53221A`; 호출 7곳)

| 주소 | 내용 |
|---|---|
| `531EB1..531ED6` | `GetTrunkItem` 결과 행 포인터 벡터(`[ebp-0B0h]` 시작, `[ebp-0ACh]` 끝)의 개수 → `[ebp-0F4h]`. **M3 자리.** 이 값은 `531EEF`(아이템 벡터 크기, `0x5495E0`)와 `531F25`(루프 상한)에서만 읽는다 |
| `531F31..5320B0` | 행마다 일련번호(행 `+18h/+1Ch`), 칸(`+24h`), 아이템 ID(`+2Ch`)를 64바이트 원소에 복사 |
| `5320C9` | `call 483610`(정의 조회) |
| `532102` | `mov edx,[ebp-13Ch] / movzx eax,word [edx+16h] / cmp eax,3 / jne 53215C` — **정의가 null이면 여기서 읽기 위반** |
| `53215C` | `mov ecx,1 / test ecx,ecx / je +1 / int 3` — 종류 3이 아니면 중단 |

구조 판단: 루프 안에서 한 행을 건너뛰면 미리 개수만큼 잡아 둔 아이템 벡터에 빈 원소가 남고, `int 3`만 지우면 장비가 딜 트렁크 아이템으로 메모리에 올라간다(둘 다 위험). 대신 **루프 전에 개수를 줄인다**: 행 포인터 배열을 제자리에서 안정 분할해 딜품(종류 3) 행을 앞으로 모으고 그 수를 `[ebp-0F4h]`에 넣는다. 벡터의 시작·끝은 그대로라 모든 행은 원래대로 해제된다(누수·이중 해제 없음). 아이템 벡터와 루프는 앞쪽 행만 본다 → 안전하다고 판단해 구현했다.

## 3. 스텁 동작

### M1 `saber_unequip`
바이트 한 개. 장착 칸 41 출발도 다른 칸과 같은 목적지 규칙을 탄다: 차고로만 나간다(창고·트렁크·보상함은 계속 거절). 교체(target ≠ 0)면 차고의 그 아이템이 칸 41 종류여야 한다. 일련번호 없는 요청(더블클릭·보통 끌기)은 서버의 경로 A 그대로 `MoveCarInventoryItem` → 재조회 → `0x5A80E0`. 제거기 소비 없음(임의).

### M2 `move_serial_gate` (`stub_move_gate` → `move_serial_gate(세션, 요청, 정의)`)
- edx ≠ 0(일련번호 없음) → `0x55F02F`(서버 원래 경로, 게이트는 불리지 않음).
- 일련번호 있음 → `wire_invmove.h move_serial_gate_rule`:
  1. 출발·도착 코드(서버와 같은 순서로 DLL이 계산, `535E57`의 코드 5 처리 포함)가 2.1의 표에 없으면 거절.
  2. 페인트 덮어쓰기(종류 101, from ≠ 장착, to == 장착)가 아니면 **원본 `0x535D70`을 같은 여섯 값으로 호출**, 거짓이면 거절. 페인트 덮어쓰기는 표만 본다 — 580이 이 경로에 칸 규칙을 적용한 적이 없고 627 페인트 가게(`CL627 0x00C58D2D`, 일련번호 1개·3개)의 칸 값을 읽지 않았기 때문(`미확인`).
- 거절 → `0x55F075`(서버의 실패 응답: `PrMoveInventoryItem{from, to, item, 토큰, 결과 0}` 송신 후 정리). 일련번호 없는 요청의 거절과 같은 코드다. DB 호출·재조회 없음.
- 통과 → `0x55FDE3`(580 그대로).
- 로그: 거절 `invmove: move with N serial(s) refused #n (character …): item … from inventory … (code c) cell … to … (code c) cell …, target item …: <사유>`(처음 20건, 이후 1000건마다), 통과는 처음 5건.

정상 클라가 일련번호를 채우는 경우와 판정(`시험 확인`, 서버 `0x535D70` 실행): 장착 칸 → 차고 Shift 끌기(칸 41 포함) 통과, 차고 안 겹치기·분할 통과, 차고 → 창고·창고 ↔ 창고 통과, 트렁크 안 딜품 합치기 통과, 보상함 → 차고 통과. 거절: 차고·창고·장착 → 트렁크, 트렁크 → 차고·장착, 창고 → 차고, 장착 → 창고, 세션 것이 아닌 인벤토리, 칸 종류가 안 맞는 장착(예: 부품을 칸 42로), 렌터카 장착.

### M3 `trunk_nondeal_skip` (`stub_trunk_count` → `trunk_rows_filter(행 벡터, 캐릭터, 인벤토리)`)
행마다 `0x483610`으로 정의를 조회(참조는 `0x401CE0`으로 반환)해 종류 3인 행을 앞으로 모으고 그 수를 돌려준다. 정의 없는 행도 뺀다. 행이 256개를 넘으면 손대지 않는다. 빠진 행은 DB에 그대로 남고 서버 메모리·클라 트렁크 창에는 나오지 않는다. 로그 `invmove: trunk row skipped #n (character …, trunk inventory …): serial … cell … item … (kind …) is not deal goods`(처음 20건, 이후 1000건마다). 빠진 행을 차고로 되돌리는 것은 SQL 쪽 데이터 정리 몫(`inventory-move-failures.md` 1.5).

## 4. 시험 (전부 `시험 확인`, 실기 아님)

- `tests\gs_tests_invmove.cpp`: 코드·조합 표·게이트 규칙·행 분할의 순수 규칙, 원본 EXE 바이트(2절의 모든 줄, `0x535D70` 호출자 1곳, 패치 자리로 들어오는 분기 0개, `[ebp-0F4h]` 참조 3곳, `0x531D90` 호출 7곳, 재계산 호출 두 곳의 바이트).
- `tests\gs_image_round17.inc`(원본 이미지에 DLL 패치 적용):
  - M1: 서버의 `0x535D70`을 가짜 세션으로 **실행**. 칸 41 → 차고 허용, → 창고·트렁크·보상함·모르는 인벤토리 거절, 교체 규칙, 7×7 인벤토리 쌍 전부가 `wire_invmove.h` 표와 일치(칸 41 출발 포함).
  - M2: 패치된 `0x55F029`를 처리기 프레임으로 **실행**(세 출구는 표지 반환으로 대체, 게이트 뒤 검증 함수는 서버 것). 위 3절의 통과·거절 목록, 스택·ebx/esi/edi 보존, 표에서 걸린 요청은 검증 함수를 부르지 않음.
  - M3: 패치된 `0x531EB1`을 적재 함수 프레임으로 **실행**. 17차 실기의 트렁크 행(장비 11740 등) + 딜품 + 정의 없는 행 → 개수 3, 순서 유지, 모든 행 잔존.
- 실행하지 않은 것: 처리기 전체(DB 필요), 이동 뒤 재조회와 능력치 합산, 트렁크 루프 본문.

## 5. 실기 확인 절차 (verifier, 전부 남음)

배치: 서버 7종 정지 → `dist\pinned-0.20.0\rc627gs.dll`을 `server\GameServer\`에 복사(SHA256 대조) → 기동 → `rc627_gs.log`에 `version=0.20.0-round17`, `invmove: saber_unequip=1`, `move_serial_gate=1`, `trunk_nondeal_skip=1`, `ready: 172 patches applied`.

1. **세이버 해제**(UI): 차량 정보 창의 칸 41 세이버 더블클릭. 기대: `PqMoveInventoryItem` 일련번호 0개, `+36` = 41, 목적 = 차고 첫 빈 칸 → `PrMoveInventoryItem` 결과 1, DB 세이버 행이 차고로, `PcUpdateInventory` 두 건, GS 로그 `slot48: car abilities recalculated`. 차량 정보 창 수치에서 세이버·룬 옵션이 빠지는지, 룬 부착 정보가 그대로인지. 다시 더블클릭해 장착 → 수치 복귀.
2. 세이버를 창고 창·트렁크로: 클라가 보내지 않거나 결과 0.
3. Shift 끌기(장착 칸 → 빈 차고 칸, 일련번호 채워짐): 결과 1, 로그 `passes the gate`.
4. 창고: 차고 → 창고 겹침 이동(일련번호) 결과 1; 창고 → 차고는 클라가 `PqDrawStorageItem`을 보내는지(수수료 차감), `PqMoveInventoryItem`으로 오면 결과 0과 `refused` 로그가 남는지 — **정상 조작에서 `refused` 로그가 나오면 게이트 규칙을 재검토**(문제 시 `move_serial_gate=0`).
5. 하니스: 일련번호 포함 차고 → 트렁크, 차고 14 → 장착 42(부품) 송신 → 결과 0, DB 변화 없음, `refused` 로그.
6. 페인트 가게에서 도색(일련번호 1개·3개 경로): 결과 1 유지.
7. 딜러에서 딜품 구입 → 트렁크 안 이동·합치기 결과 1(SQL의 딜 프로시저 복구가 선행).
8. `trunk_nondeal_skip`: 트렁크에 비딜품 행이 남은 캐릭터(정리 전 12585 `36680` 등)로 진입하거나 딜러 진입 → GS가 죽지 않고 `trunk row skipped` 로그, 트렁크 창에 그 행이 보이지 않음. (`GetTrunkItem`이 그 행을 돌려줄 때만 의미가 있다.)

## 6. 산출물과 바뀐 파일

`native627\dist\pinned-0.20.0\`:
- `rc627gs.dll` SHA256 `FAE74E3EAA42E925219F6A744767B014374D0AA354FC5E9E57ECC225C43B440D`
- `rc627.ini.sample` SHA256 `33688B82F911D8FEA7D0819D310FAEE699139CA63FC1F5563D3F7C5E8B3FA7B0`(스위치 3줄 추가)
- 나머지(`rc627aa/ra/ta/ma/ca.dll`, `MissionEatItem.txt`, `pcbangadv.xml`)는 0.19.0과 같은 파일. `SHA256SUMS.txt` 포함.

소스:
- 새 파일: `native627\src\gs\h_invmove.cpp`, `hook_table_invmove.h`, `wire_invmove.h`, `native627\tests\gs_tests_invmove.cpp`, `native627\tests\gs_image_round17.inc`
- 수정: `native627\src\gs\dllmain.cpp`(버전, 영역 `invmove`), `native627\tests\gs_image_test.cpp`(round 17 포함·호출), `native627\dist\gs\rc627.ini.sample`, `native627\RESUME.md`

## 7. 남은 불확실성

1. 627 원본 서버의 세이버 해제 비용(무료로 결정, 임의).
2. 재조회 프로시저가 이동 직후 칸 41 없는 목록을 돌려주는지(능력치에서 빠지는 전제) — 실기 1번.
3. 627 클라가 일련번호를 채워 보내는 조합 중 2.1 표 밖의 것이 있는지(특히 창고 → 차고, 상점류 `CL627 0x00C50D05`/`0x00C54F18`/`0x00C6D504`/`0x00811BA8`의 송신 형태는 읽지 않았다) — 실기 4번의 `refused` 로그로 감시.
4. 페인트 덮어쓰기에 전체 검증을 적용해도 되는지(627 페인트 가게의 칸 값 미독).
