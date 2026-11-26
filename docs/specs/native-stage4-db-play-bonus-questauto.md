# 네이티브 4단계: DLL 자체 DB 접근 + 플레이 이벤트(08) · 보너스 캡슐(02) · 퀘스트 자동완료(03)

작성 2026-11-25, 구현 담당. 대상 `native627\` (`rc627gs.dll`). 상태 표기: `정적 확인`(원본 EXE 바이트·의사코드에서 직접 읽음) / `단위`(단위·이미지 시험 통과) / `실기 확인` / `추론` / `미확인`.

## 0. 먼저: 무엇이 확인됐고 무엇이 남았나

- **실기 확인된 것: 없음.** 서버·클라이언트를 띄우지 않았다. 아래 기능이 "동작한다"는 판정은 전부 검증 담당 몫이다.
- 빌드·시험: `build.cmd test` 통과(골든 2267, `gs_tests` 93개 시험 2761 검사 0 실패, `gs_image_test` 153 검사 0 실패, `check_hooks` 25표 178곳 일치, capstone 프롤로그 해독 44곳). 로그: `native627\build\build_stage4_mine.log`.
- DB 경로에서 실제로 돌려 본 것(서버 프로세스 밖, 읽기 전용):
  - `install-ray-features627.py`(dry-run): 9개 배치 전부 `SET PARSEONLY ON` 구문 통과, 프로시저 머리 = DLL 호출 형태 일치, 대상 객체 9개 모두 "missing (will be created)". **설치는 하지 않았다.**
  - DLL 의 ODBC 코드(`db.cpp` 그대로, `gs_tests_db.cpp` 가 통째로 포함)로 서버 설정의 접속 문자열 `tcp:127.0.0.1,14330` + SQL 로그인(중계 경유, 32비트 `SQL Server` 드라이버)과 LocalDB 명명된 파이프 양쪽에 접속해 `dbo.GetCarList`(SELECT 전용)를 `{? = call ...}` 로 호출: 반환값 0, 행 1, 없는 프로시저 호출은 실패로 보고되고 연결 유지. 시험 방법은 6절.
- 남은 것(전부 실기): 초기화 고리에서 클래스 10개·처리기 4개 등록, 필드 입장 뒤 `PqUpdatePlayEvent` 소비와 연결 유지(회귀), 서버 프로세스 안에서의 DB 접속, 세 기능의 화면 동작. 8절.
- `dist\` 는 건드리지 않았다(DLL 미갱신). `dllmain.cpp` 의 버전 문자열(`0.4.0-stage3`)도 그대로다(공용 줄).

## 1. 새 파일 / 바뀐 파일

새 파일(`native627\`):

| 파일 | 내용 |
| --- | --- |
| `src\gs\db.h`, `db.cpp` | DLL 자체 DB 접근: 작업 큐 + 작업자 스레드 1개 + ODBC. 영역 `db`(`install_db`, 스위치 `ray_db`) |
| `src\gs\wire_db.h` | 접속 정보 위치(서버 메모리), 접속 문자열, 호출 형태, 재시도 차단기(Win32 없음, 시험 대상) |
| `src\gs\hook_table_db.h` | 접속 정보 위치를 고정하는 원본 명령 9곳(전부 EXPECT, 패치 없음) |
| `src\gs\ray_packet.h` | DLL 이 추가하는 패킷 클래스 공통(`the::Packet` 파생, 등록) |
| `src\gs\h_play.h` | "캐릭터 입장"·1초 틱 고리(보너스·자동완료가 사용) |
| `src\gs\wire_play.h`, `src\codec\play_codec.h/.cpp` | 플레이 이벤트 본문·처리 논리·정의·기록 |
| `src\gs\h_bonus.cpp`, `hook_table_bonus.h`, `wire_bonus.h`, `src\codec\bonus_codec.h/.cpp` | 보너스 캡슐 |
| `src\gs\h_questauto.cpp`, `h_questauto.h`, `hook_table_questauto.h`, `wire_questauto.h`, `src\codec\questauto_codec.h/.cpp` | 퀘스트 자동완료 |
| `tests\gs_tests_db.cpp`, `gs_tests_play.cpp`, `gs_tests_bonus.cpp`, `gs_tests_questauto.cpp`, `gs_tests_ray.h` | 단위 시험 |

새 파일(작업 폴더): `ray-features627.sql`, `install-ray-features627.py`.

바뀐 파일:

| 파일 | 변경 |
| --- | --- |
| `src\gs\h_play.cpp` | 전면 교체(2절). `hook_table_play.h`: `kFrameDecode`·`kPacketByStamp` 는 EXPECT 로만 남김(`gs_tests_appearance.cpp` 가 참조), `kScalarWrite`·`kNewScalarPacket` 삭제, `the::Packet` RTTI·소멸자 EXPECT 4개 추가 |
| `src\gs\h_wire.cpp` | QqReward 어댑터만: `RC627_ADAPT(reward…)` 매크로 한 줄을 같은 일을 하는 함수로 풀고, 정규화 함수를 `questauto_reward_normalizer()` 에서 받고, autoComplete 플래그를 `questauto_reward_read()` 로 넘김. include 1줄 |
| `src\gs\dllmain.cpp` | 선언 3줄 + 영역 목록 1줄(`db`, `bonus`, `questauto`; `play` 뒤) |
| `dist\gs\rc627.ini.sample` | `play_event` 설명, `bonus_capsule`·`quest_autocomplete`·`ray_db` 추가, 자리표시 `play_event_db` 삭제, `[db] driver` 설명(주석) |
| `README.md` | 표의 play 행 교체, `play_event_db` 행 삭제, db·bonus·questauto 행 추가 |
| `tests\gs_image_test.cpp` | `test_frame_decode`: 0x4024D0 이 더는 디투어되지 않음을 검사, 0x552830·0x440E30·0x698070 디투어 검사 추가 |

건드리지 않은 것: `h_time.cpp`(opcode 선택기의 play 분기는 예전 스칼라 패킷용이라 이제 아무것도 걸리지 않는다. 지워도 된다), `gs.h`(`kOpPlayEvent*`, `kStampScalarSubstitute` 상수는 남아 있으나 play 영역은 쓰지 않는다), `build.cmd`(ODBC 는 `db.cpp` 의 `#pragma comment(lib, "odbc32.lib")` 로 링크), `login_codec.*`·골든.

