# native627 3단계 — 차량·미션·RUN·기타 패킷 변환 (rc627gs.dll)

작성 2026-11-25. 대상: `native627\` 의 GameServer DLL. 주소는 모두 원본 580 `GameServer.exe`(`native627\backup-original\GameServer\GameServer.exe`, ImageBase 0x400000).
표기: `정적 확인`(원본 EXE 바이트·의사코드·627 클라이언트 의사코드에서 직접 읽음) / `단위`(단위·골든·이미지 시험 통과) / `추론` / `미확인`.

## 0. 먼저: 무엇이 확인됐고 무엇이 남았나

- **실기 확인: 없음.** 서버·클라이언트·Frida 를 돌리지 않았다. 아래 항목이 "동작한다"는 근거는 없다.
- 확인된 것은 빌드와 시험뿐이다: `build.cmd test` 통과 — 골든 2267(기존), `gs_tests` 2068 checks(새 영역 포함, JS 원형 골든 605건 일치), `gs_image_test` 139 checks(원본 이미지에 DLL 패치 66개 적용 후 실제 서버 코드 실행), `check_hooks` 17개 표 124곳 일치, capstone 으로 디투어 42곳 프롤로그 해독 통과.
- `dist\` 는 갱신하지 않았다(통합 담당 몫). `WORK\server\`, `dist\pinned-0.2.1\`, LocalDB 는 건드리지 않았다.
- 남은 것: 5절(실기에서 볼 지점), 6절(못 한 것).

## 1. 새 파일 / 바뀐 파일

새 파일(`native627\` 기준):

| 파일 | 내용 |
| --- | --- |
| `src\gs\h_car.cpp`, `hook_table_car.h`, `wire_car.h` | 영역 car: B10, B12, C02, C01, D04. `wire_car.h` 에 `KeyedSlots`(연결·패킷 객체에 값 하나를 붙여 두는 고정 크기 표)와 수신 스트림 `get8`/`get_bytes` |
| `src\gs\h_run.cpp`, `hook_table_run.h`, `wire_run.h` | 영역 run: C05, C07, C08 |
| `src\gs\h_misc.cpp`, `hook_table_misc.h`, `wire_misc.h` | 영역 misc: B14(GS 쪽), F02 |
| `src\codec\car_codec.h/.cpp` | PqAcquireCar·PqGiftCar 정규화(JS 원형 이식), `acquire_car_id_offset` |
| `src\codec\mission_codec.h/.cpp` | MqAccept 정규화(JS 원형 이식) |
| `tests\gs_tests_car.cpp`, `gs_tests_mission.cpp`, `gs_tests_run.cpp`, `gs_tests_stage3.h` | 단위 시험, 골든 비교, 원본 EXE 바이트 고정 |
| `tests\golden\gen_golden_car_mission.js`, `cases_car_mission.tsv` | `packets627-wire.js`(무수정)를 node 로 돌린 골든 605건 |
| `tests\gs_image_car_mission.inc` | 이미지 시험: 수신 루프·송신 루프 문맥 **안에서** 훅을 실행 |

바뀐 파일:

| 파일 | 변경 |
| --- | --- |
| `src\gs\h_mission.cpp`, `hook_table_mission.h`, `wire_mission.h` | C18 유지 + B03, B04, C09~C14 추가 |
| `src\gs\dllmain.cpp` | 선언 3줄, `kAreas` 한 줄(`car`, `run`, `misc`), mission 주석 |
| `dist\gs\rc627.ini.sample` | 개발 스위치 13줄 추가(전부 기본 1) |
| `README.md` | 영역 표에 행 11개 추가 |
| `tests\gs_image_test.cpp` | `#include "gs_image_car_mission.inc"` 와 `cm::test_car_mission();` 두 곳 |

`wire_run.h`, `wire_misc.h`, `gs_tests_stage3.h`, `gs_image_car_mission.inc`, 골든 2개는 지시서의 소유 목록에 없던 **새** 파일이다(다른 사람 파일과 겹치지 않음). `run_codec.*` 는 만들지 않았다(RUN 은 덧붙이기뿐이라 순수 변환이 없다).

