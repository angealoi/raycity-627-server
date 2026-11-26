# 27차 D2: 캐시 상점 잔액 0 표시 · 구입 불가 — 원인과 수정 명세

작성 2026-11-26, 해석 담당(re-analyst). 코드·DB·IDA 는 바꾸지 않았다. DB 는 `verify-20261125\q.sh` 로 읽기만 했다.
표기: `정적 확인`(627 클라 `Raycity627KR-analysis.pe` 디스어셈블리·의사코드에서 직접 읽음) / `실기 캡처`(27차 캡처에서 직접 봄) / `추론` / `미확인`.
주소는 모두 CL627(고정 기준 0x400000, ASLR 없음 — `Raycity627KR-noguard.exe` 와 같은 VA). 627 서버 바이너리는 없으므로 "원래 627 서버/런처가 어땠는가"는 전부 클라 수신 코드에서 거꾸로 본 `추론`이다.

---

## 0. 기존 문서·검증자 추정과 다른 점 (먼저 읽을 것)

| # | 기존 주장 | 이 명세의 결론 | 근거(더 강한 쪽) |
| --- | --- | --- | --- |
| 1 | 검증자 추정: "`GetContentRelease` 19키에 `hasCashShop` 이 없어서 상점 진입 때 `PqGetCashBalance` 를 안 보낸다" | **틀림.** `hasCashShop` 은 키가 없으면 기본값 1(`0x005A02C6 mov byte [ebp-6],1` 이 기본값 인자). `0x005A02B9` 의 두 번째 조건이 **국가 ≠ KR** 이다. KR 클라는 `PqGetCashBalance` 를 어떤 경우에도 보내지 않는다 | 정적 확인 `0x005A02FB`~`0x005A0321`: `AppShell(0x011A91F4)+0x60` 국가 바이트 `!=` KR 상수 `0x011A91B2`(=0x76)일 때만 송신 |
| 2 | 검증자 추정 / 4차 보고: "PrGetCashBalance 가 표시에 쓰였다" | **KR 에서는 화면에 쓰이지 않는다.** `PrGetCashBalance` 는 `UserInfo+0x54` 에 저장만 되고, 하단 바의 캐시 칸 갱신(`0x00AF038E`)은 `hasCashShop && 국가 ≠ KR` 일 때만 한다. 4차 F1 은 패킷 값만 봤고 화면은 보지 않았다 | 정적 확인 `0x00AF038E`(아래 2.2) |
| 3 | `analysis-v2\...\kr-locale-branches.md` 3번: "ScBilling/런처가 없으면 일반 구매 경로로 돌아간다" | 차 상점 첫 단계(`0x00C36B78`)만 그렇다. **실제 송신 함수 `0x00C477A6`, `0x00C47EA4`, `0x00C65301`, `0x00C382DA`, `0x00701E1E` 는 KR·캐시 상품·런처 창 없음이면 `stNotYetCashItem` 을 띄우고 보내지 않는다** | 정적 확인 `0x00C478AE`~`0x00C479A7` + 실기 캡처 `shots\s27-d-b-buy-result.png`("현재 캐쉬상품은 구입하실 수 없습니다.") |
| 4 | 같은 문서 4번: `0x00C47330` 은 "요구 레벨(+80) > 내 레벨(`0x0118E8D8+84`)" 검사 | **가격 검사다.** 상품 `+0x4C`(화폐 1=레인/2=캐시), `+0x50` 가격, `UserInfo(0x0118E8D8)+0x48` 소지금, `+0x54` 캐시. 메시지 `stNeedMoreRain`/`stNeedMoreCash`. KR 은 캐시 검사를 건너뛴다(서버가 판정) | 정적 확인 `0x00C47330` 의사코드, `0x005A0170`(PcUpdateMoney 가 `+0x48` 에 씀), `0x005A024A`(PrGetCashBalance 가 `+0x54` 에 씀) |
| 5 | 27차 표 "구입 클릭 무반응(이벤트 창 비어 있음)" | 무반응이 아니라 **클라 로컬 거절 메시지**가 떴다 | 실기 캡처 `s27-d-b-buy-result.png` |

---

## 1. 결론

- **잔액 0**: 627 KR 클라는 캐시 잔액을 게임 서버가 아니라 **피망 런처 창**에서 받는다. 하단 바 캐시 칸을 바꾸는 KR 경로는 런처가 `WM_COPYDATA` 로 보낸 `"…=<잔액>"` 문자열(`0x00A64229`) 하나뿐이다. 580 서버의 `PrGetCashBalance` 는 레이아웃이 같지만(u32 1개) KR 화면에 쓰이지 않는다. 서버(GS DLL·SQL)만으로는 이 칸을 바꿀 수 없다. `정적 확인`
- **구입 불가**: KR 에서 캐시 상품(`+0x4C==2`, 가격 `+0x50>0`) 구입 송신은 **런처 창 핸들 `0x0119128C` 가 0 이 아닐 때**(또는 `Raycity.0m pubtest` + 계정 등급 255)만 일어난다. 이 핸들은 클라 기동 때 `FindWindowW(NULL, L"D7CD782E-A5B6-471d-9564-72F87BA18BDF")` 한 번으로 정해진다. 우리 환경에는 그 창이 없어서 `stNotYetCashItem` 으로 막힌다. 잔액 0 과는 무관하다(KR 은 클라 쪽 잔액 비교를 하지 않는다). `정적 확인` + `실기 캡처`
- **메울 위치**: 서버 패치·`GetContentRelease` 키로는 해결되지 않는다. **클라 PC 쪽에 피망 런처를 흉내 내는 작은 창(이하 "빌링 창")** 을 두는 것이 유일한 무수정 해법이다. 이 창이 있으면 (a) 구입 버튼이 `PqBuyStock`/`PqBuyCar` 를 서버로 보내고(이후 흐름은 4·5차에 실기 통과한 기존 GS DLL `cash` 영역이 처리), (b) 상점 진입 때 클라가 잔액을 묻고 빌링 창의 답을 하단 바에 표시한다. 부수로 SQL 1곳(잔액 부족 결과 코드) 수정을 권한다.

