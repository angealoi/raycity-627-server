# 네이티브 3단계 — 거래·경매·외형 결속 재료 레벨 범위 (rc627gs / rc627aa)

작성 2026-11-25. 대상: `native627\` (GameServer DLL `rc627gs.dll`, AuctionAgent DLL `rc627aa.dll`).
표기: `정적 확인` = 원본 EXE 바이트·디스어셈블리·의사코드에서 직접 읽음, `단위/이미지 시험` = `build.cmd test`에서 통과, `추론`, `미확인`, `임의` = 원 규칙을 몰라 이 프로젝트가 정한 규칙.

## 0. 상태 (먼저 읽을 것)

- **실기 확인된 것: 없음.** 서버·클라이언트를 띄우지 않았다. 아래 전부는 빌드 + 단위 시험 + 이미지 시험(원본 `GameServer.exe`를 0x400000에 올려 DLL 패치를 실제 바이트에 적용하고 서버 코드를 실행)까지다.
- `build.cmd test` 통과: gs_tests 2068 검사, gs_image_test 78 검사, check_hooks 17개 표 124곳(capstone 프롤로그 해독 42곳 통과), 골든 2267. (다른 구현자의 차량·미션 영역 포함 수치)
- `dist\`는 갱신하지 않았다(`dist\gs\rc627.ini.sample`에 스위치 설명 줄만 추가). `WORK\server\`, `dist\pinned-0.2.1\`, LocalDB, Frida는 건드리지 않았다.
- 개인 상점: patch-list에 GS/AA EXE 쪽 항목이 없다(프로시저 쪽 `install-recovery-trade-personalshop627.py`, 미설치·범위 밖). 이번 작업에 개인 상점 EXE 변경은 없다.

## 1. 새 파일 / 바뀐 파일

새 파일 (`native627\` 기준)
- `src\gs\h_trade.cpp`, `src\gs\hook_table_trade.h`, `src\gs\wire_trade.h`, `src\codec\trade_codec.h/.cpp`
- `src\gs\h_auction.cpp`, `src\gs\hook_table_auction.h`, `src\gs\wire_auction.h`, `src\codec\auction_codec.h/.cpp`
- `src\gs\wire_appearance_ranges.h`(GS·AA 공용, 헤더 전용), `src\gs\hook_table_appearance_ranges.h`, `src\gs\appearance_ranges.inc`(생성물), `tools\gen_appearance_ranges.py`
- `tests\gs_tests_trade.cpp`, `tests\gs_tests_auction.cpp`, `tests\gs_tests_appearance_ranges.cpp`, `tests\gs_image_trade_auction.inc`(이미지 시험 본문, `gs_image_test.cpp`가 include)

바뀐 파일
- `src\gs\h_appearance.cpp`(스위치 `item_level_ranges` 추가), `src\aa\dllmain.cpp`(0.2.0: `item_level_ranges` 추가, 구조 정리)
- 공용 파일에 자기 줄만: `src\gs\dllmain.cpp`(선언 2줄 + 목록 1줄), `dist\gs\rc627.ini.sample`(스위치 6개), `README.md`(표 6행 + rc627aa 문단), `tests\gs_image_test.cpp`(include 2줄 + 호출 3줄)
- `gs.h`, `build.cmd`, `check_hooks.py`, `RESUME.md`는 건드리지 않았다.

스위치(개발 전용, 기본 켬): `trade_requests`, `trade_nonce`, `trade_hash`, `auction_register`, `auction_kr_tax`, `item_level_ranges`(GS·AA 각각).

## 2. 패치 지점 — 주소·호출 규약·근거

5바이트 디투어는 하나도 쓰지 않았다(vtable 칸, 전용 함수 안의 바이트 패치, `call` 교체뿐). 모든 지점은 `hook_table_*.h`에 기대 바이트와 함께 있고, 호출 규약을 정하는 바이트(호출자 push·`add esp,N`, 피호출자 `ret N`)는 `tests\gs_tests_trade.cpp`·`gs_tests_auction.cpp`·`gs_tests_appearance_ranges.cpp`의 `*_exe_bytes` 시험이 원본 EXE 파일에서 다시 읽어 고정한다.

### 2.1 거래 (GameServer)

| 항목 | 주소 | 무엇을 | 규약 (원본 바이트) | 상태 |
|---|---|---|---|---|
| B06 PqTrade 읽기 | vtable `0x8D978C` 칸1 = `0x8D9790` (`F0 72 44 00`) → DLL `hook_pqtrade_read` | 580 판독기 `0x4472F0`(u32 +20, u8 +24, u32 +28) 호출 뒤, 남은 바이트가 4 이상이면 u32 하나 더 읽고 버림 | `0x4472F0` thiscall(ecx=패킷, 직렬화기) `ret 4`(`0x447354 C2 04 00`). 3개 클래스 공유라 함수가 아니라 칸을 바꿈 | 정적 확인 / 이미지 시험(13B·9B 본문) |
| B07 PqTradeConfirmState 읽기 | vtable `0x8D9920` 칸1 = `0x8D9924` (`10 D1 44 00`) → `hook_confirm_read` | `0x44D110`(u8 +20, u32 +24, wstr +28) 뒤 u32 openKey 읽음(저장 안 함, 로그만) | `0x44D110` thiscall 1인자 `ret 4`(`0x44D16F`). PcZoneMaster와 공유 | 정적 확인 / 이미지 시험 |
| B08 PqTradeMoney 읽기 | vtable `0x8D98CC` 칸1 = `0x8D98D0` (`D0 43 41 00` → `30 53 41 00`) | EXE의 기존 "u32를 +20에" 판독기 `0x415330`으로 교체(해시 wstr 안 읽음) | `0x415330` thiscall 1인자 `ret 4`(`0x415360`), 함수 전체 51바이트를 시험이 고정. 106개 클래스의 칸1 값 | 정적 확인 / 이미지 시험 |
| B09 PqTradeMoveToTradeInventory 읽기 | `0x438409` `E8 32 A1 FC FF` → `8B C2 90 90 90` | 마지막 wstr 읽기 `call 0x402540` 제거(`mov eax,edx` + nop 3). 앞의 push 2개와 뒤의 `add esp,8`은 그대로라 스택 균형 유지 | `0x402540` cdecl(직렬화기, CString*) 첫 인자를 돌려줌(`0x40262F 8B 45 08 … C3`). 판독기 `0x438350`은 전용(참조 = vtable `0x8D9874` 칸1 하나) | 정적 확인 / 이미지 시험(wstr 호출 0회) |
| C03 PcTradeMoney 쓰기 | `0x438A93` `FF D0` → `58 90` | 끝 nonce(+36) 쓰기 `call eax` 대신 `pop eax; nop`(push한 인자 1개 제거) | 가상 u32 쓰기 = thiscall 1인자(피호출자 정리)라 pop 1개가 정확히 대응. 뒤는 `8B E5 5D C2 04 00`. 쓰기 `0x4389E0` 전용(참조 = vtable `0x8D98F4` 칸2) | 정적 확인 / 이미지 시험(실제 쓰기 함수 실행: u32 4개) |
| C04 PcTradeInventoryChange 쓰기 | `0x4387B5` `FF D0` → `58 90` | 끝 nonce(+44) 쓰기 제거 | 위와 같음. 쓰기 `0x4386D0` 전용(vtable `0x8D98A4` 칸2) | 정적 확인 / 이미지 시험 |
| G03a Move 해시 | `0x598B5C` `74 36` → `EB 36` (처리기 `0x598A40`) | 627은 해시를 보내지 않음 → "같음" 분기 고정 | `movzx edx,[ebp-9]; test; je 0x598B94`. 다름 분기는 `push 0; push 65h … call 0x70BBE0` | 정적 확인 / 이미지 시험(바이트) |
| G03b Money 해시 | `0x598D1D` `74 36` → `EB 36` (처리기 `0x598C10`) | 같음 | 같음 | 정적 확인 / 이미지 시험(바이트) |
| G03c ConfirmState 해시 ① | `0x598E07` `8B 88 78 0F 00 00` → `8D 88 78 0F 00 00` (처리기 `0x598DC0`) | `mov ecx,[eax+0F78h]` → `lea`: 서식 호출의 6번째 인자가 nonce 값이 아니라 **연결+0xF78의 주소**가 된다(= 연결 포인터 전달 수단) | eax = `[ebp-58h]` = 연결(this). 이 값은 `0x598E13 push edx`로만 쓰임 | 정적 확인 / 이미지 시험(실제 코드 0x598E04..0x598E3B 실행) |
| G03c ConfirmState 해시 ② | `0x598E36` `E8 A5 A3 1A 00` (`call 0x7431E0`) → DLL `hook_confirm_format` | 서식 `"%d\|%d\|ReiCty!GoGo\|%d.%d"`와 인자 (state, seq, charId, **openKey**)로 원래 포매터 `0x7431E0`을 호출. 해시(MD5 `0x5B44C0`)·비교·불일치 처리(`0x70BBE0(charId,101,0)`)는 서버 코드 그대로 | `0x7431E0` cdecl 가변(CString*, 서식, …). 호출자가 스택 인자 6개를 push하고 `add esp,18h`. 훅도 cdecl 6인자 | 정적 확인 / 이미지 시험(서식·인자 4개·키 일치) |
| 기능 16 openKey 발급 | PcTradeOpen vtable `0x8D97F0` 칸2 = `0x8D97F8` (`E0 80 43 00`) → `hook_trade_open_write` | 직렬화 직전에 패킷 +32에 키를 써넣고 580 쓰기 `0x4380E0` 호출. 키 = f(비밀, 패킷 +20 거래 ID) | `0x4380E0` thiscall 1인자 `ret 4`(`0x438170`), 전용(참조 = 이 칸 하나). +32는 문자열 뒤에 쓰인다(`0x438135 mov edx,[ecx+20h]`) | 정적 확인 / 이미지 시험(같은 거래 두 패킷 같은 키, 다른 거래 다른 키) |

근거 요약(정적 확인): 거래 ID는 `0x709FE0`의 `*a4 = manager[12]++`(증가만 하는 카운터)이고 양쪽 세션 `+0xE98`(`[934]`)과 두 `PcTradeOpen +20`에 같은 값이 들어간다. `0x70B560`도 `conn[934]`로 거래를 찾는다. 580은 `PcTradeOpen +32`에 0을 넣는다(`v57[8]=0`, `v56[8]=0`). PqTradeMoney·Move 패킷의 해시 CString은 생성자가 빈 문자열로 만들어 두므로(`0x438890`, `0x4382D0`이 `0x41BEC0` 호출) 읽지 않아도 처리기의 비교 코드가 유효한 포인터를 본다.
627 쪽 사실(서식 `…|%d.%d`, openKey = `PcTradeOpen +32`, Money/Move 해시 없음, nonce 없음)은 `analysis-v2\50-diff-580-627\trade-car-auction\packets\*.md`와 감사 `90-audit\packets-2`의 결론을 인용했다(이번에 627 클라이언트를 다시 열어 보지는 않았다).

### 2.2 경매 (GameServer)

| 항목 | 주소 | 무엇을 | 규약 (원본 바이트) | 상태 |
|---|---|---|---|---|
| B13 등록 본문 29B | PqRegisterAuctionEntry vtable `0x8E1F8C` 칸1 = `0x8E1F90` (`D0 09 4E 00`) → `hook_register_read` | 580 판독기 `0x4E09D0`(25B, +20..+47) 뒤, 남은 바이트 4 이상이면 u32 SellFee 읽음 | `0x4E09D0` thiscall 1인자 `ret 4`(`0x4E0A9C`), 전용(참조 = 이 칸 하나). 팩터리 `0x4E0970`은 `push 30h`(객체 0x30바이트, 여유 0) → SellFee는 객체에 저장 불가 | 정적 확인 / 이미지 시험 |
| SellFee 검사 | 같은 훅 안 | 처리기의 가격·기간·Tax 검사를 통과할 요청에 한해 `SellFee == 4×Tax` 확인. 아니면(또는 필드 없음) 패킷 `+40`(가격)을 `0xFFFFFFFF`로 바꿈 → 처리기 `0x59F1C0`의 **자체 분기** `cmp [pkt+28h],3B9ACA00h; jbe`가 결과 −1 응답을 보내고 반환(연결 유지) | 처리기 순서: DealPw 게이트 `0x5B54B0` → 응답 객체 생성(+24 = −1) → 가격 한도 → 기간(13437) → Tax(13442) (`0x59F291` 22바이트를 표가 고정) | 정적 확인 / 단위·이미지 시험(가격 치환까지). 처리기 실행은 미확인(실기) |
| G04 등록 수수료 | `0x4DF93A` `04` → `01`, `0x4DF943` `02` → `01` (함수 `0x4DF910`) | k(48h=4, 24h=2, 12h=1)를 항상 1로 → `max(price/100, 300)` | `0x4DF910` cdecl(price, duration) → eax, `ret`; 유일 호출 `0x59F3B4` 뒤 `add esp,8; cmp [pkt+2Ch],eax; je` | 정적 확인 / 단위 시험(함수 바이트를 복사해 실행: 원본 300/600/1200, 패치 후 전 기간 300) / 이미지 시험(EXE의 `__aulldiv`로 실행) |

명세가 권고한 "상수 2바이트" 패치가 맞는지 바이트로 확인했다: `0x4DF937 C7 45 FC 04 00 00 00`(48h), `0x4DF940 C7 45 FC 02 00 00 00`(24h), `0x4DF949 C7 45 FC 01 00 00 00`(12h). 기간 검사 `0x4DF8E0`(12/24/48)은 그대로다.

JS 원형과의 차이: 원형은 KR 수수료와 580 수수료를 **둘 다** 받았다(함수 결과를 조건부로 바꿈). 네이티브는 KR 수수료만 받는다(580 클라이언트 미지원). 원형은 SellFee를 기록만 했다.

### 2.3 외형 결속 재료 레벨 범위 (GameServer + AuctionAgent)

| 모듈 | 주소 | 무엇을 | 규약 (원본 바이트) | 상태 |
|---|---|---|---|---|
| GS | `0x4D5B1F` `E8 2C 04 1E 00` (`call 0x6B5F50`, 로더 `0x4D3E40` 안, 복귀 주소 `0x4D5B24` = 원형이 비교하던 값) → `hook_item_def_insert` | 삽입 전 pair{u32 아이템 ID, 정의*}를 보고, 표에 있는 아이템이고 정의 `+12 == ID`, `u16 +22 == 타입`이면 `+44..+51`의 s16 4개를 표 값으로 씀. 그 뒤 원래 삽입 호출 | `0x6B5F50` thiscall(ecx=맵, 결과*, pair*) `ret 8`(`0x6B61FF`). 호출자: `push pair; push 결과; mov ecx,[ebp+10h]` | 정적 확인 / 이미지 시험(실제 호출부 0x4D5B0E..0x4D5B24 실행) |
| AA | `0x4725AF` `E8 CC CF FA FF` (`call 0x41F580`, 로더 `0x4708D0`, 복귀 `0x4725B4`) → 같은 훅 | 같음 | `0x41F580` thiscall 2인자 `ret 8`(`0x41F82F`). DLL이 호출부·프롤로그·끝 9바이트를 검사 | 정적 확인(AA 원본 바이트는 gs_tests가 고정). AA는 이미지 시험 없음 |

데이터: `tools\gen_appearance_ranges.py`가 `kr-appearance-loader.py`의 `binding_item_ranges()`를 그대로 불러(= Frida 원형이 `enableranges`에 넘기던 행; 파일만 읽고 DB 접근 없음) `src\gs\appearance_ranges.inc`를 만든다. 현재 26행(타입 15: 19개, 타입 10: 7개). 원형의 실기 기록(`class-race627-server-date-fix\GameServer-item-level-ranges.json`)도 26개 적용·누락 0이다. `build.cmd`는 고치지 않았으므로 생성은 수동이다: `py -3 tools\gen_appearance_ranges.py`(`--check`로 최신 여부만 확인).

## 3. 임의 규칙 (원 627 서버 규칙 미상 → 이 프로젝트가 정함)

| # | 규칙 | 값 | 비고 |
|---|---|---|---|
| T1 | openKey | 거래마다 1..0x7FFFFFFF 값. **구현: 프로세스당 1회 뽑는 128비트 비밀(RtlGenRandom, 실패 시 시계 기반 대체 + 경고 로그)과 거래 ID의 키 혼합(splitmix64 3회)** | features\16은 "거래마다 난수를 DLL 맵에 보관"이라고 적었다. 거래 ID가 프로세스 수명 동안 재사용되지 않는 카운터라서(정적 확인) 맵 없이 같은 성질을 얻는다: 표·잠금·정리·축출 실패가 없다. 비밀을 모르는 클라이언트에게는 거래별 난수와 구별되지 않는다(추론). 맵 방식이 꼭 필요하면 `open_key_of()` 한 곳만 바꾸면 된다 |
| T2 | ConfirmState 불일치 | 580 그대로 `0x70BBE0(charId, 101, 0)` | 기능을 끄지 않고 실제로 검증한다 |
| T3 | 거래가 없는 세션(`+0xE98 == 0`)의 ConfirmState | 키 0으로 검증(발급되는 키는 0이 아님) | 해시가 맞더라도 뒤의 `0x70B560`이 거래 없음(−1)으로 끝낸다 |
| T4 | 패킷의 openKey 필드(B07) | 읽고 버림(로그 3회) | 클라이언트는 같은 값으로 해시를 만들므로 해시 검증이 이 값을 포함한다 |
| T5 | Money·Move 해시 | 검사 안 함(627이 보내지 않음) | nonce(`this[990]=rand()`)는 내부에서 계속 갱신되지만 어디에도 실리지 않는다 |
| A1 | 등록 수수료 | `max(price/100, 300)`, 기간 무관 | 클라이언트 KR 공식 |
| A2 | SellFee 불일치·누락 | 등록 거부, 결과 −1, 연결 유지 | 응답의 AuctionIDX(+20)는 580 처리기가 초기화하지 않는 값이다(가격 한도 분기의 기존 동작 그대로; 클라이언트는 −1이면 999 처리) |
| A3 | SellFee 검사 범위 | 가격 ≤ 1e9, 기간 ∈ {12,24,48}, Tax = KR 수수료인 요청만 판정. 나머지는 580 처리기의 기존 결과(−1 응답 / 강제 로그아웃 13437·13442) | "Tax 검사 직후에 SellFee 검사"와 같은 결과가 되도록 한 것 |
| A4 | 580식 수수료(24h/48h의 2배·4배) | 거부(13442 강제 로그아웃) | 580 클라이언트 미지원 |
| R1 | 레벨 범위 적용 조건 | 표의 아이템이고 정의의 ID·타입이 행과 같을 때만 | 원형과 같음 |

## 4. 실기에서 볼 지점 (verifier)

로그 파일: `<GameServer 폴더>\log\rc627_gs.log`, `<AuctionAgent 폴더>\log\rc627_aa.log`.

1. 기동: `patch ok`/`call-replace ok` 줄이 거래 11곳(vtable 칸 4, 바이트 패치 6, 호출 교체 1), 경매 3곳, 범위 1곳에 대해 찍히고 `switches:` 줄에 6개 스위치가 1. 하나라도 기대 바이트가 다르면 0x627 종료.
2. 기동 중 `item_level_ranges: item … applied (n of 26)`가 GS·AA 각각 26줄(DB에 그 아이템 정의가 있을 때). 26 미만이면 DB에 없는 정의가 있거나 타입이 다른 것 — 원형 로그와 비교.
3. 거래(두 클라이언트, V31):
   - 요청: `trade: PqTrade read … 627 trailing u32 discarded` (ABSENT가 찍히면 클라이언트 본문이 13바이트가 아니라는 뜻).
   - 수락 직후 양쪽에 `PcTradeOpen` → 로그 `PcTradeOpen trade N written with open key K` 두 줄(같은 N, 같은 K). 캡처의 `PcTradeOpen` 본문 끝 u32 = K.
   - 금액·물품 올리기: `decode packet[PqTradeMoney|PqTradeMoveToTradeInventory] failed` 없음, 양쪽 `PcTradeMoney`(16바이트)·`PcTradeInventoryChange` 수신 후에도 클라이언트가 계속 수신(length mismatch 없음).
   - 확인: `trade: confirm check, character C trade N: the client's hash must be MD5 of "s|q|ReiCty!GoGo|C.K"` — 캡처한 `PqTradeConfirmState`의 해시 문자열이 이 원문의 MD5(소문자 16진)와 같아야 한다. 다르면 서버는 101 처리(거래 취소)한다 → **이 경우가 이번 작업의 가장 큰 실기 위험**: 627 원문 서식·openKey 위치가 문서와 다르면 여기서 드러난다.
   - 양쪽 확인 → 거래 완료, `PcUpdateInventory`·`PcUpdateMoney`. (거래 완료 SQL은 별도 항목 — 새 테이블 승인 대기 중이면 완료 단계에서 막힐 수 있다.)
   - DealPw 게이트 `0x5B54B0`이 ConfirmState를 막는지(거래 비밀번호 설정, 기능 27)는 이 작업 범위 밖이지만 같은 처리기에 있다.