## 2. 패치 지점 — 주소·호출 규약·근거

호출 규약은 모두 원본 바이트(`ret N`, 호출자의 `add esp`)로 확인했고 `tests\gs_tests_{car,mission,run}.cpp` 의 `*_exe_bytes` 시험이 그 바이트를 고정한다. "유일 참조" = EXE 파일 전체에서 그 주소의 dword 가 한 번만 나옴(시험에서 `exe_dword_count == 1`).

### 2.1 디투어(5바이트 JMP) 16곳

| id | 주소 | 대상 | 규약(원본) | `ret` 위치 | 옮긴 프롤로그 | DLL 훅 선언 | 공유 여부 | 상태 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| kPqAcquireCarRead | 0x0043F3A0 | PqAcquireCar::read (B10) | thiscall(ecx, 1) | `ret 4` 0x0043F4AD | 6B `55 8B EC 83 EC 2C` | `int __fastcall(void*, void*, void*)` | 유일 참조 0x008D9D84 | 정적 확인, 단위(이미지: 루프 안) |
| kPqGiftCarRead | 0x0043F7F0 | PqGiftCar::read (B12) | thiscall(ecx, 1) | `ret 4` 0x0043F874 | 9B `55 8B EC 81 EC C0 00 00 00` | 같음 | 유일 참조 0x008D9DD0 | 정적 확인, 단위(이미지) |
| kOcParamCarWrite | 0x00456F30 | OcParamCar::Write (D04) | thiscall(ecx, 1) | `ret 4` 0x0045730D | 9B `55 8B EC 81 EC 8C 00 00 00` | 같음 | vtable 0x008DC0B0 + 직접 호출 0x004574A9(OcParamDisplayCar::Write) | 정적 확인, 단위(이미지: 원본 출력과 대조) |
| kMqAcceptRead | 0x00429030 | MqAccept::read (B04) | thiscall(ecx, 1) | `ret 4` 0x004290B0 | 7B `55 8B EC 51 89 4D FC` | 같음 | 유일 참조 0x008D7C0C | 정적 확인, 단위(이미지) |
| kMrAcceptWrite | 0x004292A0 | MrAccept::write (C14) | thiscall(ecx, 1) | `ret 4` 0x0042937A | 6B `55 8B EC 83 EC 1C` | 같음 | 유일 참조 0x008D7C34 | 정적 확인, 단위(이미지) |
| kMrMakeMissionWrite | 0x004232C0 | MrMakeMission::write (C11) | thiscall(ecx, 1) | `ret 4` 0x0042369E | 9B `55 8B EC 81 EC F0 00 00 00` | 같음 | 유일 참조 0x008D7B6C | 정적 확인, 단위(꼬리만; 이미지 미실행) |
| kMcObjectiveSuccessWrite | 0x004296C0 | McObjectiveSuccess::write (C09) | thiscall(ecx, 1) | `ret 4` 0x004297BA | 6B `55 8B EC 83 EC 20` | 같음 | 유일 참조 0x008D7CC8 | 정적 확인, 단위(이미지) |
| kMrSuccessWrite | 0x00429E60 | MrSuccess::write (C13) | thiscall(ecx, 1) | `ret 4` 0x0042A192 | 9B `55 8B EC 81 EC B0 00 00 00` | 같음 | 유일 참조 0x008D7D38 | 정적 확인, 단위(꼬리만; 이미지 미실행) |
| kMcEventRead | 0x0042A5F0 | McEvent::read (B03) | thiscall(ecx, 1) | `ret 4` 0x0042A7CB | 6B `55 8B EC 83 EC 34` | 같음 | 유일 참조 0x008D7D9C | 정적 확인, 단위(이미지: type 4·2) |
| kMcEventWrite | 0x0042A7D0 | McEvent::write (B03) | thiscall(ecx, 1) | `ret 4` 0x0042AA17 | 6B `55 8B EC 83 EC 44` | 같음 | 유일 참조 0x008D7DA0 | 정적 확인, 단위(꼬리만) |
| kMissionMemberWrite | 0x00494590 | 팀원 원소 write (C10) | **cdecl(serializer, element)**, 반환 = 인자 1 | `ret` 0x00494638, 호출자 0x00424D5A 뒤 `add esp,8` | 6B `55 8B EC 83 EC 24` | `void* __cdecl(void*, void*)` | 호출자 1곳(0x00424D5A), vtable 참조 0 | 정적 확인, 단위(이미지) |
| kMissionTeamSend | 0x0066DD80 | 미션 팀 송신 | **thiscall(ecx=mission, packet, team) — 스택 인자 2개** | `ret 8` 0x0066DED2 | 6B `55 8B EC 83 EC 54` | `void __fastcall(void*, void*, void*, uint32_t)` | 호출 12곳(전부 이 함수 그대로 통과) | 정적 확인, 단위(이미지: 실제 함수 실행, 참조 계수 3→2) |
| kRunApplyCountWrite | 0x0045C6D0 | PcRUNApplyCount::write (C05) | thiscall(ecx, 1) | `ret 4` 0x0045C768 | 6B `55 8B EC 83 EC 14` | `int __fastcall(void*, void*, void*)` | 유일 참조 0x008DC66C | 정적 확인, 단위(이미지) |
| kRunPrepareWrite | 0x0045BB60 | PcRUNPrepare::write (C07) | thiscall(ecx, 1) | `ret 4` 0x0045BCA5 | 6B `55 8B EC 83 EC 40` | 같음 | 유일 참조 0x008DC458 | 정적 확인, 단위(이미지) |
| kRunResultWrite | 0x0045C1A0 | PcRUNResult::write (C08) | thiscall(ecx, 1) | `ret 4` 0x0045C224 | 6B `55 8B EC 83 EC 44` | 같음 | 유일 참조 0x008DC59C | 정적 확인, 단위(이미지) |
| kMatchFeeRead | 0x0040B3A0 | PqNotifyMatchFee::read (B14) | thiscall(ecx, 1) | `ret 4` 0x0040B46A | 6B `55 8B EC 83 EC 08` | 같음 | 유일 참조 0x008D5900 | 정적 확인, 단위(이미지) |