---

## 2. 627 클라 동작 (정적 확인)

### 2.1 잔액 변수와 패킷

| 항목 | 내용 | 근거 주소 | 상태 |
| --- | --- | --- | --- |
| `UserInfo` 전역 | `0x0118E8D8`(= 정보 관리자 `0x0118E768` 의 `+0x170` 가 가리키는 객체, 같은 객체로 추론). 보호 정수(16바이트, 게터 `0x004A4B4C`, 세터 `0x004A4BCB`) | `0x005A0278`~`0x005A029C` | 정적 확인(필드) / 두 포인터 동일성 추론 |
| `UserInfo+0x48` | 소지금(레인). `PcUpdateMoney` 처리 `0x005A0170` 이 `+20` 을 씀(`+24`→`+0x94`, `+28`→`+0xA0`) | `0x005A0197` | 정적 확인 |
| `UserInfo+0x54` | 캐시. `PrGetCashBalance` 처리 `0x005A024A`: 본문 `+20 u32`(읽기 `0x0045A417` = r.u32)가 `-1` 이 아니면 `+0x54` 에 저장. 화면 갱신 호출 없음 | `0x005A025C`, `0x005A0290`~`0x005A029C` | 정적 확인 |
| `PrGetCashBalance` 레이아웃 | 580: `{+20 u32 잔액}`(`GS 0x00608D60`). 627: `{+20 u32}` 1필드. **차이 없음** | registry `PrGetCashBalance` read `0x0045A417` | 정적 확인 |
| `PqGetCashBalance` 송신 | `0x005A02B9`: `hasCashShop`(기본 1) **그리고** 국가 ≠ KR 일 때만. 호출자: `ShopStage`/`ShopStageSe`/`ScQuestNpcShop` 진입(`send-sites.csv`) | `0x005A02CA`~`0x005A0321` | 정적 확인 |
| `+0x54` 를 읽는 곳 | `0x00AF04E6`(하단 바, KR 제외), `0x00C47267`/`0x00C47510`/`0x00C64DC2`/`0x00C6506B`(가격 검사, KR 제외 분기 안), `0x00B64DA1`/`0x00B6606F`/`0x00B68D14`(퀘스트 NPC 상점), `0x00C386E7`/`0x00C39395`(차 상점) | 바이트 스캔(`call 0x4A4B4C` 직전 `add ecx,0x54`, ecx=`[0x118E8D8]`) | 정적 확인(위치) |

### 2.2 하단 바 캐시 칸이 바뀌는 경로 (전수)

캐시 칸 세터 `0x00AF4B84(ScMenubar, 값)` 의 호출자는 4곳뿐이다(E8 호출 전수 스캔).

| 호출 지점 | 함수 | 조건 | 값 출처 | 상태 |
| --- | --- | --- | --- | --- |
| `0x00AF04F2` | `0x00AF038E` 하단 바 갱신 | `hasCashShop`(기본 1) **&& 국가 ≠ KR** && 표시값 ≠ `UserInfo+0x54` | `UserInfo+0x54` | 정적 확인 |
| `0x00AF32D0`, `0x00AF4544` | `0x00AF0781` 하단 바 생성 | 항상 | **0** | 정적 확인 |
| `0x00A642CB` | `0x00A64229` 런처 메시지 처리 | 런처가 보낸 문자열 수신 | 문자열의 첫 `=` 뒤 부분 `_wtoi`(`0x00D66471`, 가져오기 미복구 → `_wtoi` 는 추론). 같은 값을 `0x01191290`(클라가 아는 런처 잔액)에도 저장 | 정적 확인 |

→ KR 에서 0 이 아닌 값이 표시되는 길은 `0x00A64229` 하나다. 주입한 `PrGetCashBalance` 가 화면에 안 나온 이유가 이것이다. 하단 바 위 `-3000` 같은 숫자는 `PrBuyStock` 성공 때 `0x00AF4BEE` 가 띄우는 떠오르는 글자일 뿐 칸 값은 바꾸지 않는다. `정적 확인`

### 2.3 구입 버튼 → 송신 조건 (`ShopStage` 계열)

