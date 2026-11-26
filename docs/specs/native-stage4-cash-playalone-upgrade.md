# 네이티브 4단계 잔여: KR 캐시 상점(26) · PlayAlone(01) · 차량 강화 변경/되돌리기(06)

작성 2026-11-25, 구현 담당. 대상 `native627\`(`rc627gs.dll`, 소스 0.5.0 계열)와 작업 폴더의 SQL. 상태 표기: `정적 확인`(원본 EXE 바이트·의사코드·IDA에서 직접 읽음) / `단위`(단위·이미지 시험 통과) / `실기 확인` / `추론` / `미확인`.

## 0. 먼저: 무엇이 확인됐고 무엇이 남았나

- **실기 확인된 것: 없음.** 서버·클라이언트·Frida를 띄우지 않았다. 아래 세 기능은 어느 것도 "동작한다"가 아니다.
- 세 항목 모두 코드·시험까지 끝냈다(우선순위 1 → 2 → 3). 빌드·시험: `build.cmd test` 통과 — 골든 2267건 0 불일치, `gs_tests` 110개 시험 3058 검사 0 실패, `gs_image_test` 160 검사 0 실패, `check_hooks` 28표 226곳(디투어 46) 일치, capstone 인터프리터로 디투어 프롤로그 46곳 해독 통과. 로그 `native627\build\build_stage4_cpu.log`.
- 이미지 시험에서 실제 서버 코드를 돌린 것: 원본 EXE 이미지에 DLL을 올려 `PqBuyStock`(0x60BD10)·`PqBuyCar`(0x60D820) 처리기를 디투어를 거쳐 실행(보류 요청이 이미 있는 연결 → 서버의 첫 분기가 요청을 1회 해제하고 복귀, DLL은 완료를 시도하지 않음), 잔액 칸 28 호출(계정 없는 연결 → 0). 그 밖의 경로(완료 함수 0x617670, SetCarEnchant 래퍼, 경험치·아이템 함수)는 서버 객체가 필요해 **한 번도 실행해 보지 않았다.**
- SQL: `install-ray-cash627.py` dry-run만 실행 — 8개 배치 전부 `SET PARSEONLY ON` 통과, 프로시저 머리 6개가 호출 계약과 일치, 대상 객체 8개 모두 "missing (will be created)", 전제 `dbo.BuyItem` 14인자·`dbo.BuyCar` 65인자·`RC_CharacterInfo.AccountID` 존재 확인. **설치하지 않았다.** `--apply` 경로는 작성만 하고 돌려 보지 않았다.
- `dist\`·`WORK\server\`·LocalDB(쓰기)는 건드리지 않았다. `dllmain.cpp`의 버전 문자열은 그대로다(공용 줄).
- 남은 것(전부 실기): 8절.

## 1. 새 파일 / 바뀐 파일

새 파일(`native627\`):

| 파일 | 내용 |
| --- | --- |
| `src\gs\h_cash.cpp`, `hook_table_cash.h`, `wire_cash.h` | 영역 `cash`(스위치 `cash_shop`) |
| `src\gs\h_playalone.cpp`, `hook_table_playalone.h`, `wire_playalone.h`, `src\codec\playalone_codec.h/.cpp` | 영역 `playalone`(스위치 `play_alone`): 그룹 정의·규칙·MD5, 패킷 8종, 처리기 논리 |
| `src\gs\hook_table_upgrade.h`, `h_upgrade.h` | 강화 변경이 부르는 서버 함수 주소표, car 영역 writer에 notifyType을 넘기는 선언 |
| `tests\gs_tests_cash.cpp`, `gs_tests_playalone.cpp`, `gs_tests_upgrade.cpp` | 단위 시험 + `*_exe_bytes`(원본 바이트 고정) |

새 파일(작업 폴더): `ray-cash627.sql`, `install-ray-cash627.py`.

바뀐 파일:

| 파일 | 변경 |
| --- | --- |
| `src\gs\h_upgrade.cpp` | 전면 교체(로그만 → 본체) |
| `src\gs\wire_upgrade.h` | 머리 주석 정정(쌍 5 = StPower, 쌍 6 = TireMu, 단계 = 레벨 2..L), 서버 구조체 2개 배치·`upgrade_plan` 추가. 기존 `upgrade_change_totals`/`upgrade_undo_totals`는 그대로(`gs_tests_s4.cpp`의 `upgrade_arithmetic` 유지) |
| `src\gs\h_car.cpp` | PcGetCarUpgradeInfo writer만: 패킷 객체별로 예고된 notifyType을 꺼내 쓴다(`car_upgrade_info_notify`, `KeyedSlots<uint8_t,64>`). 예고 없으면 전처럼 0. include 1줄 |
| `src\gs\dllmain.cpp` | 선언 2줄 + 영역 목록 1줄(`cash`, `playalone`), upgrade 선언 주석 |
| `dist\gs\rc627.ini.sample` | `car_upgrade_change` 설명 교체, `cash_shop`·`play_alone` 추가(DLL은 갱신 안 함) |
| `README.md` | upgrade 행 교체, cash·playalone 행 추가 |
| `tests\gs_image_test.cpp` | `run()` 안 검사 블록 1개(cash 디투어·칸 28, 처리기 2개 실제 실행) |

## 2. 기능 26 — KR 캐시 상점(I13, I14, D15)

### 2.1 정적 확인으로 바뀐 설계 전제

- **`NW_BuyCashItem`·`NW_BuyCashCar`가 작업 DB에 없다**(`kr-db-recovery-246-final\procedure-audit.json`: installed 0, 590 원본에도 없음; dry-run에서도 "missing"). 580 KR의 지급 경로는 전부 이 두 프로시저를 거치므로(0x6109D0 → 칸 18 0x613DD0, 칸 21 0x6150B0) 완료 함수만 불러서는 구매가 끝나지 않는다. 그래서 두 프로시저를 SQL에 새로 넣었다(명세 26에 없던 것).
- 두 프로시저가 `@Price`(상품 정의 +80)를 받으므로 **차감을 DLL이 아니라 프로시저가 한다**: 같은 트랜잭션에서 `RAY_SpendCash`(잔액 차감 + 로그) → 복구된 게임머니 프로시저 `BuyItem`/`BuyCar`를 가격 0으로 호출. 차감과 지급이 원자적이고, DLL이 상품 가격을 찾으러 서버 상점 구조(차 상점 184바이트 원소 등)를 걸을 필요가 없다. DLL은 `RAY_SpendCash`를 부르지 않는다.
- 보류 요청(연결 `+0xE94`)은 0x617670의 **지급 시도 경로에서만** 해제된다(`0x617EB3: push 0 / add ecx,0E94h / call 0x795050`). 거부 경로(오류 6·7·8·9)는 그대로 두고, 580 처리기는 보류가 있으면 새 구매 요청을 응답 없이 버린다(첫 분기 `0x60BD25`·`0x60D839: mov ecx,[eax+0E94h]`, 바이트 고정). → DLL이 완료 후 남은 보류를 반드시 지운다.

### 2.2 지점

| 지점 | 주소·규약 | 하는 일 | 근거 |
| --- | --- | --- | --- |
| PqBuyStock 처리기 | `0x60BD10 thiscall(연결, 패킷) retn 4`(`0x60D81A`), 디투어 9바이트 `55 8B EC 81 EC 2C 07 00 00` | 원래 처리기 실행 후 "이번 호출에서 보류가 새로 생겼으면" 즉시 완료 | 정적 확인(프롤로그·ret), 이미지 시험에서 실행 |
| PqBuyCar 처리기 | `0x60D820 thiscall(연결, 패킷) retn 4`(`0x6106E8`), 디투어 8바이트 `55 8B EC B8 40 14 00 00`(뒤따르는 `call __chkstk`는 옮기지 않음) | 같음 | 정적 확인, 이미지 시험에서 실행 |
| 완료 함수 | `0x617670 thiscall(연결, CStringW* NWTID, int NWSaleID) retn 8`(`0x618146`) → al | 호출만. 보류가 PqBuyStock이면 0x6109D0 지급 + PcUpdateInventory + PrBuyStock, PqBuyCar면 칸 21 + PrBuyCar를 서버가 직접 보냄 | 정적 확인(의사코드 전체, 호출자 0x520470의 `call` 1곳) |
| NWTID 문자열 | 생성 `0x462DE0 thiscall(CStringW*, const wchar_t*) retn 4`, 소멸 `0x41DA20 thiscall(CStringW*) retn` | 서버 문자열 관리자로 진짜 CStringW를 만든다(0x613DD0이 `0x402CC0`으로 복사하므로 날 포인터는 안 됨). PqBuyCar 처리기 자신이 즉시 구매 분기에서 `L"0"`을 같은 함수로 만든다 | 정적 확인 |
| 보류 지우기 | `0x795050 thiscall(연결+0xE94, 0) retn 4` | 완료 후에도 보류가 남아 있으면 해제 | 정적 확인(0x617670 자신의 사용 형태) |
| 잔액 칸 28 | 데이터 패치 `0x8EAA14`: `0x608D50`(return 0) → DLL. `thiscall(연결)`, 스택 인자 없음, eax = 잔액(`0x608E51: mov eax,[edx+70h] / call eax / push eax / call 0x608D60`) | `RAY_GetCashBalance`(제한 대기 1500ms). 응답 없으면 이 프로세스가 마지막으로 본 값, 없으면 0 | 정적 확인, 이미지 시험(계정 0 → 0) |
| 잔액 통지 | `0x608D60 thiscall(연결, int 잔액) retn 4`(PrGetCashBalance 송신) | 구매 완료 후·레벨업 지급 후 호출 | 정적 확인(함수), 요청 없이 보내도 클라가 받는지는 **미확인** |
| 레벨업 지급 | `h_play.h` 틱(연결의 수신 스레드) | 같은 연결에서 본 레벨보다 오르면 `RAY_AddCash(계정, Σ레벨×100, 2, 캐릭터)` | 단위(금액), 틱은 기존 고리 |

결과 코드(서버 동작, 정적 확인): `NW_BuyCashItem @Result` 0 → PrBuyStock 0, 3 → **16**, 그 밖 → `0x1C0001`; exec 실패 → `0x1B0001`. `NW_BuyCashCar` 실패(@Result≠0 또는 exec 실패) → PrBuyCar 4. 잔액 부족은 3으로 돌려준다(→ PrBuyStock 16 / PrBuyCar 4). **627 클라이언트가 16·`0x1C0001`·4에 무슨 문구를 띄우는지는 확인하지 않았다(미확인).** 명세 26의 "PrBuyCar{5} + 채팅 안내"는 쓰지 않았다(서버가 보내는 값을 그대로 둠).

### 2.3 명세와 다른 점

- 테이블 위치: S4·S5는 globalDb로 승인됐지만 **게임 DB(GameDB00)에 만든다.** 이유: `NW_` 프로시저가 게임 DB에서 돌고 차감과 지급을 한 트랜잭션에 넣어야 하며, DLL 자체 연결도 게임 DB 연결뿐이다. 잔액은 계정 단위라 게임 DB가 여럿이면 DB마다 잔액이 따로 생긴다 → 단일 게임 DB 전제(R9). 테이블 정의(열·타입)는 승인된 S4·S5 그대로다. **위치 변경은 지휘 세션 판단 필요.**
- 프로시저 형태: `RAY_GetCashBalance(@AccountID, @DayKey, @Balance OUT, @Granted OUT)`(일일 지급 포함), `RAY_AddCash(@AccountID, @Amount, @Reason, @CharacterID, @Balance OUT)`, `RAY_SpendCash(@CharacterID, @Amount, @NWTID, @StockID, @Balance OUT, @Result OUT)`(NW_ 내부 호출 전용). DLL의 DB 호출은 int 인자 6개까지라 명세의 nvarchar OUT를 쓰지 않고 NWTID를 DLL이 만든다.
- 선물(PqGiftStock/PqGiftCar → 0x6253A0), GM 명령 `addcash`, `Cash2Free` 환산은 구현하지 않았다(9절).

## 3. 기능 01 — PlayAlone / 크래시타임(E)

| 지점 | 주소·규약 | 하는 일 | 근거 |
| --- | --- | --- | --- |
| 클래스 8개 | `ray_packet.h` 방식(the::Packet 파생, 초기화 고리) | PqPlayAloneStart 0x34520654, PrPlayAloneStart 0x34610655, PqHitPlayAloneBoss 0x41120702, PrHitPlayAloneBoss 0x41230703, PqPlayAloneStop 0x2E1805EC, PcPlayAloneFinish 0x39C00699, PqPlayAlonePickItem 0x48B9075C, PrPlayAlonePickItem 0x48CB075D. 본문은 `run-playalone\packets\*.md`의 627 판독기 순서 | opcode 단위(이름 Adler), 본문 바이트 단위(가짜 직렬화기), 레이아웃은 문서 인용 |
| 처리기 4개 | 주 그룹 등록, `thiscall(연결, 패킷) retn 4`, 모든 경로에서 요청 1회 해제 | Start/Hit/Stop/PickItem | 단위(논리: 거부 7종, 인증, 500ms, 기한, 정산, 수령) |
| 티켓 확인·소모 | `0x5319E0`(인벤토리 +0xAE4에서 인덱스로 찾기), `0x483610`(정의), `0x55EB60` + `0x5396C0`(삭제) — `hook_table_questauto.h`의 지점 재사용 | 정의 `+22`(u16) == 39, `+24`(u16) = 그룹 1..4 | 서버가 `+22`/`+24`를 u16으로 읽는 것 정적 확인(`0x56FB67: movzx edx,word [ecx+16h] / cmp edx,1Eh`, `0x56FB76: mov cx,[eax+18h]`); 클라는 같은 오프셋(0x7F5525, idasql로 확인: `v122 = *(u16*)(def+22)`, `== 39`) |
| 소지금 검사 | UserInfo `+48` ≥ 500,000 | | 필드는 `s4.h` 인용 |
| 인증 | DLL 내장 MD5(RFC 1321 시험 벡터 통과) | `md5hex("ghswkshfrldlswmdzhem|%d", token)` 32자 비교 | 단위. 서버 `0x5B44C0`은 쓰지 않음 |
| 종료 | `h_play.h` 틱(약 1초, 수신 스레드) 또는 PqPlayAloneStop{1} | 정산 → PcPlayAloneFinish | 틱이 PlayAlone 중에도 오는지(클라가 계속 패킷을 보내는지)는 **미확인** |
| 레인 지급 | `0x533B80 thiscall(연결+0xAE0, u8 12, +rain, 연결, 0) retn 10h` | PcUpdateMoney는 서버가 보냄 | 기존 지점(bonus) |
| 경험치 | `0x532B70 thiscall(연결+0xAE0, int, 연결, 0, 0) retn 10h`(`0x5333E5`), `0x534E20 thiscall(연결+0xAE0, int, 연결, 0) retn 0Ch`(`0x53567C`) | 캐릭터·차량 경험치 | 정적 확인(프롤로그·ret, 호출자 다수의 인자 형태는 의사코드) |
| 보상 아이템 | DLL DB 연결로 `RAY_GiveItem`(= `BuyItem` 가격 0), 이어 `0x55E950 thiscall(연결, inventory** out, u32 idx) retn 8`(`0x55EB52`: GetInventoryItem 재조회 + PcUpdateInventory) | 클라가 고른 칸에 1개씩 | 정적 확인(0x55E950 의사코드), 프로시저는 PARSEONLY만 |

명세와 다른 점: 그룹 정의를 XML 파일로 읽지 않고 코덱에 내장(4개 그룹, `playalone_mov.xml` 값). `[GS.post]`/`[GS.ereg]` 대신 틱. 결과 대기 상태(2)에서 새 Start가 오면 받지 않은 보상을 버리고 시작한다(결과창을 그냥 닫으면 PickItem이 안 오므로). PickItem의 `inv` 필드를 인벤토리 IDX로 썼다(0이면 현재 인벤토리) — 의미 **미확인**, 소유 검증은 `BuyItem`이 한다. 후보가 아닌 id는 무시하고, 지급 실패 시 결과 2(이미 준 것은 후보에서 빠져 재요청 가능).

## 4. 기능 06 — 차량 강화 변경·되돌리기(E09, E10)

EXE 패치 없음(처리기 2개가 서버 함수를 부른다). 580 강화 처리기 0x5B7CC0과 같은 함수·같은 순서.

| 지점 | 주소·규약 | 쓰임 | 근거 |
| --- | --- | --- | --- |
| 현재 차량 | 연결 `+0xB20`(= 보유자 +0x40, 0x53EA80이 쓰는 대상 `0x53EA8C: mov ecx,[eax+40h]`), CarIDX = 객체 `+12` | 대상 차량 | 정적 확인(+0x40), `+12`는 로더 0x52FBF0이 만드는 같은 클래스 객체에서 확인(현재 차량 객체가 같은 클래스라는 것은 추론) |
| 차량 DB 로드 | `0x52FBF0 thiscall(연결+0xAE0, car** out, 캐릭터, CarIDX) retn 0Ch`(`0x5305B6`) | 정의 id `+16`(u16), 강화 단계 `+116`(u8). 메모리 값이 아니라 DB에서 새로 읽는다 | 정적 확인. 580 처리기가 `+74h`+1을 요청 단계와 비교(`0x5B7D95`) |
| 티켓 찾기 | `0x531D60 thiscall(연결+0xAE0, inv** out, 캐릭터, 인벤토리 idx) retn 0Ch`(`0x531D83`), 레코드 64바이트 `[+24]..[+28]`, 레코드 `+0/+4` 인덱스, `+24` ItemID | 현재 인벤토리(+0xAE4)에서 첫 티켓 | 정적 확인(0x5B7CC0이 19149 아이템을 같은 식으로 찾음) |
| 티켓 조건 | 변경: 정의 `+22 == 1`·`+24 == 99`, 되돌리기: `+22 == 18`·`+24 == 10` | | 627 클라 0x7F5525 정적 확인(idasql `cl-c`: 1765행 `*(def+24) == 99`는 범주 1 분기, 2413행 `== 10`은 범주 18 분기). nodb 보고서의 "+22인지 +24인지 미확인" 해소 |
| 차종 | `0x6BF980 thiscall(ecx=0x9649A8, u16 정의 id) retn 4` → al | special 배율 | 정적 확인(`0x5B7E38: mov ecx,0x9649A8 / call`) — nodb 보고서의 "ecx 사용 여부 미확인" 해소 |
| 단계 정의 | `0x6C58B0 thiscall(ecx=0x9649A8, def** out, u16 정의 id, u16 단계) retn 0Ch`, out은 참조 보유 | `+20`부터 (min,max) u16 8쌍 | 정적 확인(`0x5B7E71`) |
| SetCarEnchant | 래퍼 생성 `0x5D8160 thiscall(buf)`, 실행 `0x551300 thiscall(연결, 래퍼*) retn 4` → al, 소멸 `0x5D8B10 thiscall(buf)`. 인자 n의 값 = 래퍼 `+0x70 + 0x28×n` | @EnchantCharacterMoney = 0으로 호출(설치된 프로시저는 이 값을 소지금에서 뺀다) | 정적 확인: 0x5B924A~0x5B9298의 복사 명령 78바이트를 시험이 오프셋 표에서 재구성해 대조(`upgrade_exe_bytes`). 래퍼를 DLL 스택(0x800바이트)에 두는 것은 580과 같은 방식이나 **실행 미확인** |
| 메모리 반영 | `0x53EA80 thiscall(연결+0xAE0, 값 구조체*) retn 4` | 28바이트 구조체(0x4B1B50 배치) | 정적 확인 |
| 티켓 삭제 | `0x55EB60` + `0x5396C0`(questauto와 같은 방식) | | 기존 지점 |
| 응답 | `PcGetCarUpgradeInfo`(vftable `0x8D7458`, 0x1C바이트, `+20` 차량·`+24` 다음 단계 정의 — 소멸자 `0x407510`이 둘 다 해제) | notifyType 3(변경)/2(되돌리기) | 객체 형태 정적 확인(0x41E730, 0x407540), DLL이 EXE 클래스 객체를 만들어 보내는 것은 login route의 기존 방식 |

정적 확인으로 고친 것:
- **단계 기준**: 차는 강화 단계 1·값 0으로 시작하고(BuyCar), 단계 N 정의는 N−1 → N 성공 때 더해진다. 그래서 단계 L인 차의 값 = 단계 2..L 정의의 합이다(기존 주석의 "1..L"은 틀림). 변경 = 2..L 재추첨, 되돌리기 = L−1로 내리고 2..L−1의 중간값 합. 단계 1에서는 둘 다 할 일이 없다.
- **쌍 이름**: 0x5B7CC0의 복사 명령 기준으로 쌍 5 = StPower, 쌍 6 = TireMu(기존 주석은 반대). 계산은 같다.
- 580의 `0x53EA80` 호출은 구조체의 단계 바이트를 생성자 값 1로 둔 채 넘긴다(0x5B8DB2 이후 `[ebp-2Ch]`에 쓰는 명령 없음, 정적 확인). DLL은 실제 새 단계를 넣는다(의도적 차이).

## 5. 임의 규칙(원본 627 서버 규칙을 모름)

| 기능 | 항목 | 값 | 출처 |
| --- | --- | --- | --- |
| 26 | 캐시 획득 | 계정 0 시작, 하루 첫 잔액 조회 +500(서버 현지 자정 기준), 레벨업마다 레벨×100 | csv |
| 26 | NWTID | `RAY` + 12자리(유닉스 초 9자리 + 프로세스 카운터 3자리) | csv(형식), 숫자 구성은 임의 |
| 26 | 잔액 상한 | 2,000,000,000 | 임의 |
| 26 | 잔액 부족 응답 | 프로시저 @Result 3 → 서버가 PrBuyStock 16 / PrBuyCar 4 | **임의(csv의 PrBuyCar 5와 다름)** |
| 26 | 레벨업 감지 | 같은 연결에서 본 레벨과 비교(채널 이동 직후 오른 레벨은 놓침) | 임의 |
| 01 | 충돌 레인 hitRain×k(k −2..10), 보너스 단계, 누적 0..maxRain, 30회 이상 +% , 경험치 hit×100×그룹 / ×50, 보상 후보, +3000ms, 500ms, 31비트 토큰 | csv 그대로 | csv |
| 01 | 레인 MoneyType | **12**(csv는 160; 설치된 `SetCharacterMoney`가 12만 반영) | 임의(csv와 다름, bonus와 같은 이유) |
| 01 | 보상 아이템 내구도 0·귀속 0·기간 0, 칸당 1개 | 임의 | — |
| 01 | 통지되는 rainDelta | 자르기 전 값(누적만 0..max로 자름) | 임의 |
| 06 | 변경·되돌리기 식, 실패 없음, 단계 1 무응답 | csv 그대로(단계 기준만 2..L로 정정) | csv |
| 06 | 대상 | 현재 차량, 현재 차량 인벤토리의 첫 티켓 | 명세(차고 인벤토리는 보지 않음) |
| 06 | 난수 | `rand_s`(서버 세션 난수 0x528A20 대신) | 임의 |

## 6. 설치할 SQL과 순서

1. 서버 7종 정지.
2. `python install-ray-cash627.py`(dry-run, `TOOLS\raycity-stack\python-env`) — 문제 0 확인(2026-11-25 실행: 문제 0).
3. `python install-ray-cash627.py --apply --servers-stopped` — GameDB00 한 트랜잭션: 테이블 `RAY_CashBalance`·`RAY_CashLog` 생성, 프로시저 6개(`RAY_GetCashBalance`, `RAY_AddCash`, `RAY_SpendCash`, `RAY_GiveItem`, `NW_BuyCashItem`, `NW_BuyCashCar`) 생성, 서버 SQL 로그인으로 실행 검증(음수 계정·캐릭터, 롤백), 커밋. 증거 `kr-db-recovery-batches\ray-cash.json`.
4. 전제: `dbo.BuyItem`(14인자)·`dbo.BuyCar`(65인자)가 설치돼 있을 것(지금 있음). `ray-features627.sql`과 순서 의존 없음. S4·S5 외의 테이블은 만들지 않았다.

설치 전에도 DLL은 뜬다: 잔액 0, 캐시 구매는 서버의 실패 코드(`0x1B0001`/4)로 끝나고 보류는 남지 않는다. PlayAlone은 보상 아이템만 결과 2가 된다. 강화 변경은 SQL이 필요 없다(기존 `SetCarEnchant`).

## 7. 구조상 알아 둘 점

- cash·playalone의 주기 작업과 PlayAlone 종료는 `play` 영역의 고리(스위치 `play_event`)에 달려 있다. 강화 응답의 notifyType은 `car` 영역(스위치 `car_upgrade_info`)이 쓴다.
- notifyType은 패킷 객체 주소로 예고한다(64칸). 예고한 패킷이 쓰이지 않고 사라지면 항목이 남고, 같은 주소에 다시 만들어진 PcGetCarUpgradeInfo(580에서는 치트뿐)가 그 값을 받는다.
- PlayAlone 상태는 연결별 메모리다. 채널 이동·로그아웃이면 진행 중 판은 정산 없이 사라진다(티켓은 이미 소모).
- `hook_table_questauto.h`·`hook_table_bonus.h`의 지점을 읽기 전용으로 함께 쓴다(playalone, upgrade).

## 8. 실기에서 볼 지점(기능별 통과 기준)

공통: 기동 로그 `rc627_gs.log`에 `patch ok cash_balance_slot28`, 디투어 2곳, `init ring: play_alone done`, `car_upgrade_change done`, PlayAlone 클래스 8개 `registered`, `area … FAILED` 없음.

| 기능 | 조건 | 통과 기준 | 확인할 불확실점 |
| --- | --- | --- | --- |
| 26 | 상점 열기 | 잔액 표시 = `RAY_CashBalance.Balance`. 그날 첫 조회면 로그 `daily cash 500 granted` | — |
| 26 | 잔액 충분, 캐시 아이템 구매 | 로그 `cash: PqBuyStock … completed as RAY…: granted`, 인벤토리 갱신, 잔액 감소 통지, `RAY_CashLog` 음수 1행, 연결 유지 | PcBuyCashPending 직후 PrBuyStock이 와도 클라 대기창이 풀리는지; 요청 없는 PrGetCashBalance를 클라가 받는지 |
| 26 | 캐시 차 구매 | `PqBuyCar … granted`, 차고에 차, PrBuyCar 0 | 0x6150B0 앞단의 이름·선물 검사 통과 여부 |
| 26 | 잔액 부족 | `refused by the server`, PrBuyStock 16 / PrBuyCar 4, **바로 다음 구매가 처리됨**(보류 안 남음) | 16·4에서 627 클라 문구 |
| 26 | 레벨업 | `cash: character … reached level N: … cash` | — |
| 26 | 게임머니 상품(회귀) | 이전과 같음(로그에 `cash:` 줄 없음) | — |
| 01 | 티켓(20752 등) 사용 → 확인 | `PqPlayAloneStart … started (item …, category 39, group N)`, 목표 차량·타이머, 티켓 소멸 | 서버 정의 `+24`가 그룹과 같은지(로그의 group), `ctx` 값 |
| 01 | 충돌 | `PqHitPlayAloneBoss … counted`, 팝업·누적 갱신. `authentication does not match`가 나오면 토큰/해시 규칙 재확인 | good/bad 이펙트 방향 |
| 01 | 시간 종료 | `playalone: character … finished: …`, 결과창, PcUpdateMoney, 경험치 문구. 종료 로그가 안 나오면 틱이 안 오는 것 | MoneyType 12 반영, 경험치 함수 |
| 01 | 보상 선택 | `reward item … given`, PcUpdateInventory, 결과 0 | `inv` 값의 의미(로그의 inventory), 내구도 0 아이템 표시 |
| 06 | 변경권 사용(강화 2 이상 차) | `upgrade: PqCarUpgradeChange … level L -> L, …; ticket … deleted; PcGetCarUpgradeInfo sent`, 수치 변화, `RC_Enchant` 갱신, 연결 유지 | 티켓이 현재 차량 인벤토리에 있는지(`no ticket` 로그면 다른 인벤토리) |
| 06 | 되돌리기권(차고) | `level L -> L-1`, `stUndoCarUpgradeDone` 대화상자 | 차고 스테이지에서 연결 +0xB20이 대상 차인지 |
| 06 | 강화 1 차 | `the car has no upgrade`, 티켓 유지 | — |

## 9. 못 한 것 · 알아 둘 것

- 실기 전부(0절).
- 26: 선물 구매(PqGiftStock/PqGiftCar → 0x6253A0, 수신자 확인 흐름), GM `addcash`(프로시저 사유 3만 있음), `Cash2Free`(클라가 무엇을 보내는지 미확인, F26-2), 인벤토리 확장·개인상점·이름 변경권(칸 16·17·20의 `NW_BuyCashInventory`/`PersonalShop`/`CharacterName`도 DB에 없다 → 그 상품은 서버 실패 코드로 끝난다), globalDb의 `NW_AddCashItemErrorLog`(없음; 실패 무시되는 것으로 추론).
- 26: 테이블을 게임 DB에 두기로 한 것은 승인 문구(globalDb)와 다르다(2.3).
- 01: 그룹 정의 XML 로드, 판 상태 영속, 아이템 묶음 수량.
- 06: 차고 인벤토리 탐색, 대상 차량·아이템을 클라이언트 대화상자와 맞춰 보는 일(본문이 없어 서버 추정).
- `gs_image_test`에서 세 기능의 완료·정산·SetCarEnchant 경로는 돌리지 못했다(세션·UserInfo·아이템 표·DB 필요).
- 설치된 `SetCharacterMoney`가 MoneyType 12만 반영하는 문제는 건드리지 않았다(다른 담당). 고쳐지면 `kPlayAloneMoneyType`을 160으로 바꿔도 된다.
- dry-run은 실행 중일 수 있는 LocalDB에 읽기(PARSEONLY·카탈로그 조회)로 접속했다. 쓰기는 없었다.