### 2.2 데이터 패치(vtable 칸) 3곳 + call 교체 1곳

| id | 주소 | 원래 값 → 새 값 | 내용 | 상태 |
| --- | --- | --- | --- | --- |
| kPrAcquireCarSlot | 0x008D9DB0 (PrAcquireCar vtable 0x008D9DA8 칸 2) | 0x0045F1A0 → DLL `slot_pr_acquire_write` | C02. 공유 쓰기 0x0045F1A0(24개 클래스, 시험에서 dword 24회 확인)은 **디투어하지 않는다**. 새 함수가 `u32 X` → 0x0045F1A0 호출 → `0x004028E0(serializer, this+28)` | 정적 확인, 단위(이미지) |
| kMrMakeMissionFailSlot | 0x008D7B98 (MrMakeMissionFail vtable 0x008D7B90 칸 2) | 0x0045F1A0 → DLL `slot_make_fail_write` | C12. 0x0045F1A0 호출 뒤 `u32 0, u32 0, u32 0(빈 wstr)` | 정적 확인, 단위(이미지) |
| kCarUpgradeInfoSlot | 0x008D7460 (PcGetCarUpgradeInfo vtable 0x008D7458 칸 2) | 0x0041E690 → DLL `slot_car_upgrade_info_write` | C01. `u8 0` → 0x0041E690 호출. PrGetCarInfo 칸 0x008D7434 는 0x0041E690 그대로(기동 때 확인, 이미지 시험에서도 확인) | 정적 확인, 단위(이미지) |
| kQueuePushCall | 0x00762609 (`E8 E2 07 00 00` = `call 0x00762DF0`, 큐 넣기 0x007625A0 안) | 대상 0x00762DF0 → DLL `hook_queue_push` | F02. 0x00762DF0 = thiscall(ecx=conn, packet) `ret 4`(0x00762E9F), al 반환, 호출자 1곳. 막을 클래스면 넘겨받은 참조를 `0x00401CE0` 으로 놓고 0 반환(→ 0x00762617 `je` 로 0x00762681 의 인자 해제로 감) | 정적 확인, 단위(이미지: 실제 0x00401CE0 로 참조 2→1) |