## 2. 플레이 이벤트(기능 08, E01, N14 교체)

방식: 명세 08 그대로. stamp 치환·프레임 디코더 후킹·팩터리 후킹·스칼라 쓰기 후킹을 없애고 클래스를 등록한다.

| 지점 | 주소·규약 | 하는 일 | 근거 |
| --- | --- | --- | --- |
| 클래스 3개 등록(초기화 고리) | 등록기 `0x739090`(기존 `reg`), 모델 vftable `the::Packet 0x8D4AF8` 5칸 | `PqUpdatePlayEvent 0x3B6606BC`(읽기: u32→+20), `PrUpdatePlayEvent 0x3B7606BD`(쓰기: u32), `PcPlayEventLog 0x27B5056D`(쓰기: u32 count + (u32,u32)×n, 최대 16). 객체는 DLL 이 EXE `operator new` 로 만들고 칸 0 은 `the::Packet` 삭제 소멸자 `0x434920` | opcode = 이름 Adler(단위), 본문 = 627 읽기 `0x430765`/`0x4307C7`/`0x430713`(layout 도구, 정적 확인), 소멸자·RTTI 형태(정적 확인: `0x434920` 바이트, 로케이터 `0x91EE8C` {0,0,0,0x94C000,0x91EEA0}, 계층 `0x91EEA0` {0,0,4,…} → `derive_class` 조건 충족) |
| 요청 처리기 | 주 그룹 `0x96C9CC` 에 `0x6FABB0` 로 등록, `thiscall(ecx=연결, 패킷) retn 4` | 정의에 있는 id 이고 레벨(CharacterInfo +40, u16)이 범위 안 → 횟수 +1(메모리 + `RAY_AddPlayEventLog` 비동기) → `PrUpdatePlayEvent{id}`. 그 밖 → 응답 없음. **모든 경로에서 패킷 참조를 정확히 1번 해제** | 처리기 규약 `[GS.handler]`(문서 인용), 레벨 오프셋 정적 확인(`0x6AB661: 66 8B 51 28`, 연결 +0xAE0 `0x5511EA`) |
| 필드 입장 쓰기 디투어(기존 유지) | `0x440E30 thiscall(패킷, 직렬화기) retn 4`(`0x440EA8 C2 04 00`) | vtable `0x8D699C` 패킷이 선택 캐릭터 연결에 쓰이면 "방문" 시작 표시 | 0.2~0.4 와 동일(실기에서 돌던 경로) |
| onPacket 디투어(기존 유지, 내용 변경) | `0x552830 thiscall(연결, 패킷) retn 4`(`0x55305C C2 04 00`) | 방문 표시 뒤 그 연결의 첫 패킷에서 "입장" 콜백(연결·캐릭터당 1회), 이후 1초에 1번 "틱" 콜백. **요청 소비는 여기서 하지 않고** 원래 함수로 넘긴다(주 그룹 처리기가 소비) | 정적 확인(프롤로그·ret) |
| 입장 시 | — | `RAY_GetPlayEventLog`(제한 대기) → 메모리 기록과 합침(이벤트별 큰 값) → `PcPlayEventLog`(없으면 count 0) | 명세 08 3절 |

