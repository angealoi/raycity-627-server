# rc627gs 4단계 — DB 영속 상태가 필요 없는 627 전용 기능 (구현 보고)

작성 2026-11-25. 대상 `native627\src\gs\`(rc627gs.dll 0.4.0 계열). 상태 표기: `정적 확인`(원본 EXE 바이트·의사코드·IDA에서 직접 읽음) / `단위 시험`(gs_tests·gs_image_test) / `추론` / `미확인`. **실기는 한 번도 돌리지 않았다. 아래 어떤 항목도 "동작한다"가 아니다.** dist·server·LocalDB는 건드리지 않았다.

## 0. 먼저: 무엇이 확인됐고 무엇이 남았나

- 실기 확인: 없음.
- 단위·이미지 시험으로 확인: 규칙 함수(해킹 종류 판정, 셧다운 정책, 환불 원장, 룬 소켓 규칙, 강화 계산식), 패킷 본문 바이트(가짜 직렬화기), 원본 EXE 바이트 고정(후킹·호출 대상의 프롤로그·`ret N`·호출 지점 인자 push), 원본 이미지에 DLL을 올려 모든 패치가 기대 바이트 위에 적용되는 것, 쿠폰 결과 매퍼 `0x0059DA80`을 디투어를 거쳐 실제 서버 코드로 실행한 결과.
- 남은 것(전부 실기): 5절의 기능별 통과 기준 전부. 특히 (1) DLL이 만든 패킷 클래스의 **송신**(typeid → opcode 조회)이 실제로 되는지 — 이 영역들이 그 첫 사용처다, (2) 타이머 6101이 로그인한 모든 연결에 500ms마다 오는지(tick 전제), (3) 세션 종료 훅에서 돈 함수를 부르는 것의 안전성.
- 완결되지 않은 것: 기능 06(차량 강화 변경·되돌리기)은 **등록만** 했다(6절). `PrLotteryItem` 5는 구현하지 않았다(6절).
- 빌드 상태: 내 파일만으로는 `gs_tests` 2316 검사 0 실패, `check_hooks` 내 표 전부 일치, `gs_image_test`에서 내 검사 전부 통과. **`build.cmd test` 전체 통과는 이 문서 끝 "빌드 기록"에 적은 시점 상태를 볼 것**(동시에 작업 중인 다른 구현자의 `h_bonus.cpp`·`h_play.cpp` 때문에 트리 전체 빌드가 깨져 있던 시간이 있었다).

## 1. 새 파일 / 바뀐 파일

새 파일(`native627\`):

| 파일 | 내용 |
| --- | --- |
| `src\gs\s4.h`, `h_s4.cpp`, `hook_table_s4.h` | 영역 `s4`(스위치 없음): 4단계 기능 공용 — 연결별 tick, DLL 패킷 클래스 도우미, 강제 로그아웃 호출, 연결별 상태 맵. 지시된 파일 목록에는 없던 이름이지만 여러 영역이 같은 타이머 칸을 써야 해서 한 곳에 모았다 |
| `src\gs\h_hacksuspect.cpp`, `hook_table_hacksuspect.h`, `wire_hacksuspect.h` | 기능 18 |
| `src\gs\h_shutdown.cpp`, `hook_table_shutdown.h`, `wire_shutdown.h` | 기능 09 |
| `src\gs\h_checktitle.cpp`, `wire_checktitle.h` | 기능 11 (자체 주소표 없음: tick과 클래스 등록만 씀) |
| `src\gs\h_resultcodes.cpp`, `hook_table_resultcodes.h`, `wire_resultcodes.h` | 기능 34(쿠폰 8, 로그인 14) |
| `src\gs\h_refund.cpp`, `hook_table_refund.h`, `wire_refund.h` | 기능 05 |
| `src\gs\h_upgrade.cpp`, `wire_upgrade.h` | 기능 06 (부분: 등록 + 계산식) |
| `src\gs\wire_rune.h` | 기능 07 룬 규칙 |
| `tests\gs_tests_s4.cpp` | s4·hacksuspect·resultcodes·upgrade 시험 |
| `tests\gs_tests_shutdown.cpp` | shutdown·checktitle·refund·rune 시험 |

바뀐 파일: `src\gs\h_rune.cpp`·`hook_table_rune.h`(전면 개정), `src\gs\dllmain.cpp`(선언 7줄 + 영역 목록 3줄), `dist\gs\rc627.ini.sample`(스위치 7줄; DLL은 갱신 안 함), `README.md`(rune 행 교체 + 표 8행), `tests\gs_image_test.cpp`(`run()` 안 검사 블록 1개). `src\codec\`에는 새 코덱을 두지 않았다(본문이 전부 고정 폭 몇 개라 `wire_*.h`에 있다).

개발 스위치(전부 기본 켬): `hack_suspect`, `shutdown`, `check_title`, `coupon_exceed`, `login_charlist_fail`, `match_refund`, `car_upgrade_change`, 기존 `remove_rune`.

## 2. 패치·등록 지점 (주소는 원본 580 GameServer.exe)

규약 열의 `thiscall(n)`은 스택 인자 n개. "시험"은 그 사실을 원본 바이트로 고정한 시험 이름(`tests\gs_tests_s4.cpp`, `gs_tests_shutdown.cpp`).

### 2.1 공용 (s4)

| 지점 | 방법 | 규약·근거 | 상태 |
| --- | --- | --- | --- |
| `0x008EA9B8` = ClientTcpCommunicator vtable `0x008EA9A4` 칸 5, 값 `0x00566870`(연결 타이머) | 데이터 패치 → DLL 래퍼. 래퍼는 타이머 id 6101일 때 tick 함수들을 부르고(연결당 1초에 한 번, `logged_in` 조건) 항상 `0x00566870`을 부른다. `0x00566870`은 영역 time이 이미 디투어했으므로 칸을 바꾸는 방식으로 겹침을 피했다 | `thiscall(1)`, `ret 4` @`0x005676DC`. `0x00566870`을 담은 다른 vtable 4개(`0x8F73F8` 등)는 그대로 | 정적 확인(칸·ret), 시험 `s4_exe_bytes`. 6101이 500ms 주기라는 것은 영역 time의 실기 관찰 인용 |
| `0x005A8960` 강제 로그아웃 | 호출만 | `thiscall(2)`(파일 wchar*, 줄), `ret 8` @`0x005A8EC9` | 정적 확인, 시험 |
| DLL 패킷 클래스 | `reg::derive(이름, the::Packet vftable 0x008D4AF8, 5칸)` 후 칸 1(read)·2(write) 교체, `[GS.reg] 0x00739090`·`[GS.hreg] 0x006FABB0`(초기화 고리) | the::Packet의 기반 read/write `0x00733EC0`/`0x00733ED0`은 빈 함수(정적 확인, 시험)라 부르지 않는다. 송신 opcode는 `0x00739830` = `__RTtypeid(obj)` → type_info 주소로 조회(의사코드 정적 확인) | 등록·송신 **실기 미확인**(F-NM-5) |

세션 필드(정적 확인, `login-route-and-recvloop.md` 2.2와 처리기 의사코드): `+28` 연결 상태(1), `+0xA60` 계정, `+0xA6C` nid, `+0xAA4` 캐릭터, `+0xAE0` UserInfo 보유자(첫 dword가 UserInfo, `+48` 소지금), `+0xC46` u16 출생년, `+4012` 종료 예정 플래그.

### 2.2 기능 18 PqHackSuspect (G02)

| 지점 | 방법 | 규약·근거 | 상태 |
| --- | --- | --- | --- |
| `0x005827A0` 처리기 | 디투어(9바이트 `55 8B EC 81 EC 58 01 00 00`) | `thiscall(1)`, `ret 4` @`0x00582D43`, 유일 참조 `0x0054DF41`. 패킷 `+20` = u32 종류(`cmp [eax+14h],63h / jne 0x582D09` @`0x00582969`) | 정적 확인, 시험 `hacksuspect_exe_bytes` |
| `0x00582D19` `call 0x5A8960`(줄 8920) | call 교체 → DLL(판정이 "끊음"일 때만 원래 함수 호출) | 호출부 `push 22D8h / push 0x8EADA8 / mov ecx,[ebp-158h]` | 정적 확인, 시험 |

580 처리기의 서버 로그 줄(`Client Hacking Suspect: … type[%d]`)과 패킷 해제는 그대로 실행된다. 종류 99 경로는 손대지 않았다.

### 2.3 기능 09 셧다운 (E14)

| 지점 | 방법 | 규약·근거 | 상태 |
| --- | --- | --- | --- |
| 클래스 `PcShutdownEvent` 0x2F410611 (GS→C) | DLL 클래스, write: u32 0(str8 빈 값), u32 n + UTF-16, u8 kind | 627 판독기 `0x0043F299`(str8 `0x0043F344` = u32 n + n바이트, wstr `0x0040BCF6`, u8) — IDA `par\cl-a`에서 직접 읽음 | 정적 확인(클라), 단위 시험(바이트) |
| 클래스 `PcShutdownClose` 0x2F280605 (C→GS) + 처리기 | DLL 클래스(빈 본문), 처리기는 로그 후 패킷 해제 | 처리기 규약 `thiscall(1)` + 참조 1 해제(native-module-interface 3절) | 실기 미확인 |
| `0x00555D99` `mov [ebp-204h],eax`(6바이트) — PqUserLogin 처리기 `0x00555940`에서 로그인 경로(칸 27) 호출 직후 | 바이트 패치 `E8 rel32 90` → naked 스텁: `push eax / push [ebp-200h](연결) / call 필터 / mov [ebp-204h],eax / ret`. 필터는 결과 13(수락)이고 제한 대상·제한 시간이면 표식 `0x6270000D`로 바꾼다 | 앞 `mov eax,[edx+6Ch] / call eax` @`0x00555D94`, 뒤 `mov ecx,[ebp-204h] / mov [ebp-4],ecx / cmp [ebp-4],0Dh / je` 바이트 고정. 연결이 `[ebp-200h]`인 것은 바로 아래 `mov ecx,[ebp-200h] / call 0x5565E0`로 확인 | 정적 확인, 시험 `shutdown_exe_bytes`, 이미지 시험(적용) |
| `0x00555DB8` `call 0x5565E0`(경로 실패 응답) | call 교체: 코드가 표식이면 13으로 바꿔 `0x005565E0` 호출 | `0x005565E0` = `thiscall(1)`, `ret 4` @`0x00556698`, PrUserLogin{+20=0, +24=code} 송신 후 연결 종료 | 정적 확인, 시험 |
| tick | 제한 대상 연결: 23:50~23:59 kind 1 1회, 00:00~05:59 kind 2 1회, 그 15초 뒤에도 연결돼 있으면 `0x005A8960`(DLL 줄 90001) | — | 단위 시험(상태 기계) |

출생년 출처: 로그인 경로 `0x00627240`이 `InitFromAS` OUT `@BirthYear`를 세션 `+0xC46`에 쓴다(정적 확인: 의사코드 `*((_WORD*)this + 1571) = v59`). 로그인 래퍼(영역 wire)와 이 필터는 서로의 코드를 건드리지 않는다.

### 2.4 기능 11 PqCheckTitle

| 지점 | 방법 | 근거 | 상태 |
| --- | --- | --- | --- |
| 클래스 `PqCheckTitle` 0x1D2104A1 (GS→C) | DLL 클래스, write: u32 개수, 개수×(u32 n + UTF-16) | 627 판독기 `0x0047395F`→`0x00416FDE` (IDA에서 직접 읽음) | 정적 확인(클라), 단위 시험 |
| 송신 시점 | tick: 연결의 캐릭터 id가 바뀔 때마다 1회(캐릭터 적재 뒤 첫 tick, 최대 약 1초 지연) | 명세의 `[GS.hook.select]` 위치가 미확정(F-NM-4)이라 EXE 고리 대신 tick을 썼다 | 추론(시점), 실기 미확인 |
| 목록 | 내장 2개 또는 EXE 폴더의 `CheckTitleList.xml`(UTF-16LE BOM, `<title>` 원소) | — | 단위 시험(파서) |

### 2.5 기능 34 결과 코드

| 지점 | 방법 | 규약·근거 | 상태 |
| --- | --- | --- | --- |
| `0x0059DA80` SetUseCoupon 결과 → PrUseCoupon 값 | 디투어(7바이트 `55 8B EC 51 8B 45 08`): 인자 8이면 8, 아니면 원래 결과 | `cdecl(1)`, `ret` @`0x0059DAB3`, 결과 al. 호출자 3곳 | 정적 확인, 시험, **이미지 시험에서 실제 코드 실행**(0→0,1→1,2→2,3→3,4→5,기타→1,8→8) |
| `0x00556E8F` `call 0x567720`(로그인 완료 `0x005566A0`의 캐릭터 목록 적재) | call 교체: 적재 뒤 "실행 실패" 표시가 있으면 인자(list = PrUserLogin+0x3C)에서 60을 빼 PrUserLogin `+20`=0, `+24`=14 | `0x00567720` = `thiscall(1)`, `ret 4` @`0x00567972`. 호출부 `mov edx,[ebp-4] / add edx,3Ch / push edx` | 정적 확인, 시험 |
| `0x00567788` `call 0x764300`(적재 함수 안 GetCharacterList 실행) | call 교체: 결과 al을 스레드 변수에 기록 | `0x00764300` = `thiscall(2)`, `ret 8` @`0x00764BE1`. 580은 이 결과를 보지 않는다 | 정적 확인, 시험 |

### 2.6 기능 05 매치 환불 (E12)

| 지점 | 방법 | 규약·근거 | 상태 |
| --- | --- | --- | --- |
| 클래스 `PcMatchCancelduetoTimeoverandNeedtoRefund` 0x50A11048 (GS→C: u32 matchId, u32 v), `PqAskRefundFee` 0x27910554 (C→GS: u32×3, 객체 +20/+24/+28) + 처리기, `PrAskRefundFee` 0x279E0555 (GS→C: u32 금액, u8 ok) | DLL 클래스 | 627 판독기/기록기 `0x0045CCF4`, `0x00455EC8`, `0x00454A72` (IDA에서 직접 읽음) | 정적 확인(클라), 단위 시험(바이트) |
| `0x005AE020` PqNotifyMatchFee 처리기 | 디투어(9바이트): 요청의 `+20`(매치 id)을 스레드 변수에 둘 뿐 | `thiscall(1)`, `ret 4` @`0x005AE5CA`, 유일 참조 `0x0054E6D5` | 정적 확인, 시험 `refund_exe_bytes` |
| `0x005AE454` `call 0x533B80`(차감: `push 0 / push conn / push -fee / push 8Eh / ecx=conn+0AE0h`) | call 교체: 원래 함수 호출 후 성공(al≠0)이면 원장에 {캐릭터, 매치, 금액, 시각} 기록 | `0x00533B80` = `thiscall(4)`(종류, 증감, 연결 또는 0, flush), `ret 10h` @`0x00533E46`, 결과 al(`movzx edx,al` @`0x005AE459`) | 정적 확인, 시험 |
| `0x0051CFB0` Center 연결의 CharacterPacket 중계 처리기 | 디투어(6바이트 `55 8B EC 83 EC 34`): 패킷 `+16` opcode가 PcNotifyRaceResult 0x42100726 / PcNotifyMatchRaceResult 0x6ABD0913 / PcNotifyMatchGroupResult 0x757E09A5면 `+20` 캐릭터의 대기 항목을 "사용"으로 | `thiscall(1)`, `ret 4` @`0x0051D09F`. 이 처리기는 6개 클래스 공용(handlers.csv 4~9행) | 정적 확인, 시험. 매치 시작을 알리는 서버 간 신호는 미확인(F05-1) → 시간 기준 |
| tick | 대기 15분 경과 항목 → 취소 패킷 {matchId, fee} | — | 단위 시험(원장) |
| PqAskRefundFee 처리기 | 원장에서 환불 가능(취소 통지됨, 또는 대기 15분 경과)이면 `0x00533B80(conn+0xAE0, 143, +fee, conn, 0)` → `PrAskRefundFee{fee, 성공}`; 없으면 `{0, 0}` | 돈 함수는 SetCharacterMoney(@MoneyType) + PcUpdateMoney(의사코드) | 실기 미확인. **복구된 SetCharacterMoney가 MoneyType 143을 받는지 미확인** |
| 세션 종료(`at_session_end`, 서버의 `0x00551930` 이전) | 그 캐릭터의 대기·취소통지 항목 합계를 `0x00533B80(…, 143, 합계, 0, 0)`로 환불(연결 인자 0 = PcUpdateMoney 안 보냄) | UserInfo가 아직 유효하다는 것은 추론(서버 자신의 종료 처리보다 먼저 돈다) | 추론, 실기 미확인 |

원장은 메모리(`FeeLedger`, `wire_refund.h`)뿐이다. GS 재시작 시 유실된다. 영속이 필요하면 `FeeLedger`의 charge/mark_used/ask_refund/take_all 네 곳이 저장소 접점이다(DLL 자체 DB 연결 `db.cpp`에 의존하지 않았다).

### 2.7 기능 07 룬 제거 (E11)

| 지점 | 방법 | 규약·근거 | 상태 |
| --- | --- | --- | --- |
| 클래스 `PqRemoveRuneItem` 0x354D0658 | EXE의 PqRemoveJewelItem 팩터리 `0x0044A000` 별칭(기존), 처리기 = DLL 래퍼(스레드 변수 "룬 모드"를 켜고 `0x005F0D30` 호출) | 본문이 쥬얼과 같음(기존 확인) | 등록 실기 미확인 |
| `0x005F125F` `call 0x486550`(처리기 안 소켓 검증, 유일 호출) | call 교체: 룬 모드가 아니면 원래 함수, 룬 모드면 DLL 규칙 | `cdecl(4)`(아이템 표 `0x9649A8`, 아이템 레코드, u16 소켓, u32 out[3]), 호출부 `push ecx / push 0x9649A8 / call / add esp,10h`, 결과 al | 정적 확인, 시험 `rune_exe_bytes` |
| `0x00483610` 아이템 정의 조회 | 호출만 | `thiscall(2)`(ecx=표, out**, id), `ret 8` @`0x004836F2`, out은 참조 보유 → `0x00401CE0`로 해제 (`0x00486566`의 호출 형태로 확인) | 정적 확인, 시험 |

F07-1 해소(정적 확인): **`0x00486550`은 룬을 항상 거부한다.** 첫 검사 `0x00486F90(정의 +22)`이 종류 104·105·106·108·109·110·112·114만 통과시키고, 627 클라이언트는 대상 정의 `+22 == 125`일 때 룬 모드다(`CL627 0x0093263E`: `*(WORD*)(def+22) == 125` → `this+669 = 1`). 소켓 표현도 다르다: 쥬얼은 옵션 dword 3개를 u16 5칸으로(빈 칸 0x15B), 룬은 dword 하나가 소켓 하나(3칸; `CL627 0x0048F76C`: 비트 20..29 ≠ 0이면 룬 있음), 클라이언트의 제거 미리보기는 그 dword에 1을 쓴다(`CL627 0x009346DF`: `v63[socket] = 1`).

### 2.8 기능 06 (등록만)

클래스 `PqCarUpgradeChange` 0x409506E5, `PqUndoCarUpgrade` 0x33F50635(빈 본문, DLL 클래스) + 로그만 하는 처리기. EXE 패치 없음. 6절 참조.

## 3. 임의 규칙 (원본 627 서버 규칙이 없어 정한 것)

| 기능 | 규칙 | 값 | 출처 |
| --- | --- | --- | --- |
| 18 | 끊는 종류 | 2, 3(580 동작 유지) | arbitrary-rules.csv |
| 18 | 종류 5 | 같은 연결에서 10분 안 3회째에 끊음 | arbitrary-rules.csv |
| 18 | 그 밖(0,1,4,6,7,8 이상) | 기록만: DLL 로그(연결별 종류별 1~3회째와 50회마다) + 580 서버 로그. 누적은 연결 단위, 메모리 | arbitrary-rules.csv + 이번에 정함(로그 간격, 연결 단위) |
| 09 | 대상 | 출생년≠0 이고 `현재 연도 − 출생년 < 16` | arbitrary-rules.csv |
| 09 | 제한 시간 / 사전 공지 | 서버 현지 00:00~05:59 / 23:50~23:59에 kind 1 1회 | arbitrary-rules.csv |
| 09 | 종료 kind / 서버 쪽 정리 | 2 / 15초 뒤 강제 로그아웃(줄 90001) | arbitrary-rules.csv + 이번에 정함(줄 번호는 명세 값) |
| 09 | 문구 | DLL 내장 한국어 2개("셧다운제 적용 대상입니다. 10분 뒤(00:00) 접속이 종료됩니다." / "셧다운제 적용 시간(00:00~06:00)입니다. 접속을 종료합니다."). 명세는 서버 문자열표 키 `stLoginShutDownTime`을 쓰라고 했으나 `[GS.str]` 호출 형태를 확인하지 못해 내장으로 대체 | **이번에 정함(명세와 다름)** |
| 09 | str8 필드 | 빈 문자열(클라 처리기 미사용) | 명세 |
| 11 | 목록 | `Cheat Engine 7.5`, `Cheat Engine 7.4`; `CheckTitleList.xml`이 있으면 그 내용 | arbitrary-rules.csv |
| 11 | 시점 | 캐릭터 적재 뒤 첫 tick(연결·캐릭터당 1회) | 이번에 정함(명세의 "선택 직후"를 tick으로) |
| 34 | 쿠폰 | SetUseCoupon 결과 8 = 사용 횟수 초과 → 클라 8. **프로시저가 8을 내게 하는 일은 SQL 쪽**(기능 24) | 이번에 정함(프로시저 값 8) |
| 34 | 로그인 14 | GetCharacterList 실행 실패 시 PrUserLogin{0, 14}. 이때 서버 쪽 로그인 상태(`+2700`)는 이미 1이다(580 흐름 그대로) | arbitrary-rules.csv |
| 05 | 미사용 판정 / 환불액 / MoneyType / 취소 패킷 +24 / 로그아웃 | 15분 / 전액 / 143 / 환불 예정액 / 대기 항목 즉시 환불 | arbitrary-rules.csv |
| 05 | "사용" 판정 | 그 캐릭터의 경기 결과 3종 중 아무것이나 도착 | 이번에 정함(명세는 PcNotifyRaceResult만 언급) |
| 05 | 취소 통지 없이 온 PqAskRefundFee | 대기 15분이 지난 항목이면 환불, 아니면 {0,0} | 명세 |
| 07 | 룬 제거 | 종류 125, 소켓 0..2, 비트 20..29≠0인 칸만; 항상 성공; 제거 후 값 1; 도구 소모는 쥬얼과 같은 SetItemConversion 호출 | arbitrary-rules.csv + 이번에 정함(값 1 = 클라 미리보기 값) |

## 4. 구조상 알아 둘 점

- `s4`의 tick은 time 영역의 디투어와 **같은 타이머 함수의 vtable 칸**을 쓴다. time 영역을 끄거나 고쳐도 영향이 없다(칸에는 원래 주소가 들어 있어야 하고, 내 래퍼는 그 주소를 그대로 부른다). 다른 영역이 같은 칸(`0x008EA9B8`)을 패치하면 충돌한다.
- 셧다운의 로그인 필터는 영역 wire의 칸 27 래퍼 뒤에서 처리기 프레임 안의 결과 저장 명령을 가로챈다. 칸 27 래퍼가 어떤 경로를 부르든 결과 13에만 반응한다.
- DLL 패킷 객체는 전부 EXE의 `operator new`로 만들고(`reg::new_packet`) 소멸은 the::Packet의 소멸자 칸(0x00434920)에 맡긴다. 그래서 객체 안에 힙 포인터를 두지 않았다(셧다운 문구는 객체 안 고정 배열 120 단위, 제목 목록은 전역 불변 객체).
- 스레드: 원장은 Center 연결 스레드(`0x0051CFB0`)와 클라이언트 작업 스레드가 함께 쓰므로 SRW 잠금. 나머지 연결별 상태도 잠금 있는 맵.
- 소스는 ASCII만(한국어 문구는 `\u` 표기). 편집기가 리터럴을 실제 문자로 바꾸면 C4819 경고와 함께 코드 페이지 949에서 깨질 수 있다.

## 5. 실기에서 볼 지점 (기능별 통과 기준)

공통 선행: GS 기동 로그 `rc627_gs.log`에 `init ring: shutdown done`, `check_title done`, `match_refund done`, `car_upgrade_change done`, `remove_rune done`과 각 `reg: class '…' registered, opcode 0x…`가 있고 `area … FAILED`가 없다.

| 기능 | 조건 | 통과 기준 |
| --- | --- | --- |
| s4 | 로그인 후 필드 | 낮밤 전환(영역 time)이 이전과 같이 동작(타이머 래퍼가 원래 함수를 부름). 접속 후 1~2초 안에 `check title: … sent` 로그(= tick이 돈다) |
| 11 | 접속·캐릭터 선택 | `check title: 2 title(s) sent` 1회, 연결 유지, 클라가 PqCheckTitle(0x1D2104A1)로 끊기지 않음(= DLL 클래스 송신 성공). `CheckTitleList.xml`에 떠 있는 창 제목을 넣으면 GS 로그에 `HACK title found … - <제목>` |
| 18 | 미션 NPC에서 50 넘게 떨어져 파티 미션 수락(종류 1), 견인 직후(종류 6) | DLL 로그 `hack suspect: type 1 … recorded, session goes on`, 서버 로그 `Client Hacking Suspect … type[1]`, 연결 유지. 종류 2 주입 시 끊김(8920) |
| 09 | 시험 계정 출생년 2015, 서버 시각 00:00~06:00에 로그인 | 클라에 `stLoginShutDownTime` 문구(캡처: PrUserLogin +20=0, +24=13), DLL 로그 `shutdown: login refused with code 13` |
| 09 | 같은 계정 23:49 접속 유지 | 23:50 공지(kind 1), 00:00 공지(kind 2) → 약 10초 뒤 클라 종료, `shutdown: PcShutdownClose from network id …` |
| 09 | 출생년 1990 또는 0 | 아무 일 없음, 로그인 정상(코드 3·4·9·10 등 다른 실패 코드도 이전과 같게 전달되는지 한 번 확인) |
| 34 | SetUseCoupon이 8을 내는 쿠폰(SQL 준비 후) | "사용 횟수 초과" 문구. 그 전에는 기존 결과값 0~5가 이전과 같음 |
| 34 | GetCharacterList를 일부러 실패시키고 로그인 | `stLoginFailedGetCharacterList` 문구, DLL 로그 `login: GetCharacterList did not execute` |
| 05 | 매치 신청(참가비 차감) | `refund: fee N of match M charged … recorded` |
| 05 | 그 뒤 15분간 경기 없음 | `cancel packet sent`, 클라가 PqAskRefundFee → `given back (money type 143)`, 성공 문구, PcUpdateMoney로 소지금 복구, DB 돈 복구(**SetCharacterMoney가 143을 거부하면 `NOT given back` 로그 → SQL 쪽 확인**) |
| 05 | 차감 후 15분 안에 경기 결과 | `race result for character …: 1 fee(s) used`, 이후 환불 요청은 {0,0} |
| 05 | 차감 후 대기 중 로그아웃 | `session end …: waiting fee(s) N given back`, 재접속 시 돈 복구. 서버가 죽지 않을 것(세션 종료 훅에서 돈 함수 호출) |
| 07 | 쥬얼 제거(회귀) | 이전과 같음: PrResetSocket{0}, 소켓 창 갱신 |
| 07 | 룬 아이템(종류 125) 소켓 0~2에 제거 도구 | `rune: remove … -> allowed`, PrResetSocket{0}, 대상 옵션 dword가 1, 도구 소모. SetItemConversion이 종류 125를 거부하면 580 처리기가 강제 로그아웃 1079를 낸다 → 그 경우 프로시저 수정 필요 |
| 07 | 빈 룬 소켓, 소켓 3~5 | `refused (reply 1)`, 실패 문구, 연결 유지 |
| 06 | 변경권·되돌리기권 사용 | **연결 유지**, `upgrade: … registered only` 로그. 차량은 바뀌지 않는다(미구현) |

## 6. 못 한 것

1. **기능 06 본체(E09·E10)**: 클래스·처리기 등록(끊김 방지)과 계산식(`wire_upgrade.h`, 단위 시험)까지만 했다. 차량 강화 값 변경·아이템 소모·결과 통지는 구현하지 않았다. 이유: 명세는 DLL 자체 DB 연결로 SetCarEnchant를 부르라고 하는데 그 연결(`db.cpp`)에 의존하지 말라는 조건이었고, EXE의 래퍼를 직접 쓰는 길은 호출해야 할 EXE 함수가 10개 가까워 실기 없이 넣기에는 죽을 위험이 컸다. 다음 구현자를 위해 이번에 읽은 것(전부 `정적 확인`, 실행해 본 적 없음):
   - SetCarEnchant 래퍼: 생성자 `0x005D8160`(ecx=버퍼), 실행 `0x00551300(ecx=연결, 래퍼*)` `ret 4`(성공 = exec && RETURN 0), 소멸자 `0x005D8B10`. 값 위치는 래퍼 `+0x70 + 0x28×n`: n=0 CharacterID(i32), 1 CharacterLevel(u8), 2 CarID(u16), 3 CarIDX(i32), 4 EnchantCharacterMoney(i32), 5 CarEnchantLevel(u8), 6 RedRPM(u16), 7 MaxRPM(u16), 8 BtOverRPM(f32), 9 BtPower, 10 TireMu, 11 Special, 12 StPower(f32), 13 Torque(u16), 14~22 Old* 같은 순서, 23 Result(OUT). 근거: `0x005B7CC0` 디스어셈블리의 `[ebp-440h]` 기준 쓰기 위치(−0x3D0, −0x3A8, −0x380, −0x358, −0x330, −0x308, −0x2E0, −0x2B8, −0x1C8, −0x1A0, −0x178, −0x150, −0x60)와 `contracts-part3.md` 217절의 서수가 일치. 래퍼 크기는 0x414 이하.
   - 차량 객체(재조회 `0x0052FBF0(ecx=연결+0xAE0, out*, 캐릭터, CarIDX)` `ret 0Ch`): `+16` 차량 정의 id(u16), `+116` 강화 단계(u8), `+118` RedRPM, `+120` MaxRPM, `+122` Torque(u16), `+124` BtOverRPM, `+128` BtPower, `+132` StPower, `+136` TireMu, `+140` Special(f32). 그래서 GetCarEnchant를 따로 부를 필요는 없다.
   - 단계 정의 `0x006C58B0(out*, 차량 정의 u16, 단계)` `ret 0Ch`(ecx 사용 여부 미확인): `+13` 확률, `+16` 비용, `+20`부터 (min,max) u16 8쌍. 메모리 반영 `0x0053EA80(ecx=연결+0xAE0, 값 구조체)`(구조체 생성 `0x004B1B50`), 아이템 삭제 `0x0055EB60` `ret 0Ch`, 인벤토리 재송신 `0x00530F80` `ret 10h` + `0x0055E950` `ret 8`.
   - notifyType: `PcGetCarUpgradeInfo` vtable 칸 `0x008D7460`은 영역 car의 writer가 항상 0을 쓴다. 2·3을 보내려면 그 writer가 값을 받아야 한다(예: 패킷 `+16` 스탬프에 표식을 두고 writer가 읽기 — `+16`은 송신 때 클래스별 선택기만 보고 이 클래스는 보지 않음, 추론). `h_car.cpp`는 내 파일이 아니라 고치지 않았다.
   - 되돌리기 아이템 "종류 10"이 정의 `+22`인지 `+24`인지 미확인.
2. **`PrLotteryItem` 5(빈 칸 없음)**: 580 처리기 `0x005F7C50`에는 빈 칸 검사가 없고(재료 검사 `0x005AD530` 실패 → 1, 프로시저 실패 → 강제 로그아웃 2182) 인벤토리 여유를 세는 EXE 함수를 찾지 못했다. 프로시저가 "칸 없음"을 구분해 돌려주는 계약부터 정해야 한다.
3. 기능 34의 나머지 행은 다른 기능 영역 소관이라 손대지 않았다(PrBuyCar 5, 경매 205, MrMakeMissionFail 8~10, 로드파이트 버프 등).
4. 셧다운 문구를 서버 문자열표에서 읽는 것(3절).
5. 해킹 의심 누적의 영속(계정 단위 기록) — 연결 단위 메모리뿐.
6. gs_image_test에 넣은 실행 검사는 쿠폰 매퍼뿐이다. 나머지 훅은 서버 객체(세션·UserInfo·아이템 표)가 필요해 이미지 시험으로 돌리지 못했다.

## 7. 빌드 기록

- 내 변경만 반영된 시점(02:52): `gs_tests` 2316 검사 0 실패; `gs_image_test` 147 검사 중 1 실패 = `gs_image_test.cpp:125`(프레임 디코더 `0x004024D0` 디투어 검사 — 같은 시각 다른 구현자가 `hook_table_play.h`에서 `kFrameDecode`를 HOOK→EXPECT로 바꾸는 중이었다. 내 검사 10줄은 통과); `check_hooks.py`(capstone 있는 인터프리터) 24개 표 162곳 중 실패 2 = `hook_table_bonus.h`(다른 구현자 작성 중).
- 최종(02:57, `build.cmd test` 재시도 3회째): 컴파일·링크 전부 성공, fatal_test·hook_tests·골든 2267·`gs_tests` 2316 검사 0 실패, `check_hooks.py` 25개 표 178곳(디투어 44) 전부 일치(capstone 프롤로그 해독 포함, 별도 실행). **`gs_image_test`는 150 검사 중 1 실패로 `build.cmd test`가 그 단계에서 멈춘다**: 실패는 `tests\gs_image_test.cpp:125`(`test_frame_decode`: `0x004024D0`이 DLL로 가는 E9인지) 하나이고, 원인은 play 영역 담당 구현자가 02:49~02:50에 `hook_table_play.h`의 `kFrameDecode`를 디투어(HOOK)에서 기대 바이트(EXPECT)로 바꾼 것이다(`h_play.cpp` 276행). 그 시험과 `h_play*`는 내 파일이 아니라 고치지 않았다. 내가 넣은 이미지 검사 13개(패치 적용 10 + 쿠폰 매퍼 실행 3)는 통과했다. → **"`build.cmd test` 통과"라는 끝 기준은 play 영역의 시험 갱신이 끝난 뒤 한 번 더 돌려 확인해야 한다(미확인).**