송신 함수 `0x00C477A6`(ShopStage), `0x00C47EA4`(CarShopStage2/GameShopStage/ItemShopStage), `0x00C65301`(ShopStageSe) 의 게이트는 셋 모두 같다. `0x00C477A6` 디스어셈블리 기준:

| 순서 | 검사 | 주소 | 통과/거절 |
| --- | --- | --- | --- |
| 1 | `this+988`(구입 대기 플래그) ≠ 0 → 반환 0 | 함수 머리 | 이전 구입 응답 전 재클릭 차단 |
| 2 | 상품 `+0x4C`(화폐) ≠ 2 → 일반 송신 | `0x00C478AE` | 레인 상품은 여기서 통과 |
| 3 | 가격 `+0x50` == 0 → 일반 송신 | `0x00C478BE` | |
| 4 | 국가 ≠ KR → 일반 송신 | `0x00C478C8`~`0x00C478F4` | |
| 5 | `byte_1190F1C`(`Raycity.0m pubtest`, 기본 0) ≠ 0 **&&** `0x004B59CC(word_118E8D0)` == 255 → 일반 송신 | `0x00C478FA`~`0x00C47922` | 개발용. 쓰지 않는다 |
| 6 | **`dword_119128C`(런처 창 핸들) ≠ 0 → 일반 송신** | `0x00C47928`~`0x00C4793A` | |
| 7 | 그 외 → `stNotYetCashItem`("현재 캐쉬상품은 구입하실 수 없습니다.") 대화상자, `this+308` 정리, 반환 0. **송신 없음** | `0x00C47940`~`0x00C479A7`(`push 0x1091784`) | 27차 실기 캡처와 일치 |

- KR 은 송신 전 잔액 비교를 하지 않는다(`0x00C47330` 의 캐시 분기가 `국가 ≠ KR` 안에 있음). 그러므로 **잔액 0 은 구입 불가의 원인이 아니다.** `정적 확인`
- 같은 게이트(`dword_119128C == 0` → `stNotYetCashItem`)가 차 구입 `0x00C382DA`(`PqBuyCar`, 의사코드 243~262행), 차고 `0x00701E1E`(`PqBuyStock`) 에도 있다. 차 상점 첫 단계 `0x00C36B78` 은 런처 창이 있으면 쿠폰 질의(`0x00A64C3E`)를 먼저 하고, 실패하면 일반 경로(`0x00C375FA`/`0x00C380EA` → `0x00C382DA`)로 간다. `정적 확인`
- 판매 유형 5(`+64==5`, `0x005AFADA(0x0118E768)==0`)는 별도 분기 `stBuyInPcBang`(`0x00C489D8`). 이번 VIP 상품과 무관. `정적 확인`

### 2.4 런처 창 핸들과 런처 통신 (ScBilling)

| 항목 | 내용 | 근거 | 상태 |
| --- | --- | --- | --- |
| 핸들 획득 | 초기화 `0x004D9612` 안 `0x004DB30C` → `0x004F0679(this=0x01191278, 게임 창 HWND=AppShell+0xA4)`: `[+0x10]`(=`0x01191288`) = 게임 창, `[+0x14]`(=`0x0119128C`) = `FindWindowW(NULL, L"D7CD782E-A5B6-471d-9564-72F87BA18BDF")`. 지연 해석 썽크 `0x00D45D80` 이 `user32.dll`/`FindWindowW`(문자열 `0x010DBC38`, `0x010DBD88`). **기동 때 1회뿐**(`0x004F0679` 호출자 1곳), 국가 조건 없음 | `0x004F068B`~`0x004F069B` | 정적 확인 |
| 클라 → 런처 | `SendMessageW(hLauncher, 0x4A /*WM_COPYDATA*/, wParam=게임 창(0x01191288), lParam=&COPYDATASTRUCT{dwData=0, cbData=문자열 길이+1, lpData=바이트 문자열})`. 썽크 `0x00D45DA5` = `SendMessageW`. **반환값이 `hLauncher` 와 같아야 성공**으로 본다(`res != hLauncher` 로그) | `0x00A623B8`~`0x00A623C1`, `0x00A62050`, `0x00A626B8` | 정적 확인(인자·반환 비교) / 바이트 문자열이 ANSI 코드 페이지라는 것은 추론(`0x0049FE30` 변환) |
| 런처 → 클라 | 게임 창 프로시저 `0x004DD797` → `0x004F0B09(hwnd,msg,wParam,lParam)`: `msg==0x4A` 이고 **`wParam == hLauncher`** 일 때만 `lpData`(`lParam+8`)를 바이트 문자열로 읽어(`0x004C850D`, `cbData` 는 안 봄 → NUL 종료 필수) 처리 대기열로 보냄 → `ScBilling` 수신 `0x00A61DA5`("Received message from launcher: %s") | `0x004F0B09` | 정적 확인(검사) / 대기열 → `0x00A61DA5` 연결은 등록 `0x00A61D1D` 로 추론 |
| `ScBilling` 상태 바이트 `+40` | 0=유휴. `0x00A61DA5` 가 상태에 따라 분기: 7 → `0x00A64229`(잔액), 8·9 → `0x00A63103`(구입 결과), 10 → `0x00A64CEE`(쿠폰), 1/3/5/11 → 다음 단계. 처리 후 대부분 0 | `0x00A61DA5` | 정적 확인 |
| 생성 시점 | `ShopStage` 등이 장면 구성요소 `"ScBilling"` 을 만든다(`0x00C445A0`, `0x00C46199` 등). 첫 갱신 틱 `0x00A61C7A`(vtable `0x010BB5DC` 칸 5)에서 `+48==0` 이면 잔액 질의 `0x00A62368` 1회 | `0x00A61C8D`~`0x00A61C90` | 정적 확인(호출) / 칸 5 가 매 프레임 갱신이라는 것은 추론 |