"반드시 소비" 보장: 세 클래스 중 하나라도, 또는 처리기 등록이 실패하면 초기화 고리가 실패로 서버 기동을 끝낸다(0x627). 즉 "서버는 떴는데 `PqUpdatePlayEvent` 를 모르는" 상태가 없다. 등록된 클래스는 서버 디코더가 만들고, 주 그룹 `0x5E1160` 이 opcode 로 처리기를 찾는다(문서 인용: `dispatch-framework.md`). 그 전에 선처리 `0x6A6190`/`0x6823D0` 이 모든 패킷에 `dynamic_cast<QuestPacket/MissionPacket>` 을 하는데, DLL 이 만든 RTTI 기록으로 이 캐스트가 널을 돌려주고 `typeid` 가 DLL 의 타입 기술자를 돌려주는 것을 실제 컴파일러 런타임으로 시험했다(`play_class_under_real_rtti`, 단위. 580 EXE 의 VC8 런타임에서는 미확인).

회귀 시험: `play_request_always_consumed`(이벤트 1/미지 id/레벨 밖/캐릭터 없음/임의 id 5종 모두 해제 1회, 응답은 조건 충족 때만), `play_exe_bytes`, `play_bodies`, `play_class_under_real_rtti`, 이미지 시험의 디투어 검사.

명세와 다른 점:
- 서버 정의를 XML 파일에서 읽지 않고 `play_codec.cpp` 에 넣었다(id 1, 레벨 1~5, maxCount 0 — KR `playeventlist.xml` 의 유일한 이벤트). 서버에 jmd/XML 판독기가 없어서다. 이벤트를 늘리려면 이 표를 고친다.
- [GS.hook.select](캐릭터 선택 직후 고리, 위치 미확인 F-NM-4) 대신 위 "입장" 고리를 쓴다. 직전 실기(`verify-20261125\native-stage2-live.md` C2)에서 `PcPlayEventLog` 17.16s → `PqUpdatePlayEvent` 18.07s 순서로 돌던 그 시점이다.
- 예전 구현은 방문당 1회만 세고 이벤트 1만 응답했다. 지금은 요청마다 +1 한다(명세 "누적 실행 횟수").

## 3. 보너스 캡슐(기능 02)