DLL 이 **호출만** 하는 서버 함수(기대 바이트 검사): 0x0045F1A0·0x0041E690(thiscall `ret 4`), 0x00456B50 OcParamBase::Write(thiscall `ret 4` 0x00456BA6), 0x004B1CC0(cdecl, `ret` 0x004B1E20), 0x004028E0(cdecl, `ret` 0x0040298B — `hook_table_wire.h` 의 `kSerializeString`), 0x00762DF0, 0x00401CE0(`hook_table_core.h`). 기반 쓰기 0x00733ED0 은 본문에 아무것도 쓰지 않는다(13바이트 전체를 시험에서 고정) → X 를 원본 호출 **앞에** 써도 첫 필드가 된다.

### 2.3 항목별 변환 규칙

| 항목 | 580 | 627 (클라이언트 근거) | DLL 이 하는 일 | 원형과 차이 |
| --- | --- | --- | --- | --- |
| B10 PqAcquireCar | …, [u16,u16] | 끝에 wstr 다이제스트 | `adapt_incoming` + `normalize_acquire_car`: 다이제스트 제거. 성공 시 요청 +60(u16 car id)을 연결별로 보관 | JS 와 바이트 동일(골든 277). JS 는 형식 오류 시 본문을 그대로 넘기고, 네이티브는 `adapt_incoming` 공통 규칙(오류 = 빈 본문) |
| B12 PqGiftCar | u16, u32, wstr, wstr | 끝에 wstr 다이제스트 | 다이제스트 제거 | JS 와 동일(골든 210) |
| C02 PrAcquireCar | u32 +20, u8 +24 | u32 X, u32, u8, wstr (CL627 `0x00434382` 직접 확인) | X = **요청 +60 의 car id**(읽기 훅이 보관, 쓰기에서 꺼냄), 이름 = 객체 +28 CString | 명세 X=0 대신 JS 실기값. 요청 없이 나가는 응답은 X=0 + 로그 |
| C01 PcGetCarUpgradeInfo | obj, obj | u8, obj, obj (CL627 `0x00443D38` 직접 확인) | u8 0 먼저 | 원형 없음 |
| D04 OcParamCar | 168B, …, 42B | 192B, …, 48B | 클라이언트 연결이면 함수 전체를 다시 써서 168B 뒤 0×24B, 42B 뒤 0×6B. 그 밖은 원본 | 원형 없음. 이전 스윕의 "옵션값 음수 → 0" 은 따르지 않음(명세 `objects\OcParamCar.md`: RLE 형식 동일) |
| B04 MqAccept | u32 +20, u8 +24, 8B +32, u32 +40 | u32 +20, u32 +40, 8B +32, u8 +24, wstr (CL627 쓰기 `0x0041FAFB` 직접 확인) | 17바이트 580 순서로 재배열, 토큰 제거 | JS 와 동일(골든 118) |
| C14 MrAccept | +20,+24,+28,+32,+36,+40 | +20,+40,+32,+36,+28,+24 (CL627 `0x0041FC44` 직접 확인) | 627 순서로 씀 | JS 와 같은 순서 |
| C10 팀원 원소 | u32, wstr, u8 +8, u16 +10, u8 +12 | u32, wstr, u8 +8, u16 +10, **u16 +12**, {u32×3,u16×2} +16, **u8 +32** (CL627 `0x00499662`·`0x00451378` 직접 확인) | 580 u8 +12 → 627 u16 +12, 나머지 0 | **JS 와 다름**(JS: u16=0, 마지막 u8=580 +12). 감사본 배치를 따름 — 4절 |
| C11 MrMakeMission | — | 끝에 u32×3 (CL627 `0x00419F23` 끝 직접 확인) | 0×3 | JS 와 동일 |
| C12 MrMakeMissionFail | u32, u8 | + u32, u32, wstr (CL627 `0x0041F843` 직접 확인) | 0, 0, 빈 문자열 | JS 와 동일. JS 는 공유 함수를 후킹, 네이티브는 vtable 칸만 |
| C09 McObjectiveSuccess | — | 끝에 u32 teamId | **팀 번호**(0x0066DD80 의 team 인자 = 팀 객체 +8, 1..16) | **JS 와 다름**(JS: 0) — 4절 |
| C13 MrSuccess | — | 끝에 목록 4개 (CL627 `0x00420571` 끝 직접 확인) | u32 0 ×4 | JS 와 동일 |
| B03 McEvent | type 0~3 | type 4 일 때 +8B | read: 원본 뒤 type==4 면 8B 더 읽어 패킷 객체 옆에 보관. write: type==4 면 그 8B(없으면 0) | 원형 없음 |
| C05 PcRUNApplyCount | u32×4 | u32×5 (CL627 `0x00452585` 직접 확인) | u32 0 | 원형 없음 |
| C07 PcRUNPrepare | … u32 +68 | + u8 +72 (CL627 `0x00451A43` 끝 직접 확인) | u8 0 | 원형 없음 |
| C08 PcRUNResult | obj,u32,u32,list | + u8 [obj] u8 (CL627 `0x00452060` 직접 확인) | u8 0, u8 0 | 원형 없음 |
| B14 PqNotifyMatchFee | … u32 +56 | + u8 +60 (CL627 쓰기 `0x004D7051` 끝 직접 확인) | 원본 뒤 u8 하나 읽어 버림 | 원형 없음 |
| F02 | 12개 클래스 송신 | 627 등록부에 없음(카탈로그 인용) | 클라이언트 연결 큐에 넣지 않음 | 원형 없음 |