클라가 런처로 보내는 요청(문자열 첫 부분 GUID). 빌링 창이 반드시 처리할 것은 굵게.

| 요청 문자열 | 보내는 함수 | 언제 | 성공(반환==hLauncher) 뒤 상태 | 빌링 창 처리 |
| --- | --- | --- | --- | --- |
| **`52401F44-E3B9-4bc9-A58F-89A477DF3726`**(GUID 만) | `0x00A62368` | 상점 장면 진입 후 첫 틱, 상태 2 시간초과 재시도 | 7 → 회신 `0x00A64229` | **반환 hwnd, 회신 `CASH=<잔액>`** |
| **`6487A280-3B1C-4e8f-9DA5-FDADD9978041=<상품ID>|<userKey>|<캐릭터ID>|<w118E8C8>|0|0|[추가]`** | `0x00A626B8`(형식 `0x00A61AC5`) | 서버가 `PcBuyCashPending` 을 보냈을 때(`0x00C48753`), 그리고 가격 ≤ `0x01191290`(런처 잔액) | 8 → 회신 `0x00A63103` | **반환 hwnd, 회신 `RESULT=1|RETMSG=OK|CASH=<잔액>`** |
| `690D6E17-6D6A-4f51-9F8A-F81339DAB686` | `0x00A62196` | 위에서 가격 > 런처 잔액(충전 요청) | 3 → URL 열기 단계 | **반환 0**(거절) |
| `7F7D5D1D-E648-4b56-9161-C5FF277B9C4D=<상품ID>` | `0x00A64C3E` → `0x00A62050` | 차 상점 쿠폰 질의 | 10 | **반환 0** → 클라가 일반 구입 경로로 감 |
| `D065B59C-67EF-4aa9-B822-6A9142299318=…` | `0x00A62D49`, `0x00A64960` | 캐시 선물 확인(`PcGiftPending` 뒤) | 9 | 반환 0(서버 DLL 이 캐시 선물에 `PcGiftPending` 을 안 보내므로 오지 않음) |
| `4A027B02-1C87-46FC-BF8F-6C5C87A6E827`, `8F7D5D1D-…`(`0x00A642ED`), 그 밖 | 충전·약관 등 | "캐쉬 충전" 버튼 등 | 1/11 등 | 반환 0 |

### 2.5 `PcBuyCashPending` 을 받은 클라 (서버 DLL 이 현재 보내는 순서)

GS DLL `cash` 영역은 `PqBuyStock` 처리 안에서 `PcBuyCashPending` → (완료) `PcUpdateInventory` → `PrBuyStock{0}` → `PrGetCashBalance` 를 보낸다(4차 F2 실기). 627 클라는:

| 패킷 | 처리 (ShopStage 구독 vtable 칸) | 동작 | 상태 |
| --- | --- | --- | --- |
| `PcBuyCashPending` | `+0x4C` = `0x00C48753` | `this+988 != 0 && this+992(대기 상품) != 0` 이면 `0x00A626B8(ScBilling, 상품+88, 가격+80, …)`. 실패(0)면 `PqBuyCashCancel{+20 상품 +24, +24 "ShopStage::onPcBuyCashPending::<사유>"}` 송신 | 정적 확인 |
| `PrBuyStock` | `+0x48` = `0x00C48A7F` | `this+988=0`. 결과 0 → `stBuySuccess` 류 + `0x00AF4BEE(-가격)` 떠오르는 글자. 결과 ≠ 0 → `switch(결과-4)`: 16 → **`stCashFailedByLevel`("3레벨 이하는 구매하실 수 없습니다.")**, 20 → 무표시, 하위 16비트 1 → `stBuyFailed` + " (Subcode: 상위 16비트)" | 정적 확인 |
| `PrBuyCashCancel` | `+0x50` = `0x00C4899D` | `this+988=0` 만 | 정적 확인 |

- 빌링 창이 `6487A280…` 에 hwnd 를 돌려주면 `0x00A626B8` 은 1 → `PqBuyCashCancel` 은 나가지 않는다. 0 을 돌려주거나 창이 없으면 클라가 `PqBuyCashCancel` 을 보내지만, 580 처리기 `GS 0x00610790` 은 `PcCashPendingError`(CS 로) + `PrBuyCashCancel` + 보류 해제만 하므로 이미 끝난 구입에는 해가 없다(`handlers-part1.md` 행 63, 기존 문서 정적 확인).
- `0x00A626B8` 첫 검사 `ScBilling+0x14 == 0 → 0` 의 `+0x14` 가 무엇인지(소유 장면으로 추론)는 `미확인`.