| 지점 | 주소·규약 | 하는 일 | 근거 |
| --- | --- | --- | --- |
| 클래스 3개 등록 | 위와 같은 방식 | `PqBonusCapsule 0x28AE0595`(읽기 u8 +20, u32 +24, u8 +28, u32 +32), `PrBonusCapsule 0x28BB0596`(쓰기 u8,u32,u8,u32,u32), `PcUpdateBonusPoint 0x41E60727`(쓰기 u8,u8,u16,u16,u16,u8 = 9바이트) | 627 `0x43DFB2`/`0x43E103`/`0x43088B`(layout 도구, 정적 확인), opcode 단위 |
| 요청 처리기 | 주 그룹 등록 | `bonus_open`(cost 1↔19985, 5↔19984, 점수 ≥ cost) → 레인 추첨 → `[GS.money]` → 점수 차감·저장 → `PrBonusCapsule{0, inv, cell, 0, rain}` → `PcUpdateBonusPoint`(mode 2). 그 밖 전부 `PrBonusCapsule{1}`. 모든 경로에서 응답 1회·해제 1회 | 명세 02 3절 |
| `[GS.money]` 호출 | `0x533B80 thiscall(ecx=연결+0xAE0, u8 MoneyType, int delta, 연결, u8 flushOnly) retn 10h` → al | `SetCharacterMoney` 실행 + `PcUpdateMoney` 송신 | 정적 확인: 프롤로그, `0x533E43 … C2 10 00`, 첫 인자를 바이트로 읽어 4와 비교(`0x533B98`), 호출자 `0x5B7CC0` 의 `add ecx,0AE0h / call` |
| 입장 | "입장" 고리 | 메모리에 없으면 `RAY_GetBonusCapsule`(제한 대기) → 날짜 넘김 처리 → 패킷 2개: `{0점, active, 시각, 1200, mode 0}` 다음 (점수≠0이면) `{점수, active, 시각, 1200, mode 2}` | 627 처리기 `0x5B4D36` 정적 확인(idasql `cl-e`): mode 2 는 시각(+3996)을 저장하지 않고, 점수≠0·mode 0/1 은 "획득" 문구를 찍는다 → 문구 없이 시각과 점수를 둘 다 넣으려면 2개가 필요 |
| 적립 | "틱" 고리 | 같은 연결에서 1200초 지나면 `bonus_earn` → 저장 → 점수 얻었으면 mode 0("캡슐점수 1 획득"), 아니면 mode 2 | 규칙 문구 |
| 시각 필드 | — | `{u16 1900-01-01 부터의 일수, u16 시×900+분×15+초/4}`, 값 = 현재 20분 구간이 시작된 서버 현지 시각 | 627 `0xD5F6B7`/`0xD5F7C9`/`0xD5F76F`, 종료 확인창 `0xAEE159` 가 `interval/60 − (지금 분 − 시각의 분)` 을 표시(정적 확인). 명세의 "{접속 후 경과 분, 0}" 은 틀렸다 |

타이머는 DLL 스레드가 아니라 onPacket 틱이다: 1200초가 지난 뒤 그 연결의 다음 패킷(위치·keep-alive)에서 적립된다. 명세의 `[GS.post]`/`[GS.ereg]`(세션 이벤트 게시)는 쓰지 않았다. (다른 구현자의 `s4::at_tick`(타이머 6101 기반)이 들어오면 그쪽으로 바꿀 수 있다.)

## 4. 퀘스트 자동완료(기능 03, B05 자동완료 경로, N07 해소)