모든 변환은 **클라이언트 연결(vtable 0x008EA9A4)일 때만** 적용된다: 쓰기는 `is_client(out_conn())`, 읽기는 `is_client(in_conn())`, F02 는 큐 넣기의 `conn` 인자. 그 밖(Center·에이전트)은 580 그대로다 — 이미지 시험이 같은 호출을 루프 밖에서 다시 해 580 출력임을 확인한다.

## 3. 판정한 것(코드 없음)

| 항목 | 판정 | 근거 |
| --- | --- | --- |
| C06 PcRUNApplyCount read 0x0045C640 | **불필요** | 쓰기 꼬리를 클라이언트 연결에서만 붙이므로 Center 로 가는 사본은 16B 그대로다(이미지 시험: 루프 밖 16B, 루프 안 20B). patch-list 의 C06 은 쓰기를 모든 상대에게 바꿀 때의 짝이다. `정적 확인`(구조) / Center 경유 직렬화가 클라이언트 송신 루프 밖이라는 점은 `추론` |
| PcNotifyRaceResult 0x0040BAA0 | **후킹하지 않음** | 명세(`race\packets\PcNotifyRaceResult.md`): RA→Center→GS 서버 간 패킷, GS 가 클라이언트로 보내는 지점 없음(`send-sites.csv` 에 행 없음), 627 클라이언트는 등록만. JS 의 u8 덧붙이기는 실행되지 않는 코드였다. `정적 확인`(문서·send-sites) |
| N18 럭키 레인 초기 동기화 | **필요, 이미 구현돼 있음**(`h_time.cpp` 79행, 내 파일 아님) | 580 의 PcUpdateLuckyRainEvent 송신은 0x004F2EC0 한 곳이고 상태가 **바뀔 때만**(`if (*(this+288) != v14)`) 0x00513CD0 으로 방송한다. 새 접속자에게 진행 중 상태를 알리는 경로는 `send-sites.csv` 에 없다 → 이벤트 도중 접속한 클라이언트는 현행 구현이 없으면 통지를 못 받는다. `정적 확인`(송신 경로 부재) / 클라이언트가 그 통지 없이는 표시를 못 한다는 점은 `추론`. 추가 구현 없음 |
| McEvent write 0x0042A7D0 | 구현은 했으나 **580 은 McEvent 를 보내지 않는다** | `send-sites.csv` 에 McEvent 송신 행 없음, 627 클라이언트는 McEvent 를 구독하지 않음(명세). 읽기와 대칭을 맞춘 것뿐이다 |

## 4. 임의 규칙·명세와 원형이 갈린 곳

