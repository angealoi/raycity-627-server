# 네이티브 5차 후속: 선물 완료 · 퀘스트 보상 크래시 판정 · GS/AA SetSystemTime · AA 48칸 수신 · 정리

작성 2026-11-25, 구현 담당. 대상 `native627\`(`rc627gs.dll` 소스, `rc627aa.dll` 소스 0.4.0). 상태 표기: `정적 확인`(원본 EXE 바이트·의사코드에서 직접 읽음) / `단위`(단위·이미지 시험 통과) / `실기 확인` / `추론` / `미확인`.

## 0. 먼저: 무엇이 확인됐고 무엇이 남았나

- **실기 확인된 것: 없음.** 서버·클라이언트·Frida 를 띄우지 않았다. 아래 어느 것도 "고쳐졌다"가 아니다. 전부 정적 확인 + 단위/이미지 시험이다.
- `build.cmd test` 통과(로그 `native627\build\build_round5.log`): `gs_tests` 14123 검사 0 실패, `gs_image_test` 352 검사 0 실패(원본 GS 이미지에 DLL 을 올려 **101 patches applied**), `check_hooks` 31표 300곳(디투어 49) 일치, capstone 인터프리터로 디투어 프롤로그 49곳 해독 통과, 에이전트 시험 전부 통과.
- AA 는 별도 수동 시험(`tests\aa_image_test.cpp`, 4.3절): 원본 AuctionAgent 이미지에 `build\bin\rc627aa.dll` 을 올려 **11 patches applied**, 25 검사 0 실패.
- `dist\gs`, `dist\aa`, `dist\pinned-*`, `WORK\server\`, LocalDB(쓰기)는 건드리지 않았다. **주의**: `build.cmd test` 는 끝에서 `build_agents.cmd` 를 불러 `dist\ta|ma|ca|cs\rc627*.dll` 을 다시 복사한다(이번에도 06:26 에 다시 복사됨; 그 소스는 건드리지 않았고 `WORK\server\` 에는 아직 배치돼 있지 않다). 완료 기준이 `build.cmd test` 라 피할 수 없었다.
- DB 는 SELECT 만 했다(프로시저 인자 목록 조회 1회).

## 1. 선물(D1) — 원인 판정과 구현

### 1.1 원인 (정적 확인)

580 KR 선물 흐름(GS):

| 단계 | 주소 | 하는 일 |
| --- | --- | --- |
| PqGiftStock 처리기 | `0x622FD0` thiscall(연결, 패킷) `ret 4` | 이름 길이 < 2 → PrGiftStock{1}. 상품 조회(`0x4A9EC0`, 관리자 `0x964C60`, 요청 +20) 후 가격(+80) == 0 → {4}. 아니면 연결 vtable 칸 22(`0x623250`) |
| PqGiftCar 처리기 | `0x623900` 같은 규약 | 이름 길이 < 2 → PrGiftCar{2}. 아니면 칸 23(`0x623A60`) |
| 칸 22 / 23 | `0x623250` / `0x623A60` | `NW_GetCharacterName2CharacterInfo` 로 받는 사람 조회 → (차: `0x624140` 중복 선물 검사) → **PcGiftPending 송신**(`0x62381E` / `0x624057` 의 `call 0x7625A0`) → 받는 사람 ID 를 요청 +32 / +36 에 적고 요청을 연결 `+0xE94` 에 보관. 특수 계정 분기(설정 `0x506520`, AccountState 255)만 PcGiftPending 없이 곧바로 `0x624420` 호출 |
| 완료 A: PcGiftConfirm 처리기 | `0x624420` | 보류가 PqGiftStock 이면 `0x6247B0`, 아니면 `0x624B90` → 결과를 **PrGiftStock** 으로 송신(차 선물도 PrGiftStock) → 보류 해제 |
| 완료 B: 결제 서버 경유 | CS 의 PqSlaveGift 처리기 `0x520620` → `연결->0x6253A0(CStringW* NWTID, NWSaleID, 받는 사람)` `ret 0Ch` | 보류 PqGiftStock → PrGiftStock, PqGiftCar → **PrGiftCar**. 받는 사람이 보류 요청의 값과 같아야 함. 캐시 상품(+76 == 2)이 아니면 오류 9 |
| 지급 | `0x6247B0`(요청 +20 상품) / `0x624B90`(요청 +24 상품) | 상품 +76 == 2(캐시) → 칸 24 `0x624FF0` = `NW_GiftCashItem`; == 1(게임머니) → `0x624D20` = `GiftItem`(아이템만. **차는 캐시 상품이 아니면 결과 1**: `0x624C04 cmp 2`) |

627 클라이언트(정적 확인, `cl-b`):

- PcGiftPending 처리기(`0xC4A263` ShopStage, `0xC3B795` CarShopStage2)는 상점 스테이지에서만 구독되고, "…에게 선물하시겠습니까"(`stGiftAnswer`) 확인창을 띄운다.
- 확인창의 예(`0xC46468` → `0xC4A440(this, 1)`): 상품이 **캐시(+76 == 2)이고 KR 이면** 결제 창 호출 `0xA62D49`(외부 창 핸들 `0x119128C` 로 `WM_COPYDATA(0x4A)` 송신), 그 호출이 실패하면 **PqGiftCancel**. 그 밖(게임머니)은 **PcGiftConfirm**. 아니오도 PqGiftCancel(같은 본문).
- 결과 처리기 PrGiftStock `0xC4999F` / PrGiftCar `0xC3BAD4` 는 PcGiftPending 을 거쳤는지 보지 않는다(요청 시 세운 `this[988]`, 상품 `this[248]` 만 봄).

판정:

1. **5차 실기에서 PrGiftCar 가 안 온 직접 원인 = 완료를 보낼 주체가 없었다.** 하니스(`giftcar3.py`)는 필드에서 패킷만 주입했고(PcGiftPending 은 상점 스테이지가 없어 클라이언트가 버림), PcGiftConfirm 을 보내지 않았으며, 캐시 선물의 완료 주체인 결제 서버(PqSlaveGift)는 없다. `정적 확인` + 실기 로그(`adapt gift_car` 뒤 무소식)와 일치.
2. 하니스가 보낸 요청은 `+24 = 0` 이었다. 580 은 차 선물의 상품을 요청 **+24(u32)** 로 찾으므로(`0x624BA8 mov edx,[ecx+18h]`) 그 요청은 PcGiftConfirm 을 보냈어도 PrGiftStock{1} 로 끝났을 것이다. `정적 확인`.
3. 실제 627 클라이언트로 해도 캐시 선물은 끝나지 않는다: 확인창 → 결제 창 호출 실패 → PqGiftCancel. `정적 확인`(클라이언트 분기), 실기 미확인.

### 1.2 구현 (스위치 `cash_gift`, 영역 `cash`)

규칙(**임의**: 627 서버의 규칙을 모름): **캐시 상품의 선물은 서버가 받는 사람을 찾는 즉시 지급한다.** PcGiftPending 은 보내지 않고(클라이언트의 확인창은 PqGiftCancel 로밖에 끝날 수 없다), 서버 자신의 `0x6253A0` 을 DLL 이 만든 구매 ID(`RAY` + 12자리, 캐시 구매와 같은 것)로 부른다. 결과는 580 코드가 PrGiftStock / PrGiftCar 로 보낸다. 580 자신의 특수 계정 분기와 같은 순서(확인창 없음, 즉시 응답)다. 게임머니 선물은 손대지 않는다(PcGiftPending → 클라이언트 PcGiftConfirm → `0x624420`: 원래 완결돼 있는 경로).

| 지점 | 주소·규약 | 하는 일 |
| --- | --- | --- |
| 처리기 디투어 2 | `0x622FD0`(9바이트 `55 8B EC 81 EC 98 00 00 00`), `0x623900`(6바이트 `55 8B EC 83 EC 58`) | 원래 처리기 전에 상품을 조회(`0x4A9EC0` thiscall(ecx=0x964C60, out**, id) `ret 8`, 참조는 `0x401CE0` 로 해제)해 캐시 여부를 연결별로 기록 → 원래 처리기 → "이번 실행에서 PcGiftPending 을 막았으면" `0x6253A0(연결, &CStringW, saleId, 보류 요청의 받는 사람)` → 보류가 남았으면 해제(`0x795050`) → 잔액 통지(PrGetCashBalance) |
| 송신 필터 2 | `0x62381E`, `0x624057` 의 `call 0x7625A0` 교체(thiscall(연결, 패킷) `ret 4`) | 캐시 선물 실행 중이고 패킷이 PcGiftPending(vtable `0x8D9C98`)이면 큐에 넣지 않고 참조만 해제(`0x7625A0` 이 끝에서 하는 것과 같음). 그 밖은 원래 함수 |
| 보호 | `0x6230E7` | **580 결함**: PqGiftStock 처리기가 방금 찾은 상품 포인터를 null 검사 없이 읽는다(`mov eax,[ebp-0Ch] / cmp dword [eax+50h],0`). 이름이 2자 이상이고 상품이 없으면 DLL 이 PrGiftStock{2} 로 답하고 요청을 해제, 원래 처리기는 돌리지 않는다. 정적 확인(바이트). 서버가 그 예외를 어디서 잡는지는 미확인 |

프로시저 계약(SELECT 로 설치본 확인, `정적 확인`): `NW_GiftCashItem` 12인자(@CharacterID, @CharacterLevel, @BuyCharacterID, @GiftMessage, @GiftValue, @NWTID, @NWSaleID, @NWCashBalance, @StockID, @Price, @CreateDate, @Result OUT) = `contracts-part3.csv` 67행 = `live-fixes627c.sql` 정의. 서버의 결과 매핑(`0x624FF0`): @Result 0 → 0, 3 → **6**, 그 밖·exec 실패 → 2. `GiftItem` 9인자도 계약(66행)과 같다. 두 프로시저의 실제 실행은 하지 않았다.

정적 확인으로 남기는 사실: 580 은 차 선물(PqGiftCar)을 캐시 상품에만 허용한다(게임머니 상품이면 결과 1). 바꾸지 않았다. 627 클라이언트가 게임머니 차 선물을 UI 에서 허용하는지는 미확인.

## 2. 퀘스트 보상 직후 클라이언트 종료(F2) — 판정

(a) **580 처리기는 목표 미완료 퀘스트의 보상을 거부한다.** `정적 확인`: `0x698085 movzx ecx,byte [eax+0Ch] / cmp ecx,1 / je 0x6981DB`. 퀘스트 객체 `+12` = 0 목표 진행 중, 1 목표 완료(`0x697F80` 이 1 로 만들고 QcComplete 송신), 2 보상 끝. 1 이 아니면 `QrReward{퀘스트, result 2, QuestInfo 없음, 빈 목록}` 만 보내고 보상 함수 `0x569B90`(호출 `0x698335`)에는 가지 않는다. 5차 실기의 응답도 그것이다: 캡처의 객체 +24 바이트가 `0x02`(`client-a.ndjson` 2520행의 둘째 워드 `0x6EDDB002`; 2519행은 판독 전 객체), DB 상태 불변. → 서버 수정 없음(시험 `quest_reward_refusal_exe_bytes` 로 바이트 고정).

(b) **QrReward 본문은 580 writer 와 627 reader 가 같다.** `정적 확인`: GS write `0x4335A0` = u32 퀘스트, u8 result, u8 객체 유무(+28 이 null 이면 0), [QuestInfo], u32 개수 + 20바이트 원소(u32, u32, u32 개수 + 8바이트 원소(u32, u32)) ↔ 627 read `0x42957F` → `0x45A417`(u32) / u8 / u8 / 객체 / `0x4296B1` → `0x4284E1`(u32, u32, `0x4287C6` → `0x48EEE4` u32 u32). 거부 응답은 10바이트(퀘스트, 2, 0, 개수 0)로 형식 문제 없음. QuestInfo 꼬리 u16(D02)은 같은 writer 를 쓰는 QrStart 가 5차에서 실기 통과(F1).

클라이언트 처리(`0xCA5EA1`): result 2 는 보상 문구 루프를 건너뛰고, 퀘스트 창(이름 문자열 `0x1084100`)이 열려 있을 때만 `0xB62141` 이 `stQuestRewardAgain` 대화상자를 띄운다. 필드에서는 아무 일도 없다. 크래시 지점이 아니다(`정적 확인`).

**크래시 원인 판정(추론, 근거 강함): 하니스가 주입한 QqReward 객체다.** `verify-20261124\pkt-scn.js` 43~45행은 `vec` 필드를 `Memory.alloc(Math.max(1, n*stride))` 로 만든 Frida 메모리에 begin = end = cap 으로 쓴다. 항목이 0개(`items: []`, 이번이 처음)여도 포인터는 null 이 아니다. 클라이언트가 송신 후 패킷을 없앨 때 STLport 벡터 소멸자가 `deallocate(begin, cap - begin = 0)` 을 부르고, 크기 0 은 노드 할당기의 자유 목록 색인 −1 이 된다(목록 배열 앞을 덮어씀). 2.4초 뒤 access violation 이 **`stlport.5.1.dll` 안**(읽기 주소 `0xE09DA880`)에서 났고 그 사이 수신 패킷이 없다는 것과 맞는다. 항목이 1개 이상인 기존 `vec` 주입(거래·선물 수락)은 크기 8 이상이라 색인이 유효해 문제가 드러나지 않았다. 확정하려면: 하니스가 빈 벡터를 0/0/0 으로 쓰게 고친 뒤 같은 요청을 다시 보낸다(9절).

## 3. GS·AA SetSystemTime 제거 (I01, I06, D8)

| 모듈 | 호출 | 앞의 push | 뒤 | 바꾼 것 |
| --- | --- | --- | --- | --- |
| GS | `0x51FDEE` (PrCenterHello `0x51FCD0`) | `0x51FDE7 mov ecx,[ebp-4] / add ecx,1Ch / push ecx` | `mov edx,[ebp-4]` | `FF 15 AC 20 8D 00` → `58 31 C0 40 90 90` |
| GS | `0x51FF46` (PcCenterTimeSync `0x51FF30`) | `0x51FF3F … add ecx,14h / push ecx` | `cmp dword [ebp+8],0` | 같음 |
| AA | `0x4023FD`, `0x40242A` (PrCenterHello `0x402350`) | `add eax,1Ch / push eax`, `add edx,1Ch / push edx` | `mov ecx,[ebp-4]`, `mov eax,[ebp-38h]` | `FF 15 10 B0 69 00` → 같음 |
| AA | `0x402536` (PcCenterTimeSync `0x402520`) | `add ecx,14h / push ecx` | `cmp dword [ebp+8],0` | 같음 |

`정적 확인`: 임포트 표에서 GS `0x8D20AC`, AA `0x69B010` 이 `KERNEL32.dll!SetSystemTime`, 그 칸을 부르는 `FF 15` 가 파일에 정확히 2곳 / 3곳(시험이 파일 전체를 검색), 호출마다 push 1개(stdcall 인자 1개), 호출 뒤 eax 를 읽지 않음. `단위`: 교체 6바이트를 실행해 스택 균형·eax = 1 확인(nop 6개면 4바이트 불균형으로 검출되는 것도 확인). GS 는 새 영역 `systime`(스위치 `system_time`), AA 는 스위치 `system_time`. D8 의 16곳이 소스 기준으로 전부 닫혔다(RA 2 + TA·MA·CA 9 + GS 2 + AA 3).

## 4. AuctionAgent 48칸 수신 (B15 1단계)

### 4.1 한 것

`0x467C50`(cdecl(serializer, CarEquip*), `ret`; 호출자 2곳 `0x4428A2` PqMotorShowQueryExt read, `0x442F22` PqMotorShowRegister read, 둘 다 `add esp,8`)을 통째로 대체(디투어 6바이트 `55 8B EC 83 EC 10`, 트램펄린 미사용). 새 판독(`src\aa\wire_carequip.h`): 초기화는 `0x467560` 과 같게(바이트 0·1, +4 의 168바이트, +172 의 504바이트), 칸 0..41 은 원래대로 저장, **칸 42..47 은 읽고 저장하지 않음**, 칸 48 이상이 종결. 스위치 `car_equip_48`.

580 과 일부러 다른 점: 옵션 개수 n 이 3 을 넘으면 넘는 값은 읽고 버린다(580 은 다음 칸 옵션 자리에, 칸 41 이면 구조체 밖에 쓴다). 목록 항목 96개에서 멈춘다(580 은 종결 바이트가 나올 때까지 무한).

### 4.2 완전 지원에 필요한 지점 (하지 않음)

| 지점 | 내용 |
| --- | --- |
| 구조체 676 → 772 | `0x467560`(초기화, 호출 `0x4289EA`, `0x467875`, `0x467C59`)과 그 구조체를 품은 모든 객체: PqMotorShowQueryExt(+0x1C), PqMotorShowRegister(+0x28) 와 그 복사·보관처. 덤프에서 `+172` 또는 `0x2A` 를 쓰는 AA 함수가 40개 이상 나와 추리지 못했다(`0x4675B0`, `0x467860`, `0x467ED0`, `0x468140` 은 같은 구조체 계열로 보임: 추론) |
| 쓰기 `0x467D60` | 호출 `0x442910`, `0x44302E`. `for (i < 0x2A)` 희소 쓰기, 종결 255 |
| 전시 XML 생성 `0x42FB60` | `for (Value < 0x2A)` 로 `item` 생성(H05) |
| 저장 | 모터쇼 프로시저(`motor-show627.sql`)의 칸 범위 |

`미확인`: 627 클라이언트의 CarEquip 쓰기가 실제로 칸 42..47 과 종결 255 를 보내는지는 이번에 클라이언트에서 다시 읽지 않았다(patch-list B15 인용).

### 4.3 AA 시험

- `gs_tests.exe` 안: `aa_car_equip_*` 4개(580 본문, 627 본문, 한계, 원본 EXE 바이트), `systime_aa_exe_bytes`.
- `tests\aa_image_test.cpp`(수동, 파일 머리에 빌드·실행 줄; `build.cmd` 에는 아직 없음 — `build.cmd`/`build_agents.cmd` 는 내 수정 범위가 아니다): `gs_image_host.exe` 에 원본 AuctionAgent 이미지를 올리고 원래 `0x467C50` 을 먼저 실행(580 본문 41/41바이트, **627 본문 13/47바이트에서 정지** = 결함 재현) → DLL 로드(11 patches) → 같은 주소 실행(580 41/41, **627 47/47**, 칸 3 만 저장, 구조체 밖 불변), SetSystemTime 3곳이 교체 바이트. 임시 빌드 스크립트 `native627\build\aaimage.cmd`, 산출물 `build\bin-aaimage\`.

## 5. 정리

- `gs.h`: 쓰지 않는 `kScalarPacketVtbl`, `kOpPlayEventRequest/Reply/History`, `kStampScalarSubstitute` 삭제. `h_time.cpp`: opcode 선택기의 play 분기(`g_sel_play`)와 `play_event` 스위치 조회 삭제, 머리 주석 갱신. `h_play.cpp`: 그 분기를 설명하던 주석 삭제.
- `normalize_new_character`(`src\codec\login_codec.cpp`): 노트 문구 `627-only starter equipment discarded:` → `627-only starter equipment outside the 580 body:`, 주석을 현재 동작(슬롯 42..47 은 영역 `slot48` 이 처리기에 넘김)으로 교체, 낡은 TODO 삭제. `h_wire.cpp` 주석, `tests\gs_tests.cpp` 기대 문자열 2곳 같이 변경.
- `dist\gs\rc627.ini.sample`: `cash_gift`, `item_kind_dispatch`, `slot48_stats`, `slot48_newchar`, `slot48_default_equip`, `slot48_display_car`, `system_time` 줄 추가(DLL 은 갱신 안 함). 소스의 스위치 중 표본에 없는 것은 이제 폐기된 `play_event_db` 뿐.

## 6. 바뀐 파일 (`native627\`)

| 파일 | 변경 |
| --- | --- |
| `src\gs\h_cash.cpp`, `hook_table_cash.h`, `wire_cash.h` | 선물(1.2절): 처리기 디투어 2, 송신 필터 2, 미지 상품 보호, 스위치 `cash_gift` |
| `src\gs\h_systime.cpp`, `hook_table_systime.h`, `wire_systime.h` (새 파일) | 영역 `systime` |
| `src\gs\dllmain.cpp` | 선언 1줄 + 영역 목록 1줄(`systime`). 버전 문자열은 그대로(`0.7.0-stage4c`, 통합 담당 몫) |
| `src\gs\gs.h`, `h_time.cpp`, `h_play.cpp`, `h_wire.cpp`, `src\codec\login_codec.cpp` | 5절 정리 |
| `src\aa\dllmain.cpp` (0.3.0 → 0.4.0), `src\aa\wire_carequip.h` (새 파일) | `system_time`, `car_equip_48` |
| `tests\gs_tests_cash.cpp`, `gs_tests_quest.cpp`, `gs_tests.cpp` | 선물 시험 4개, QqReward 거부 분기 바이트, 노트 문구 |
| `tests\gs_tests_systime.cpp`, `gs_tests_aa.cpp`, `gs_tests_pe.h`, `aa_image_test.cpp` (새 파일) | SetSystemTime(GS·AA), AA CarEquip, PE 읽기 도우미, AA 이미지 시험(수동) |
| `README.md`, `dist\gs\rc627.ini.sample` | cash 행 수정 + `cash_gift` 행, `systime` 행, AA 0.4.0 단락, 스위치 줄 |

배치할 때: `build\bin\rc627gs.dll`, `build\bin\rc627aa.dll` 이 이번 소스다(`dist\gs`, `dist\aa` 는 이전 것 그대로). SQL 추가 없음.

## 7. 실기에서 다시 볼 지점

공통: `rc627_gs.log` 에 `call-replace ok gift_stock_pending_filter(0x62381E)`, `gift_car_pending_filter(0x624057)`, 디투어 `kGiftStockHandler`·`kGiftCarHandler`, `patch ok kSetSystemTimeHello`·`kSetSystemTimeSync`, `ready: 101 patches applied`, `area … FAILED` 없음. `rc627_aa.log` 에 `system_time` 3줄, `detour ok car_equip_48`, `ready: 11 patches applied`.

| 항목 | 조건 | 통과 기준 | 확인할 불확실점 |
| --- | --- | --- | --- |
| 캐시 아이템 선물 | 보내는 쪽 잔액 ≥ 가격, 상점에서 선물(또는 `PqGiftStock{+20 캐시 상품 StockID, 이름, 메시지}`) | 로그 `cash: PqGiftStock … PcGiftPending not sent, completed as RAY…: given`, rx 에 PcGiftPending **없음**, PrGiftStock{0}, PrGetCashBalance, `RAY_CashLog` 음수 1행, 받는 쪽 선물 행(`RC627_StockGift` +1) | 실제 UI: 확인창 없이 결과 문구(`stGiftSuccess`)가 뜨는지; 요청 없는 PrGetCashBalance |
| 캐시 차 선물 | `giftcar3.py` 를 고쳐 **`u32(24, <캐시 상품 StockID>)`** 로(지금은 0) | PrGiftCar{0}, 위와 같은 로그·DB | `+20`(u16)·`+24`(u32)에 클라이언트가 무엇을 넣는지(패킷 문서: +24 = 선택 객체 +24). 받는 쪽 PqAcceptGiftCar |
| 잔액 부족 선물 | 잔액 < 가격 | `refused by the server`, PrGiftStock{6} / PrGiftCar{6}, **바로 다음 선물·구매가 처리됨**(보류 안 남음) | 6 에서 627 클라 문구 |
| 게임머니 선물(회귀) | 게임머니 상품 | PcGiftPending 수신 → (클라이언트 또는 하니스가) `PcGiftConfirm{+20}` → PrGiftStock{0}, 소지금 감소. 로그에 `cash:` 줄 없음 | 하니스로 할 때는 PcGiftConfirm 을 직접 보내야 한다 |
| 없는 StockID 선물 | `PqGiftStock{+20 = 99999999}` | PrGiftStock{2}, 로그 `no product with stock id`, 서버 생존 | — |
| 퀘스트 보상(미완료) | 하니스의 빈 `vec` 를 0/0/0 으로 고친 뒤 같은 `QqReward` | rx QrReward{퀘스트, 2}, **클라이언트 생존 5분** | 죽으면 2절 판정이 틀린 것: 그때는 클라이언트 덤프의 호출 스택이 필요 |
| 퀘스트 정상 완료 | NPC 대화 → 목표 → QqReward | QcComplete 뒤 QrReward{0 또는 1}, 보상 문구, DB 상태 2 | 다음 퀘스트 QuestInfo(result 1) 수신 |
| GS·AA 시계 | 기동 | Windows 시계 불변(권한 오류 로그 없음), Center 연결 유지 | — |
| AA 모터쇼 | 칸 42..47 에 부품을 낀 차로 모터쇼 등록·조회 | `rc627_aa.log` `car_equip_48: CarEquip with N cell(s) of 42..47 … read and not stored`, AA 연결이 다음 패킷을 계속 받음 | 클라이언트가 보내는 종결 바이트(로그의 terminator). 전시 차에는 42..47 부품이 안 보인다(4.2절) |

## 8. 못 한 것 · 알아 둘 것

- 실기 전부(0절).
- 선물: 지급 경로(`0x6253A0`, `NW_GiftCashItem`)는 서버 객체·DB 가 필요해 **한 번도 실행하지 않았다**(단위 시험은 판단 논리와 원본 바이트만). `gs_image_test` 에 선물 처리기 실행은 넣지 않았다(디투어가 상품 관리자 `0x964C60` 을 조회하는데 이미지 시험에는 그 맵이 없다).
- 선물 확인창을 없앤 것(캐시 상품)은 임의 규칙이다. 확인창을 살리려면 클라이언트의 예가 PqGiftCancel 로 오는 것을 아니오와 구별할 방법이 필요하다(본문이 같아 서버에서는 불가).
- 게임머니 차 선물은 580 규칙대로 불가(결과 1). 캐시 선물의 `Cash2Free`, GM `addcash` 는 그대로 미구현.
- PqGiftStock 의 null 역참조 보호는 `cash_gift`(그리고 `cash_shop`) 스위치에 묶여 있다.
- AA 48칸 완전 지원(4.2절), 627 클라이언트 CarEquip 쓰기 재확인.
- `tests\aa_image_test.cpp` 를 `build.cmd` 에 넣는 일(통합 담당).
- 5차 보고의 다른 실패(개인 상점 구매 인자 D2, 레이스 골인 H1)는 이 작업 범위가 아니다.
- `dist\ta|ma|ca|cs` DLL 이 빌드로 다시 복사됐다(0절).