| 지점 | 주소·규약 | 하는 일 | 근거 |
| --- | --- | --- | --- |
| 클래스 4개 등록 | 위와 같은 방식(**QuestPacket 을 상속하지 않음**: 상속하면 선처리 `0x6A6190` 이 가져가 주 그룹에 닿지 않는다) | `PqQuestAutoCompletePointAdd 0x96450AB8`(u32, 8B, 8B, u32), `PcQuestAutoCompletePoint 0x760709A1`(u8, u32), `QqTalkNpcAutoComplete 0x58A90841`(u32, u32), `QrTalkNpcAutoComplete 0x58BD0842`(빈 문자열 3, 빈 목록 3, u32 a, u32 b) | 627 `0x43E289`/`0x4163A3`/`0x424030`/`0x42A601`(layout 도구·문서, 정적 확인), 627 쪽 기반 클래스가 `the::Packet`(layout 도구) |
| QqReward 본문(기존 `0x433260` 디투어, `h_wire.cpp`) | — | `normalize_quest_reward_auto`: 끝 u8 가 0/1 이면 떼고 580 본문으로(전에는 1 이면 버림). 1 이면 그 패킷 객체를 스레드 지역 변수에 기억 | 골든·기존 정규화와 대조(단위) |
| QqReward 처리기 디투어 | `0x698070 thiscall(ecx=퀘스트 객체, 연결, 패킷) retn 8`(`0x69888D … C2 08 00`); 퀘스트 그룹 `0x96CBA0` 에 `0x695F30` 이 등록 | 기억된 자동완료 요청일 때만 관문: 잔액 < 1 → 패킷 해제 + `PcQuestAutoCompletePoint{0, 잔액}`. 잔액 ≥ 1 → 상태(+12) 0 이면 1 로 → 원래 처리기 → 상태가 2 가 됐으면 −1 점 + `{2, 잔액}`, 아니면 상태 복구 + `{0, 잔액}` | 정적 확인: 프롤로그 9바이트, `0x698085: movzx ecx,[eax+0Ch] / cmp ecx,1`, 의사코드(상태 1 일 때만 보상, 성공 시 2). 상태 값 0/1/2/3 의 의미는 `0x697E10`·`0x697F80`·`0x6988A0`(정적 확인) |
| 충전 처리기 | 주 그룹 등록 | 요청의 c(없으면 b)를 아이템 인덱스로 현재 인벤토리에서 찾고(`0x5319E0`), 레코드 +24 의 ItemID 가 요청 a 와 같고, 정의가 있으면(`0x483610`) 삭제(`0x55EB60` → `0x5396C0`) → +5 점 → `{1, 잔액}`. 실패 → `{0, 잔액}` | 서버 아이템 사용 처리기 `0x587530` 의 같은 순서를 따름(정적 확인: 호출 지점 바이트 `0x58769A`, `0x58773F`, `0x587C98`, `0x587CC6`) |
| `0x5319E0` | `thiscall(ecx=연결+0xAE0, u32 인벤토리 idx(=연결+0xAE4), u32 인덱스 하위, 레코드64*) retn 0Ch` → al | 인덱스 상위 dword 가 0 인 항목만 찾음 | 정적 확인 |
| `0x483610` | `thiscall(ecx=0x9649A8, 정의** out, ItemID) retn 8`, out 은 참조 1 보유 → `0x401CE0` 로 해제 | | 정적 확인 |
| `0x55EB60` | `thiscall(ecx=연결, 인덱스 하위, 상위, u8 IsUserAction=2) retn 0Ch` → al | `DelCarInventoryItem` | 정적 확인 |
| `0x5396C0` | `thiscall(ecx=연결+0xAE0, 연결, 인벤토리 idx, 하위, 상위) retn 10h` | 메모리에서 제거 + `PcRemoveInvenItem` 송신 | 정적 확인 |
| 대화 처리기 | 주 그룹 등록 | 퀘스트 정의가 있고(`0x6A03B0`) 잔액 ≥ 1 → `QrTalkNpcAutoComplete{a = questId, b = 0}`. 아니면 `{0, 0}` + `PcQuestAutoCompletePoint{0, 잔액}` | 아래 |
| `0x6A03B0` | `thiscall(ecx=0x96C8E8, questId) retn 4` → 정의 또는 널. **ecx 는 주소 0x96C8E8 자체**(`0x69844D: B9 E8 C8 96 00`), 그 안의 값이 아니다 | | 정적 확인 |
| 입장 | "입장" 고리 | `RAY_GetQuestAutoPoint`(제한 대기) → `PcQuestAutoCompletePoint{0, 잔액}` | 627 `0x5B505B`: kind 1·2 만 문구(정적 확인) |