1. **PrAcquireCar X = 요청의 car id**(요청 객체 +60 u16). 명세값은 0(의미 미확인), JS 실기값은 car id. 지시대로 JS 값. X 의 의미는 `미확인`.
2. **McObjectiveSuccess teamId = 그 패킷을 받는 팀의 번호**(0x0066DD80 의 team 인자). 580 은 팀마다 패킷을 따로 만들어 그 팀에게만 보낸다(0x0066D000). 달성한 캐릭터의 팀으로 가는 패킷에서는 명세값("달성 캐릭터의 팀 키")과 같다. 같은 호출에서 **다른 팀**으로 가는 패킷(목표 상태가 바뀐 팀)은 명세 문구대로면 달성 팀 번호지만, 580 패킷의 +28/+32 가 받는 팀의 값이라 받는 팀 번호를 넣었다(590 클라이언트는 받은 패킷을 모두 자기 팀 것으로 처리했다는 점에서). `추론`. 팀 번호가 627 클라이언트 팀 맵의 키(MrMakeMission·McTeamChanged 의 `{u32,u8}` 의 u32 = 팀 객체 +8)와 같은 체계라는 것은 서버 쪽만 `정적 확인`(0x0067B370), 클라이언트 쪽 `미확인`. 임의 규칙 13("teamKey = 팀 슬롯")과 같은 값.
3. **팀원 원소**: 580 u8(+12) → 627 u16(+12), 16바이트 블록·마지막 u8 = 0(감사본). JS 원형은 반대 배치였다. 바이트 수(+18/명)는 같다. 둘 다 실기 미검증이고 +12·+32 의 의미는 `미확인`.
4. **0 으로 채운 값**: MrMakeMission 끝 u32×3, MrMakeMissionFail 인자, MrSuccess 목록 4개, PcRUNApplyCount channelRunType(0 = 질주), PcRUNPrepare nightRun(0), PcRUNResult hasReward·isCarExp(0,0), PcGetCarUpgradeInfo notifyType(0), OcParamCar 슬롯 42–47(0).
5. **McEvent type 4 의 8바이트**: 패킷 객체 주소를 키로 256칸 표에 보관(객체 0x48 에 자리가 없다). 580 처리기에는 type 4 처리 로직이 없다 — 수신이 멈추지 않게 하는 것까지만 했다.
6. **F02**: 12개 클래스(PcNotifyAddGuildMember, PcNotifyGuildExp, PcNotifyGuildFuelChange, PcNotifyGuildGPChange, PcNotifyGuildHistoryChange, PcNotifyGuildMemberLevelUp, PcNotifyZoneMasterChange, PcNotifyZoneTournamentScheduleChange, PcAntiAddictConfig, PcApplyGlobalGameEvent, PcSlaveMsg, PqUseItemForGuild)를 송신 지점마다 NOP 하는 대신 **큐 넣기 한 곳에서 클래스로 거른다**. vtable 주소와 RTTI 이름을 시험에서 대조했다(`정적 확인`). 이 클래스들이 627 등록부에 없다는 것은 `20-client627\catalog\direction-summary.md` (c) 인용이고 직접 다시 확인하지 않았다. 각 클래스가 실제로 클라이언트 연결로 가는지는 `추론`인 채지만, 거르는 방식이라 안 가는 클래스는 영향이 없다. 처음 3회와 1000회마다 로그.
7. **요청 형식 오류 처리**: PqAcquireCar·PqGiftCar·MqAccept 본문이 627 형식이 아니면 `adapt_incoming` 공통 규칙대로 580 판독기에 빈 본문을 준다(가변 길이 읽기에서 0xE0001103 → 연결 종료 가능). JS 는 원 본문을 그대로 넘겼다(→ length mismatch). 정상 627 클라이언트에서는 생기지 않는다.

## 5. 실기에서 볼 지점

로그 파일 `<GameServer 폴더>\log\rc627_gs.log`. 줄은 종류별 처음 3회만 남는다.