### 2.6 서버 결과 코드의 클라 문구 (부수 발견)

설치된 `GameDB00.dbo.NW_BuyCashItem` 은 잔액 부족 때 `@Result = 3`(읽음: 본문 `SET @Result = 3`) → 580 GS 가 `PrBuyStock 16`(4단계 명세 2.2, 기존 정적 확인) → 627 클라 문구 **"3레벨 이하는 구매하실 수 없습니다."**. 잘못된 안내다. 다른 실패(`@Result` 1) → `0x1C0001` → "구매가 실패하였습니다. (Subcode: 28)". 캐시 부족 전용 서버 코드는 627 클라에 없다(`stNeedMoreCash` 는 비KR 클라 로컬 검사에서만 씀). `정적 확인`

---

## 3. 레이아웃 표

### 3.1 서버 패킷 (변화 없음 확인)

| 필드 | 타입·폭 | 조건 | 580 | 627 | 근거 주소 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| `PrGetCashBalance +20` 잔액 | u32 LE | `-1` 이면 클라 무시 | `GS 0x00608D60` 이 씀 | `0x0045A417` r.u32, `0x005A024A` 사용 | 위 | 확인 |
| `PqGetCashBalance` 본문 | 없음 | KR 클라는 송신 안 함 | 처리 `GS 0x00608E40` | `0x005A02B9` | 위 | 확인 |
| `PqBuyStock`(48바이트 객체) +20 상품ID, +24, +28 문자열, +32 인벤토리 idx, +36 [(ItemID u32, 칸 u8)…] | — | — | 처리 `GS 0x0060BD10`(+DLL) | `0x00C477A6` 조립 | 4차 F2 실기 통과 | 확인(실기, 하니스) |

### 3.2 빌링 창 `WM_COPYDATA` (새 계약)

| 방향 | 필드 | 타입·폭 | 값 | 근거 | 상태 |
| --- | --- | --- | --- | --- | --- |
| 클라→창 | 창 찾기 | 최상위 창 제목(UTF-16) | 정확히 `D7CD782E-A5B6-471d-9564-72F87BA18BDF`, 클래스 무관, 숨김 가능. **메시지 전용 창(HWND_MESSAGE)은 FindWindow 로 안 잡히므로 안 됨** | `0x004F068B` | 확인(문자열) / 메시지 전용 창 제외는 Win32 규칙 |
| 클라→창 | `wParam` | HWND | 보낸 클라의 게임 창(`0x01191288`) — 클라 구분 키 | `0x00A6210A`, `0x00A623B9` | 확인 |
| 클라→창 | `COPYDATASTRUCT.dwData` | u32 | 0 | `0x00A62050`(`v15[0]=0`) | 확인 |
| 클라→창 | `cbData` | u32 | 문자열 바이트 수 + 1 | 같은 곳 | 확인 |
| 클라→창 | `lpData` | 바이트 문자열(NUL 포함) | 위 2.4 요청표 | 같은 곳 | 확인(형식) / 코드 페이지 ANSI 는 추론 |
| 창→클라 | `SendMessageW` 반환(LRESULT) | HWND 값 | 처리할 요청이면 **자기 창 HWND**, 거절이면 0 | `v5 == v3` 비교 | 확인 |
| 창→클라 | 회신 대상 | HWND | 요청의 `wParam`(게임 창) | `0x004F0B09` 수신 창 | 확인 |
| 창→클라 | 회신 `wParam` | HWND | **자기 창 HWND**(다르면 클라가 버림) | `0x004F0B09` `a4 == v10[5]` | 확인 |
| 창→클라 | 회신 `lpData` | 바이트 문자열, NUL 종료 필수, ASCII 권장 | 아래 | `0x004C850D` | 확인(NUL 필요) |
| 창→클라 | 잔액 회신(상태 7) | 문자열 | `CASH=<10진 잔액>` — 첫 `=` 뒤를 `_wtoi` | `0x00A64229` | 확인(파싱) / `_wtoi` 추론 |
| 창→클라 | 구입 회신(상태 8) | `|` 구분 3토큰(빈 토큰 금지) | `RESULT=1|RETMSG=OK|CASH=<잔액>`. 토큰0 앞 6자 `RESULT`, 값 `"1"` = 성공. 성공이면 토큰1 무시, 토큰2 → `0x00A64229`. 값이 `"1"` 이 아니면 실패: 토큰1 `RETMSG=<문구>` 대화상자 + `PqBuyCashCancel{0,"onBuyStockRes::"+전체}` 송신 → **실패 회신은 쓰지 않는다** | `0x00A63103` | 확인 |
| 창→클라 | 회신 시점 | — | **`SendMessage` 처리기에서 돌아간 뒤**(클라는 반환을 받은 다음에 상태를 7/8 로 바꾼다). 처리기 안에서 바로 되돌려 보내면 상태 0 에 도착해 버려진다 | `0x00A623C1 call SendMessageW` → `0x00A623C7 cmp eax,hLauncher` → `0x00A623CF mov byte [ScBilling+0x28],7` | 확인 |

---