명세와 다른 점(근거 있음):
- **`QrTalkNpcAutoComplete` 의 a/b**: 명세는 a = 0, b = questId. 실제로는 627 처리기 `0xCB4531` 이 b(+72)를 퀘스트 매니저 +312 에 넣고 이것이 다음 `QqReward` 의 +24("이어 받을 다음 퀘스트")로 돌아온다. 580 처리기 `0x698070` 은 +24 ≠ 0 이면 `0x6A03B0` 결과를 **널 검사 없이** 역참조한다(의사코드 681행 이후). 그리고 `0xB6385D` 는 a(+68)로 퀘스트를 찾아 보상창을 연다. 그래서 a = questId, b = 0 이다(정적 확인, idasql `cl-e`).
- **목록 L1(QuestInfo)을 싣지 않는다**: 보상창은 클라이언트가 a 로 자기 퀘스트 데이터에서 만든다(`0xB6385D`, 정적 확인). 서버의 QuestInfo 생성(`0x49F650` 외 6개 함수)을 DLL 이 흉내 낼 필요가 없어졌다. 대화 문자열 3개도 빈 값이다(NPC 이름 줄이 비어 보일 수 있음, 미확인).
- **팩터리 `0x4331A0` 의 new 0x30→0x34 를 하지 않는다**: 플래그는 객체가 아니라 스레드 지역 변수(패킷 포인터 + 플래그)에 둔다. 읽기와 처리기가 같은 스레드의 같은 onPacket 호출 안에서 이어지기 때문이다(추론: 수신 루프 구조).
- 충전 아이템의 종류(클라이언트 사용 타입 13)를 서버가 검사하지 않는다. 580 아이템 정의의 해당 필드를 확정하지 못했다(정의 +22 범주를 로그에만 남긴다). 정의가 있는 아이템이면 무엇이든 5점으로 바뀐다 — 알려진 구멍.
- 충전량은 고정 5(csv 의 "정의 값 +24 가 1..100 이면 그 값" 은 +24 의 폭·의미 미확인이라 쓰지 않음).

## 5. 임의 규칙 목록(원본 627 서버 규칙을 모름)

| 기능 | 항목 | 값 | 출처 |
| --- | --- | --- | --- |
| 08 | 서버 기간 검사 | 안 함 | csv |
| 08 | 서버 조건 | 레벨 1~5 만 | csv(XML) |
| 08 | 정의 위치 | DLL 에 내장 | **임의(명세와 다름)** |
| 08 | 기록 최대 | 캐릭터당 이벤트 16종 | 임의 |
| 02 | 간격 1200초, 하루 10점, 04:00 초기화 | 규칙 문구 | csv |
| 02 | 보유 상한 50(넘는 적립은 당일 횟수만 세고 버림) | 임의 | csv |
| 02 | 실버 100(30%)·1,000(30%)·5,000(20%)·10,000(12%)·100,000(6%)·1,000,000(2%), 골드 = ×6, 아이템 보상 없음 | 임의 | csv |
| 02 | **MoneyType 12** | csv 는 161. 작업 DB 의 `SetCharacterMoney` 는 `@MoneyType = 12` 일 때만 잔액을 바꾼다(9절). 161 이면 한 푼도 안 들어가므로 12 로 했다 | **임의(csv 와 다름)** |
| 02 | 적립 시점 | 1200초 뒤 첫 패킷 | 임의 |
| 03 | 충전 5점/개, 비용 1점, 상한 9999, 목표 미완료 허용, kind 0/1/2 | 임의 | csv(충전량만 다름) |
| 03 | 조건 실패 시 대화 응답 | `{a=0,b=0}` + 잔액 통지 | 명세 3절 |
| DB | 대기 상한 1500ms, 로그인 3초, 질의 5초, 재시도 2·4·8·16·30초, 보류 쓰기 2048건 | 임의 | — |

## 6. DB 접속 방식: 결정과 근거

**결정: 서버가 이미 들고 있는 게임 DB 커넥터를 서버 메모리에서 읽어, 같은 값으로 DLL 이 ODBC 연결을 따로 연다.** ini 에 접속 정보를 두지 않는다.

- 580 GS 는 자기 `config.xml` 에 DB 가 없고 CS 가 내려 준 slaveNote 로 `the::DbConnector` 를 만든다(`0x4E993A call 0x508EB0` → `0x4D1F20` → `0x766720`; 초기화 고리 `0x4EA989` 보다 앞, 정적 확인).
- 위치(정적 확인, `hook_table_db.h` 가 바이트로 고정):
  - `0x964054` = 게임 DB 수, `0x964058` = 8바이트 원소 배열 {game, log}; 서버는 `CharacterID % 수` 로 고른다(`0x55127F: mov eax,[0x964058] … div [0x964054]`). DLL 도 같은 식으로 고른다(게임 DB 가 여럿이면 SQL 을 각각에 설치).
  - 커넥터 +68 = 59(DATASOURCE)/BSTR +112, +120 = 233(CATALOG)/+164, +172 = 12(USERID)/+216, +224 = 9(PASSWORD)/+268 (`0x7667FC`, `0x766821`, `0x766827`, `0x76684F`, `0x766858`, `0x766883`, `0x76688C`, `0x7668B7`). 읽을 때 속성 id 와 VT_BSTR 를 다시 확인하고 다르면 연결하지 않는다.