4. 경매 등록(V29·V70·V91): 12h/24h/48h 각각 가격 10,000 → 확인창 300/1,200, 로그 `auction: registration read, price 10000, … Tax 300, SellFee 1200`, `PrRegisterAuctionEntry{IDX>0, 0}`, DB `SetAuctionItem @Tax=300`, 연결 유지. `length mismatch`·13442 없음.
5. SellFee 거부 경로는 정상 클라이언트로는 나오지 않는다(패킷 주입 필요): 나오면 로그 `auction: registration refused (reply -1)`과 클라이언트 999.
6. 낮은 우선: `trade: open key secret drawn (system random generator)`가 첫 거래 때 1회. `WARNING: fallback`이면 advapi32 난수를 못 쓴 것.

## 5. 못 한 것 / 남은 것

- 실기 전부(4절). 특히 ConfirmState 해시 일치, 두 통지의 길이, 등록 24h/48h.
- 627 클라이언트 쪽 사실(해시 서식, openKey 사용처)은 기존 분석 문서 인용이며 이번에 IDA(`cl-c`/`ng-c`)로 재확인하지 않았다. 서버 쪽은 원본 EXE 바이트(capstone)와 `580server2` 의사코드 덤프로 확인했다(IDA 세션은 열지 않았다).
- AA `PqGetAuctionList`의 새 아이템 종류(125·36·126~130, F15-1), `PrBuyAuctionEntry` 결과 5: 범위 밖(6단계 AA).
- 경매 판매 수수료 공제(E15의 SQL 쪽): 별도 작성분, 건드리지 않음. EXE 쪽은 "SellFee = 4×Tax임을 서버가 보장"까지다(SQL이 `@Tax`로 계산할 수 있는 전제).
- 거래 완료·개인 상점 프로시저: 범위 밖.
- `rc627aa.dll`의 이미지 시험 없음(바이트 고정 + DLL 자체 기대 바이트 검사만).
- `appearance_ranges.inc` 자동 생성을 `build.cmd`에 넣지 않음(통합 담당 판단: `py -3 tools\gen_appearance_ranges.py --check`를 `build.cmd test`에 한 줄 넣으면 낡은 표를 잡을 수 있다).
- `dist\gs`, `dist\aa` 갱신과 배치는 통합 담당 몫.