## 4. DB 계약 (빌링 창이 쓰는 것)

| 단계 | 프로시저/조회 | 인자 | 결과 | 비고 |
| --- | --- | --- | --- | --- |
| 로그인 ID → 계정 | `SELECT AccountID FROM GlobalAccount.dbo.RC_Account WHERE EmailID = @loginId` | nvarchar | int 1행 | `EmailID` = 로그인 ID 는 `rc627server.exe --account add` 가 쓰는 규칙(`launcher\main.cpp` 831·844행) |
| 잔액 | `GameDB00.dbo.RAY_GetCashBalance @AccountID int, @DayKey int, @Balance int OUTPUT, @Granted int OUTPUT` | `@DayKey` = 로컬 날짜 yyyymmdd | `@Balance` 사용, `@Granted` 는 로그만. `RETURN 0` | 설치본 본문 읽음. 행 없으면 0 행을 만든다. **KR 클라는 `PqGetCashBalance` 를 안 보내므로, 일일 +500 규칙은 이 호출이 없으면 영영 실행되지 않는다** → 빌링 창은 반드시 이 프로시저를 쓴다(직접 SELECT 금지) |

계정 식별(클라 구분 → 로그인 ID). 잔액 질의 문자열에는 사용자 정보가 없다(`52401F44…` GUID 만, `0x00A62368`). 그래서 `wParam`(게임 창) → `GetWindowThreadProcessId` → 그 프로세스의 **`0x0118E864`(로그인 ID, ATL `CStringW` 데이터 포인터; 글자 수 = 포인터-12 의 int)** 를 `ReadProcessMemory` 로 읽는다. USN=0 경로에서 로그인 화면에 입력한 ID 가 `0x0070C4A3` 로 여기에 들어간다(launch.md 3.3, 정적 확인). `CStringW` 라는 것은 같은 대입 함수 `0x0040C1B6` 이 UTF-16 상수 문자열에 쓰이고 `0x00A63103` 이 `ptr-12` 를 UTF-16 글자 수로 쓰는 데서 `추론`. 고정 기준 주소라 noguard·multi 바이너리 모두 같다(`.text` 차이 3바이트뿐, launch.md).

---

## 5. 메울 위치

### 5.1 새 구성요소: 빌링 창 (실행기 담당 = `adapter-impl`)