- 버린 대안: (a) 서버 DB 계층 `0x764010`/`0x551300` 재사용 — DbSp 파생 객체(vtable, 인자 바인더)를 DLL 이 흉내 내야 하고 명세 4절이 위험하다고 본 방법. (b) ini — 같은 값을 두 군데에 두게 되고 "EXE 만 켜면 동작" 에 어긋난다.
- 드라이버: `SQL Server`(모든 Windows 에 32/64 비트로 있고 서버가 쓰는 SQLOLEDB 와 같은 세대) → 없거나 실패하면 `ODBC Driver 17`, `18`(Encrypt=no), `Native Client 11.0`. 이 PC 의 32비트 드라이버는 `SQL Server` 하나뿐이다(레지스트리 확인). `[db] driver=` 로 먼저 시도할 이름을 줄 수 있다(선택).
- 구조: 작업자 스레드 1개가 ODBC 핸들을 전부 소유. `db::call`(동기, 최대 1500ms 대기; DB 가 끊긴 것으로 알려진 동안과 연결 시도 중에는 즉시 false), `db::post`(비동기 쓰기; 끊긴 동안은 최대 2048건 보관했다가 순서대로 재전송). 끊긴 연결은 그 작업 안에서 1회 재접속, 실패하면 2·4·8·16·30초 간격. 초기화 고리에서 스레드를 띄우고 접속을 미리 건다.
- 수신 스레드가 막히는 최대: 캐릭터 입장 때 기능마다 1회씩 3회 × 1500ms(DB 가 살아 있는데 느릴 때만). 그 밖의 경로는 메모리 값 + 비동기 쓰기.
- DB 가 없을 때(미설치·끊김): 세 기능은 프로세스 메모리 값으로 계속 동작하고(재시작 시 소실), 로그에 `db:` 줄이 남는다(처음 5건, 이후 100건마다).
- 한계: 프로세스가 죽을 때 큐에 남은 쓰기는 사라진다. DLL 연결은 새 `RAY_` 테이블만 다룬다(돈·아이템·퀘스트 상태는 서버 함수로만 바꿈).

읽기 전용 실접속 시험을 다시 돌리려면: 환경 변수 `RC627_DB_LIVE=서버|DB|로그인|비밀번호`(CS `config.xml` 의 gameDb 값)를 주고 `build\bin\gs_tests.exe backup-original\GameServer\GameServer.exe`. 없으면 건너뛴다.

## 7. 설치할 SQL 과 순서