| 무엇 | 하는 법 | 통과로 볼 것 |
| --- | --- | --- |
| 기동 | 패치본 EXE + 새 DLL | `area ... FAILED` 없음, `switches:` 에 새 스위치 13개, `rc627gs ready: 66 patches applied`(통합 시 수는 달라질 수 있음) |
| 차량 획득(B10, C02) | 차량 획득 | `adapt acquire_car: converted`, `car: PrAcquireCar written for 627 (X=<car id>…)`, 클라이언트 획득 화면·연결 유지, GS 로그에 length mismatch 없음. 렌트 연장이면 문구에 차량 이름 |
| 차량 선물(B12) | 차량 선물 | `adapt gift_car: converted`, 선물 처리 |
| 미션 생성·수락(C11, C10, B04, C14, C12) | 미션 NPC → 생성 → 수락/거절, 수수료 부족으로 실패도 | `mission: MrMakeMission written…`, `team member element…`, `MqAccept converted … accept 1`, `MrAccept written…`, 실패 시 `MrMakeMissionFail … (reason N)`; 수락 대기 UI 값 정상, 연결 유지 |
| 목표 달성·완료(C09, C13) | 미션 목표 달성 → 완료 | `McObjectiveSuccess written with team N`(N = 1 이상), 목표 진행 UI 갱신 여부(안 되면 teamId 규칙 2 를 의심), `MrSuccess written…`, 결과 창 |
| McEvent type 4(B03) | EatItemPoint 목표 미션(정의 데이터 필요) | `McEvent type 4 read with its 8 byte tail`, 다음 요청 계속 처리 |
| RUN(C05, C07, C08) | RUN 이벤트 시간(event.xml 에 켜져 있음) | `run: PcRUNApplyCount written…` 뒤 **모든** 접속 클라이언트의 수신 지속(채팅 등), 신청·준비·결과 창 |
| 참가비 매치(B14) | 참가비 매치 신청 → 확인 | `misc: PqNotifyMatchFee read…`, 돈 차감(RA 쪽 짝은 rc627ra) |
| PcGetCarUpgradeInfo(C01) | 치트 경로뿐(580) | `car: PcGetCarUpgradeInfo written…`; 차고의 PrGetCarInfo 응답 뒤 연결 유지(공유 함수 무수정 확인) |
| OcParamCar(D04) | event.xml 에 displayCar 가 있을 때만 | `car: OcParamCar written with 48…`, 전시 차량 표시 |
| F02 | 길드·존마스터 기능 사용 | `misc: <클래스> not sent to a client connection…` 가 찍히는지와 그때 클라이언트가 끊기지 않는지. 이 통지가 없어서 화면이 갱신되지 않는 곳이 있으면 627 대응 패킷으로의 변환이 필요(다음 단계) |

## 6. 못 한 것·남긴 것

- 실기 전부(0절).
- MrMakeMission·MrSuccess 쓰기 훅은 이미지 시험에서 실행하지 않았다(본문이 서버 런타임 도우미를 많이 부른다). 규약은 바이트로 고정했고 훅 모양은 실행해 본 RUN 3종과 같다.
- 차량 요청 다이제스트 검증(기능 17, 임의 규칙 "해시 검증 켬")은 하지 않았다. 지금은 읽고 버린다.
- McEvent type 4 의 서버 처리(EatItemPoint 점수, 기능 13), MrMakeMissionFail 사유 8·9·10, MrSuccess 팀 목록 실값, PcRUNResult 보상 내장, 폭주(야간 RUN), PcGetCarUpgradeInfo notifyType 2·3(E09·E10)은 값 자리만 0 으로 맞췄다.
- OcParamCar **읽기** 0x00456BB0(G07, RLE 상한)는 손대지 않았다.
- F02 로 막은 통지의 627 대응 변환(길드 2010/2011 등)은 하지 않았다.
- `tests\gs_image_test.cpp` 머리 주석의 "Not covered: … adapters inside a real receive/send loop" 는 이제 일부 사실이 아니다(통합 담당 파일이라 고치지 않았다): `gs_image_car_mission.inc` 의 `run_in_loop` 가 두 루프의 디투어를 거쳐 문맥을 세운다. 다른 영역 시험에서도 쓸 수 있다.
- IDA: 627 클라이언트 읽기 전용 복사본(`par\cl-d`)만 열어 조회했고 이름·주석은 쓰지 않았다.