위치: `WORK\native627\launcher\` 에 새 파일(예: `billing.cpp/.h`)로 두고, (1) `rc627server.exe` 가 기동 시 별도 스레드로 띄우는 것(설정 `[billing] enable=1`, 기본 1)과 (2) 클라 PC 가 서버와 다를 때를 위한 단독 실행 `rc627server.exe --billing-only` 를 둘 다 제공하는 것을 권한다. **클라 실행 전에 창이 떠 있어야 한다**(FindWindow 는 클라 기동 때 1회). x86 빌드(기존 런처와 같음).

동작 명세:

1. 최상위 숨김 창 생성: `CreateWindowExW(0, <임의 클래스>, L"D7CD782E-A5B6-471d-9564-72F87BA18BDF", WS_POPUP, 0,0,0,0, NULL, …)`, `ShowWindow` 하지 않음. 같은 제목 창이 이미 있으면(진짜 런처나 다른 인스턴스) 시작하지 않고 로그만.
2. `ChangeWindowMessageFilterEx(hwnd, WM_COPYDATA, MSGFLT_ALLOW)` (클라가 관리자 권한일 때를 대비; 클라 자신도 `0x004DE325` 에서 같은 필터를 연다).
3. `WM_COPYDATA` 처리(`wParam`=게임 창 G, `lpData` 를 `cbData` 길이까지 바이트로 복사, 끝의 NUL 제거):
   - 접두 `52401F44-E3B9-4bc9-A58F-89A477DF3726` → 할 일 `{G, BALANCE}` 를 큐에 넣고 `PostMessage(self, WM_APP+1)`, **반환 `(LRESULT)self`**.
   - 접두 `6487A280-3B1C-4e8f-9DA5-FDADD9978041=` → `{G, BUY, 상품ID, 캐릭터ID}` 큐, 반환 `self`.
   - 그 밖 모든 요청 → 로그만 남기고 반환 0.
4. `WM_APP+1` 처리(큐 소비, UI 스레드에서): 
   - G 가 `IsWindow` 가 아니면 버림.
   - 계정 해석: G → PID → `OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION)` → `0x0118E864` 의 포인터 p → `p-12` 의 길이 n(1..64) → UTF-16 n 글자 → `RC_Account.EmailID` 로 AccountID. 실패하면 이 G 에 대해 마지막으로 성공한 AccountID 를 쓰고, 그것도 없으면 잔액 0.
   - 잔액: `RAY_GetCashBalance(AccountID, yyyymmdd, …)`.
   - BUY 는 **회신 전 대기**(임의 규칙): 서버 DLL 의 차감이 끝나도록 최대 1500ms 동안 250ms 간격으로 `RAY_CashLog` 에서 `AccountID` 의 가장 큰 `LogIDX` 가 요청 수신 시점보다 커졌는지 보고, 커지면 곧바로, 아니면 1500ms 뒤 잔액을 읽는다.
   - 회신: `COPYDATASTRUCT{dwData=0, cbData=strlen+1, lpData}` 를 `SendMessageTimeoutW(G, WM_COPYDATA, (WPARAM)self, (LPARAM)&cds, SMTO_ABORTIFHUNG, 2000, …)` 로. 문자열: BALANCE → `CASH=<n>`, BUY → `RESULT=1|RETMSG=OK|CASH=<n>`. 실패 회신(`RESULT≠1`)은 보내지 않는다(서버가 이미 `PrBuyStock` 으로 성패를 알렸다).
5. 로그(런처 로그): 요청 문자열, G, PID, 로그인 ID, AccountID, 잔액, 회신 결과, `SendMessage` 반환.
6. DB 연결: 기존 `launcher\db.*`(ODBC) 재사용, 계정은 런처가 이미 쓰는 서버 계정. 읽기 + `RAY_GetCashBalance` 실행만.

여러 클라: 모두 같은 창을 찾지만 `wParam` 이 클라마다 다르므로 위 규칙으로 구분된다.

### 5.2 GS DLL (`native627\src\gs\h_cash.cpp`) — 바꿀 것 없음

- `PqBuyStock`(`0x0060BD10` 디투어)·`PqBuyCar`(`0x0060D820`)·완료 `0x00617670`·칸 28(`0x008EAA14`)은 그대로 쓴다. 빌링 창이 생기면 실제 클라가 `PqBuyStock`/`PqBuyCar` 를 보내므로 4·5차에 하니스로 통과한 경로를 탄다.
- `PcBuyCashPending` 은 **계속 보낸다**(빌링 창이 `6487A280…` 를 받아 구입 직후 하단 바를 새 잔액으로 갱신하는 데 이 패킷이 필요). 지우면 하단 바는 상점 재진입 때만 갱신된다.
- 칸 28·`PrGetCashBalance` 는 KR 화면에 쓰이지 않지만 해도 없으므로 둔다.

### 5.3 SQL (`sql-impl` 담당)

| 대상 | 변경 | 이유 |
| --- | --- | --- |
| `GameDB00.dbo.NW_BuyCashItem` | `RAY_SpendCash` 잔액 부족 분기의 `SET @Result = 3` → `SET @Result = 1` | 3 → `PrBuyStock 16` → 627 문구 "3레벨 이하는 구매하실 수 없습니다."(2.6). 1 → `0x1C0001` → "구매가 실패하였습니다. (Subcode: 28)". 더 맞는 코드는 없다 |
| `GameDefinition.dbo.GetContentRelease` | 변경 불필요(선택: `hasCashShop=true` 명시) | `hasCashShop` 기본 1 이고 KR 게이트와 무관. `Cash2Free` 는 KR 게이트를 열지 않는다(`0x00C477A6`/`0x00C47EA4` 에 참조 없음). 지금 키 19개 중 이 흐름에 영향을 주는 키 없음 |
| `NW_BuyCashCar` 실패 → `PrBuyCar 4` | 이번 범위 밖 | 627 차 상점 `PrBuyCar` 처리(`0x00C3B127`)의 4 문구 `미확인` |

### 5.4 콘텐츠 키 (질문 4)

클라가 읽는 상점 관련 키와 이 흐름 영향(`settings\client-settings.csv` + 이번 확인):

| 키 | 기본 | 읽는 곳 | 지금 서버 | D2 영향 |
| --- | --- | --- | --- | --- |
| `hasCashShop` | 1 | `0x005A02B9`(비KR 잔액 요청), `0x00AF038E`(비KR 하단 바), `0x00AE4F74`, `0x00AEF2D4`, `0x00AF0781`, `0x00ABE344`, `0x00B47364`(버튼·메뉴) | 안 보냄(=1) | 없음 |
| `Cash2Free` | 0 | `0x00C47330`·`0x00C64E8B`(가격 검사 통과), `0x00C382DA`·`0x00C39136`(차), `0x009599B9`, `0x00B6594C` | 안 보냄(=0) | 없음(KR 게이트와 별개) |
| `VIPSystem` | 0 | `0x007F5525`, `0x00C3C99C` | true | VIP 탭 표시(이미 보임) |
| `BullsShop`, `CapsuleCategory`, `ICafe`, `NWPcBang`, `randomCapsule` | — | `0x00C3C99C`(상점 UI 탭) | 안 보냄 | 없음 |
| `chargeUrl` | 빈 값 | `0x00B64F15`, `0x00C46468` | 안 보냄 | "캐쉬 충전" 버튼(빈 값이면 안 엶, 추론) |
| `pubtest`(Raycity.0m, 서버 키 아님) | 0 | `0x005026B8`(+0x2C) | — | 게이트 5. 쓰지 않음 |

---

## 6. 검증 방법 (verifier)

준비: 빌링 창을 띄운 **뒤** 클라 실행. 12585(계정 42577, `RAY_CashBalance` 100,500).

| # | 관찰 | 통과 기준 |
| --- | --- | --- |
| V1 | 빌링 창 로그 | 클라 기동 직후 아무 요청 없음. 로그인·필드 진입 정상(USN=0 경로라 런처 재인증 `0x0070C736` 안 탐) |
| V2 | 게임 샵 진입 | 빌링 창 로그에 `52401F44-…` 수신, `SendMessage` 반환 = 창 HWND, 로그인 ID `testuserkr` → AccountID 42577, 회신 `CASH=100500`(그날 첫 조회면 +500). **하단 바 캐시 칸 = DB 값**(캡처) |
| V3 | VIP [VIP]골드카드(3,000) 구입 → 확인 | `stNotYetCashItem` 대화상자 **없음**. 클라 tx `PqBuyStock{27701,…}`; rx `PcBuyCashPending`, `PcUpdateInventory`, `PrBuyStock{0}`, `PrGetCashBalance`. GS 로그 `cash: PqBuyStock … completed as RAY…: granted`. 빌링 창 로그 `6487A280-…=27701|…` 수신 후 회신 `RESULT=1|RETMSG=OK|CASH=97500`. 클라 tx 에 `PqBuyCashCancel` **없음**. 하단 바 97,500, 물품창에 VIP 카드 1개, DB `RAY_CashBalance` 97,500, `RAY_CashLog` -3000(stock 27701) 1행 |
| V4 | 잔액 부족(DB 를 1,000 으로 둔 뒤 재진입 → 3,000 상품 구입) | `PrBuyStock` 실패. SQL 수정 전 문구 "3레벨 이하…", 수정 후 "구매가 실패하였습니다. (Subcode: 28)". 이어서 클라가 `690D6E17-…` 를 보내 빌링 창이 0 반환 → 클라 tx `PqBuyCashCancel`(사유 "…Cannot find available URL") → rx `PrBuyCashCancel`. 바로 다음 정상 구입(DB 를 다시 올린 뒤) 처리됨 |
| V5 | 잡화 탭 캐시 상품, 레인 상품 각각 1회 | 캐시: V3 와 같음. 레인: 빌링 창 요청 없음, 기존과 같음 |
| V6 | 2클라(12579·12585) 동시 상점 진입 | 빌링 창이 두 게임 창을 구분해 각자 계정 잔액(900 / 100,500)을 회신 |
| V7 | 회귀: 캐시 선물, 차 상점 캐시 차 | 선물: 빌링 창 요청 없음(서버가 `PcGiftPending` 생략). 차: 빌링 창에 `7F7D5D1D-…` 수신·0 반환 → `PqBuyCar` 송신·`PrBuyCar 0` |

실패 시 갈림 지점: V2 에서 요청이 안 오면 → 창 제목·최상위 여부·클라보다 먼저 떴는지, 또는 `ScBilling` 틱(`0x00A61C7A`) 미호출(디버거로 `0x00A62368` 중단점). 요청은 오는데 표시가 0 이면 → 회신 `wParam`·NUL·회신 시점(상태 7 전 도착) 확인(`0x004F0B09`, `0x00A61DA5` 중단점, `[ScBilling+0x28]` 상태 바이트).

---

## 7. 남은 불확실성 (영향 큰 순)

1. **`ScBilling` 틱이 상점에서 실제로 돌아 잔액 요청을 보내는지**(vtable 칸 5 = 갱신 추론). 안 돌면 하단 바는 구입 회신(상태 8) 때만 갱신된다. V2 로 판정.
2. **`0x0118E864` 가 UTF-16 `CStringW` 인지**(추론). 틀리면 계정 해석 실패 → 잔액 0 표시. 대안: GS DLL 이 연결별 (클라 IP:포트 → AccountID) 행을 DB 에 쓰고, 빌링 창이 `GetExtendedTcpTable` 로 G 의 PID 가 GS 에 붙은 로컬 포트를 찾아 조회(연결 객체의 소켓 위치를 새로 찾아야 함, `미확인`).
3. **`0x00A626B8` 의 `ScBilling+0x14` 가 0 이 아닌지**. 0 이면 구입 회신 경로가 안 열리고 클라가 `PqBuyCashCancel` 을 보낸다(구입 자체는 서버에서 이미 끝나 해 없음). 하단 바는 재진입 때만 갱신. V3 의 `PqBuyCashCancel` 유무로 판정.
4. 회신 바이트 문자열의 코드 페이지(ANSI 추론). 숫자·ASCII 만 쓰면 영향 없음.
5. 필드·차고 등 다른 장면의 하단 바: 새 `ScMenubar` 는 0 으로 만들어지고(`0x00AF0781`), 그 장면에 `ScBilling` 이 없으면 0 으로 남는다(`추론`). 상점 밖 캐시 표시는 이 명세로 고쳐지지 않을 수 있다.
6. `PrBuyCar 4` 의 627 문구, 쿠폰 질의 거절(0 반환) 뒤 차 상점이 실제로 `PqBuyCar` 로 넘어가는지(`0x00C36B78` 의 실패 분기는 정적으로 일반 경로 확인, 실기 미확인).
7. 원래 627 KR 서버가 `PcBuyCashPending` 뒤 무엇을 기다렸는지(CS `PqSlaveBuy`)는 클라에서 보이지 않는다. 이 명세는 서버가 즉시 끝내는 현재 DLL 동작을 전제로 한다.