1. 서버 7종 정지.
2. `python install-ray-features627.py`(dry-run; pyodbc 가 있는 `TOOLS\raycity-stack\python-env`) — 문제 0 확인.
3. `python install-ray-features627.py --apply --servers-stopped` — GameDB00 한 트랜잭션: 테이블 `RAY_BonusCapsule`·`RAY_QuestAutoPoint`·`RAY_PlayEventLog`(S1~S3, 승인된 그대로) 생성, 프로시저 6개(`RAY_GetBonusCapsule`, `RAY_SetBonusCapsule`, `RAY_GetQuestAutoPoint`, `RAY_AddQuestAutoPoint`, `RAY_GetPlayEventLog`, `RAY_AddPlayEventLog`) 생성, 서버 SQL 로그인으로 실행 검증(음수 캐릭터 id, 롤백), 커밋. 증거 `kr-db-recovery-batches\ray-features.json`. 기존 프로시저가 있으면 `verify-20261125\pre-install-defs-ray\` 에 저장 후 ALTER.
4. 새 DLL 배치(검증 담당). 다른 SQL 과의 순서 의존은 없다. S1~S3 외의 테이블은 만들지 않았다.

설치 전에도 DLL 은 뜬다(프로시저 호출이 실패로 돌아오고 메모리로 동작).

## 8. 실기에서 볼 지점

로그는 `log\rc627_gs.log`.

1. 기동: `init ring: db done`, `db: worker started; 1 game DB(s); game DB 0 = server 'tcp:127.0.0.1,14330', database 'GameDB00', login …`, `db: connected, game DB 0, DRIVER={SQL Server};…`, `reg: class 'PqUpdatePlayEvent' registered, opcode 0x3B6606BC` 외 9개 클래스, `reg: handler … registered` 4줄. 하나라도 실패하면 서버가 0x627 로 끝난다.
2. **회귀(가장 먼저)**: 필드 입장 → `play event: PcPlayEventLog sent, character …` → `play event: PqUpdatePlayEvent{1} character … level 1: answered with PrUpdatePlayEvent` → 5분 유지, `decode packet[3b6606bc] failed`·`Wrong Recv Packet` 없음. 설치 후 `RAY_PlayEventLog` Value 증가.
3. 보너스: 입장 시 `bonus: entry, character …`; 캡슐 대화상자 점수; 20분 뒤 "캡슐점수 1 획득"; 실버 클릭 → `bonus: PqBonusCapsule{cost 1, …}: result 0, rain N`, "N 레인" 문구, `PcUpdateMoney`; 종료 확인창의 "N분을 더 플레이하시면…" 값. 시험을 빨리 하려면 `RAY_BonusCapsule` 에 점수를 넣고 재접속(서버 정지 중에).
4. 자동완료: 설정 키 `QuestAutoComplete` 가 켜진 클라이언트에서 입장 시 `quest auto: entry … N point(s)`; 충전 아이템 사용 → `PqQuestAutoCompletePointAdd{…}: charged (item …, category …)`(category 값을 기록해 두면 종류 검사를 넣을 수 있다), 아이템 소멸; 자동완료 버튼 → `QqTalkNpcAutoComplete{…}: dialog sent` → 보상창 → 확인 → `QqReward{quest …, autoComplete} … quest state 0 -> 2: rewarded, one point taken`, `QrReward` 수신.
5. 확인할 불확실점: (a) `0x569B90`(보상 지급)이 목표 미완료 퀘스트에서 실패하거나 강제 로그아웃하는지, (b) 빈 문자열 `QrTalkNpcAutoComplete` 로 창이 정상인지, 조건 실패 `{0,0}` 에서 창이 닫히는지, (c) 충전 요청의 b/c 중 무엇이 인벤토리 인덱스인지(로그의 b·c 값과 `charged` 여부), (d) mode 0·점수 0 패킷이 정말 문구 없이 시각만 저장하는지, (e) 서버 프로세스 안에서 ODBC 가 CS 중계 포트로 붙는지(시험 프로세스에서는 붙었다).

## 9. 못 한 것 · 알아 둘 것

- 실기 전부(0절).
- **`SetCharacterMoney` 가 `@MoneyType = 12` 일 때만 잔액을 바꾼다**(GameDB00 에 설치된 정의를 SELECT 로 읽음, 2026-11-25). 다른 타입은 현재 잔액만 돌려준다. 즉 `[GS.money]` 를 타는 다른 보상(퀘스트 1, 경기 등)도 이 DB 에서는 돈이 안 들어갈 수 있다. 이번 범위 밖(기존 프로시저)이라 고치지 않았다 — sql-impl 확인 필요. 고쳐지면 `kBonusMoneyType` 를 161 로 되돌려도 된다.
- 보너스 캡슐 아이템 보상, 자동완료 충전 아이템 종류 검사, 충전 아이템 묶음 수량 처리(행 하나를 통째로 지운다)는 없다.
- `gs_image_test` 에 세 기능의 처리기를 실제 서버 코드로 돌리는 경우는 넣지 못했다(등록기가 STLport 맵을 필요로 함). 이미지 시험은 이번에 추가한 EXPECT 32곳·디투어 3곳(0x440E30, 0x552830, 0x698070)이 원본 바이트에 적용되는 것까지다.
- 영역 의존: `bonus`·`questauto` 의 입장 패킷과 적립은 `play` 의 고리(스위치 `play_event`)에 달려 있다. `quest_reward` 가 꺼져 있으면 자동완료 보상은 동작하지 않는다.
- `h_time.cpp` 의 play 선택기 분기, `gs.h` 의 `kStampScalarSubstitute` 는 죽은 코드가 됐다(남의/공용 파일이라 두었다).
