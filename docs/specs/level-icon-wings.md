# HUD 레벨 아이콘 날개(레전드 심볼) 명세

작성 2026-11-25, re-analyst. 정적 분석만 했다. 실기는 돌리지 않았다.

## 0. 기존 문서와 다른 점 (먼저 읽을 것)

- `analysis-v2\50-diff-580-627\client-590-vs-627\logic-review\server-impact.md` 102행과 `60-server627-spec\features\31-rentacar-legend.md`는 "`PrRelayClientInfo` u16 +540이 <5, <3이면 `legend_symbol_2/3`"이라고 적었다. 이 설명은 틀렸다. `CL627 0x00799061`은 `PrRelayClientInfo` 처리기가 아니다. 레벨 아이콘 UI 위젯 `GeChrLevelIcon`의 setter다(RTTI 등록 `CL627 0x010585C4` → 팩터리 `0x00799A7E` → 생성자 `0x00798E78`, 544바이트). 위젯 안 +540(u16)은 레전드 포인트를 담는 멤버이고, 패킷의 필드 오프셋이 아니다. 근거는 의사코드를 직접 읽은 것이라 이쪽이 더 강하다.
- 기존 문서의 분기 경계도 반대였다. 값이 1~2면 `legend_symbol`, 3~4면 `legend_symbol_2`, 5 이상이면 `legend_symbol_3`이고, 0이면 그리지 않는다.
- 580 GS에는 날개 값을 계산해서 보내는 코드가 이미 있다(2절). EXE 패치와 프로시저 수정은 필요 없다. 지금 날개가 안 보이는 원인은 테스트 캐릭터(`testuser` 12579, `testuserkr` 12585)가 레전드 차량을 한 대도 갖고 있지 않아서다(DB SELECT로 확인).

## 1. 결론

- 날개는 레전드 포인트(u16)가 1 이상일 때 레벨 아이콘(32x32) 뒤에 그려지는 64x64 이미지다(`ui\level.jmd`의 `legend_symbol*.png`). 레벨 50과는 관계가 없다. `정적 확인`
- 580 GS는 레전드 포인트를 "보유 차량 중 차종 클래스가 9(레전드)인 차량 수 + 치트로 넣은 기본값(기본 0)"으로 계산한다. 이 값을 `PcCharacterLegendPoint{u32 CharacterID, u16 point}`로 보내고, 627 클라이언트는 같은 레이아웃으로 받는다. 레전드 클래스 9 차량은 2001~2009, 9종이다. `정적 확인`(차종 클래스 필드의 뜻은 `추론`)
- 그러므로 레전드카를 1~2대 가지면 1단계 날개, 3~4대면 2단계, 5대 이상이면 3단계가 뜬다.

## 2. 레이아웃 표

### 2.1 `PcCharacterLegendPoint` (opcode 0x60330899, GS→C)

| 필드 | 타입·폭 | 조건 | 580 GS 쓰기 | 627 CL 읽기 | 근거 주소 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| +20 CharacterID | u32 LE | 없음 | `*(session+12)` | +20 | GS write `0x0043A190`, CL read `0x0042F453` | 정적 확인 |
| +24 LegendPoint | u16 LE | 없음 | `0x0053A2A0`에서 계산한 값 | +24 | 같은 곳 | 정적 확인 |

- 직렬화는 580 GS, 590 SG, 627 KR이 모두 같다(`u32 u16`, `40-versions\serializer-changes.csv` 100행 `same`). 어댑터 변환은 필요 없다. `정적 확인`
- 627 클라이언트 처리기 `CL627 0x005AFD3C`의 동작: 패킷의 CharacterID가 내 캐릭터(`charObj+12`)와 같고 값이 바뀌었을 때만 `word_118E768+1018`(보호 u16, setter `0x004B5A4C`)에 저장한 뒤 `0x005A29AC`로 갱신을 알린다. 다른 캐릭터 ID로 온 패킷은 버린다. `정적 확인`
- 이 필드를 바꾸는 곳은 이 처리기와 캐릭터 초기화(`0x005A48DE`, 값을 0으로 되돌림) 둘뿐이다. 패킷이 오지 않으면 값은 0이고 날개도 없다. `정적 확인`

### 2.2 클라이언트 표시 규칙 (`GeChrLevelIcon` setter `CL627 0x00799061`)

| 값(u16) | 그리는 것 | 크기 | 상태 |
| --- | --- | --- | --- |
| 0 | 심볼 위젯(+528) 숨김 | - | 정적 확인 |
| 1~2 | `legend_symbol` (금색 작은 날개, 아래쪽 반원) | 64x64 | 정적 확인 |
| 3~4 | `legend_symbol_2` | 64x64 | 정적 확인 |
| 5 이상 | `legend_symbol_3` (노란 큰 날개, 원형 테두리) | 64x64 | 정적 확인 |

- 레벨 아이콘 이미지 이름은 `m%d`(남) 또는 `f%d`(여)다(`0x0059B8EE`). 레벨 상한은 설정 `newUserLevelTable`이 있으면 50, 없으면 45다(`0x005B4A65`). 날개 조건에는 들어가지 않는다. `정적 확인`
- 이미지 묶음은 `level`(`off_10869F8`), 파일은 `Data\ui\level.jmd`의 `legend_symbol.png`·`legend_symbol_2.png`·`legend_symbol_3.png`이다. 모두 64x64 PNG이고, 직접 풀어서 날개 모양임을 확인했다. `정적 확인`
- HUD는 `0x00B4B2ED`에서 (레벨, 성별, 레전드 포인트) 묶음(`0x005AFCC3`가 +1018을 읽음)이 바뀌면 `0x00B4C8A0`이 `sub_79965B(-1, 255, 0xFFFF)`로 다시 그린다. 0xFFFF는 "내 값(+1018)을 쓰라"는 뜻이다. `정적 확인`
- UI 스크립트에서도 위젯 속성 `Level`·`Gender`·`LegendPoint`로 같은 setter를 부른다(`0x00799840`). `정적 확인`

### 2.3 다른 화면의 같은 날개

| 화면 | 값의 출처 | 서버 관여 | 상태 |
| --- | --- | --- | --- |
| 내 HUD, 내 프로필 창(`0x0087CC0F`, 내 데이터 +580) | +1018 = `PcCharacterLegendPoint` | GS가 보냄 | 정적 확인 |
| 다른 유저 차 위 이름표(`0x00CCCD38` → `0x00CCC7CD`, 32x32 쿼드에 같은 3단계 규칙) | `OcParamCar` +858(u16). 각 클라이언트가 자기 +1018을 넣어 만든다(`0x005A21EB`, `0x00B29CA6`) | P2P(`GopNewObject` 등) 운반. GS는 해석하지 않음 | 정적 확인(운반 경로는 `objects\carriers.csv` 기준 추론) |
| 다른 유저 정보 보기 | `ClientInfo_UserInformation` +100(u16). 대상 클라이언트가 자기 +1018로 채움(`0x005A8302`) | `PqRelayClientInfo` → GS `0x0057B710` → `PqClientInfo` → 대상 `PrClientInfo` → GS `0x0057B930` → `PrRelayClientInfo`. 객체 112바이트는 580과 627이 같다 | 정적 확인(GS가 객체를 그대로 중계하는지는 추론) |
| 레이스 결과·레이스 화면(`0x00BC091A`, OcParamCar +856·+858) | 위와 같은 `OcParamCar` | P2P | 추론 |
| 파티 창(`0x0089ED25` → `0x0089D317`, 멤버 원소 +22) | 파티 멤버 벡터 `dword_118BC64`(원소 60바이트). 어느 패킷이 +22를 채우는지는 추적하지 못함 | 미확인 | 미확인 |
| 길드전 대기실(`0x00AB5D5C` → `0x00AB45C6`, 16바이트 원소 +12) | 서버 목록 패킷으로 보임 | 미확인 | 미확인 |
| 존 마스터·미션 목록(`0x00848925`) | 상수 0을 넘김 → 날개 없음 | 없음 | 정적 확인 |

다른 유저에게 보이는 날개도 결국 그 유저의 클라이언트가 GS에서 받은 `PcCharacterLegendPoint` 값에서 나온다. 따라서 GS가 1번 패킷만 바르게 보내면 HUD, 이름표, 정보 창이 함께 맞는다(파티·길드전 목록은 미확인).

## 3. 580 GS가 이미 하는 것

### 3.1 계산과 송신: `GS 0x0053A2A0` (thiscall, `this` = 캐릭터+2784, `(owner, sendFlag)`)

```
point = this.base(+432, u16)                        // 기본 0 (생성자 0x0052E490)
for each car in this.carVec(+52..+56, 원소 40바이트):
    if car[+36](u8) == 0 and CarClass(car[+8] CarID) == 9: point++
this.cur(+48) = point
if sendFlag && point != this.lastSent(+50) && session:
    send PcCharacterLegendPoint{CharacterID=session+12, point}; lastSent = point
```

- `CarClass(id)` = `GS 0x006BF980`(`ecx=0x9649A8`, 해시 맵 `+0xB8`에서 정의를 찾아 `def+8` 바이트를 돌려줌, 없으면 -1). 이 맵은 기동 시 `GS 0x006BF020`이 gameDefDb `GetCarList`(열: smallint CarID, nvarchar 이름, tinyint 클래스)로 채운다. `def+8`이 세 번째 열인 CarClass라는 것은 `추론`이다. 다만 native627의 `h_upgrade.cpp`·`hook_table_upgrade.h`도 같은 함수를 "car class"로 쓰고 있다.
- `car[+36]`은 GetCarList로 읽은 보유 차량이면 0이다. GetRentCarList 경로에서 넣는 원소는 1로 보인다(`GS 0x0053A890`). 렌터카가 제외되는지는 `추론`이다.
- 중복 행도 센다. 같은 CarID를 두 대 가지면 2로 센다. `정적 확인`

### 3.2 호출 지점 (`정적 확인`)

| 호출 | 송신 | 언제 |
| --- | --- | --- |
| `GS 0x0055B3A0` l.1176 `sub_53A2A0(char+2784, char, 1)` | 함 | 캐릭터 선택·로그인 완료(`"Login"` 로그 직전) |
| `GS 0x006106F0` (`PqAcquireCar 0x00608F30`, `PqBuyCar 0x0060D820`, `PqAcceptGiftCar 0x0058BA00`, 쿠폰 `0x0059E350` 등에서 호출) | 함 | 차량 획득 직후 |
| `GS 0x0053A480` ← `0x0053A890`(차량 목록 재적재) | 안 함 | 값만 다시 계산. 차를 팔거나 만료돼도 다음 송신 계기 전까지 패킷이 나가지 않는다 |
| `GS 0x0058E2A0` case 0x1E (`PqCheatCode` 30 = 클라이언트 콘솔 `legendpoint <n>`, 문자열 `CL627 0x00BDEF9B`) | 함 | base = n으로 바꾼 뒤 송신. 메모리에만 있고 DB에 저장하지 않는다 |

### 3.3 DB 계약

- 저장하는 열은 없다. 값은 매번 `GameDB00.dbo.GetCarList`(보유 차량, `CarType <> 3`)와 `GameDefinition.dbo.GetCarList`(`RC_GetCarList.CarClass`)에서 계산한다.
- 현재 작업 DB(SELECT로 확인):
  - `GameDefinition.dbo.RC_GetCarList`: CarClass 9는 9종, CarID 2001 Escarabajo ~ 2009 Pegasus. `RC627_CarClassText` ClassID 9가 있다(이름은 드라이버 인코딩 문제로 깨져 보임).
  - `GameDB00.dbo.RC_CarInfo`: 12579(testuser, Lv50)·12585(testuserkr, Lv50)는 레전드 차량 0대. 610(`[Tester] Randelwizely`)은 9행(2006·2008이 2대씩)이라 값은 9이고 3단계가 기대된다. 11072·11105는 1대씩이라 1단계가 기대된다.
- `GetCharacterInfo`의 `@LegendAcquirePoint`, `BuyLegendAPSkill`, `UndoLegendSkill`의 `LegendAcquirePoint`는 레전드 스킬 습득 포인트다. 날개와는 다른 값이다. `정적 확인`(치트 "legend" 경로 `0x53B930`는 별개)

## 4. 메울 위치

| 대상 | 할 일 | 필요성 |
| --- | --- | --- |
| native627 DLL | 없음. 패킷 레이아웃이 같고, DLL은 `PcCharacterLegendPoint`를 건드리지 않는다(`src\gs` grep 결과 없음) | - |
| SQL 프로시저 | 없음. 규칙은 EXE 안에 있고 저장 열도 없다 | - |
| 정의 데이터 | `RC_GetCarList`에서 2001~2009의 CarClass=9를 유지한다. KR 정의 동기화(`install-kr-definition-sync627.py` 계열)가 이 값을 다른 값으로 덮지 않는지 확인한다 | 확인만 |
| 테스트 데이터 | 날개를 보려면 테스트 캐릭터가 레전드카를 가져야 한다. 방법 a: 게임 안에서 레전드카를 얻는다(레전드 퀘스트·상점 경로는 기능 31의 범위). 방법 b: `RC_CarInfo`에 CarID 2001~2009 행을 `CarType=1`로 넣는다. 다른 열은 기존 행을 본뜨고, 넣기 전에 해당 캐릭터 행을 백업한다. 방법 c: GM 치트 `legendpoint 5`(DB 변경 없음, 로그아웃하면 사라짐) | 검증용 |
| (선택) 판매·만료 후 갱신 | 차를 잃어 값이 줄 때도 `PcCharacterLegendPoint`가 나가게 하려면 `0x0053A890` 끝의 `sub_53A480`(sendFlag 0) 호출을 sendFlag 1로 바꾼다. 원본 580의 동작은 다음 로그인 때 갱신되는 것 | 낮음, 임의 개선 |

원본 627 본섭 규칙(레전드카 수, 중복 포함 여부, 렌터카 제외 여부)을 적은 클라이언트 문자열·도움말은 찾지 못했다. `etc\manual.jmd`의 `legend`와 `legend-reward*` 항목은 열어 보지 않았다(`미확인`). 단계 경계 1/3/5와 레전드카 9종은 "보유 레전드카 수"라는 580 규칙과 잘 맞는다. 그래서 580 규칙을 그대로 쓰는 것을 제안한다.

## 5. 검증 방법 (verifier)

1. 캐릭터 610(9대)으로 로그인한다. GS→C `PcCharacterLegendPoint`(0x60330899)가 `{CharacterID=610, 9}`로 한 번 나가는지 보고, HUD 레벨 아이콘 뒤에 `legend_symbol_3`(노란 원형 날개)이 뜨는지 본다.
2. 11072 또는 11105(1대)로 같은 확인을 한다. 기대는 값 1, `legend_symbol`이다.
3. testuserkr(0대)는 패킷이 나가지 않고 날개도 없어야 한다(현재 증상과 일치해야 함).
4. 레전드카가 없는 캐릭터로 레전드카를 얻는다(구매·획득·치트 acquire). 직후 패킷 `{id, 1}`이 나가고 HUD가 바로 바뀌는지 본다.
5. 2클라이언트(포커스 우회 필요)로 상대 차 위 이름표와 "정보 보기" 창에 같은 날개가 뜨는지 본다. 파티 창과 길드전 대기실도 본다(미확인 항목).
6. 갈림 지점: 1에서 패킷 값이 0이면 `0x006BF980`의 클래스 해석이 틀린 것이다. `0x0053A336`(`cmp ecx,9`)에서 ecx를 관찰한다. 패킷 값은 맞는데 그림이 없으면 클라이언트 `0x005AFD3C`에서 CharacterID 비교를 확인한다.

## 6. 남은 불확실성 (영향이 큰 순서)

1. `def+8`이 `GetCarList`의 CarClass 열인지(`추론`). 틀리면 레전드카를 가져도 0이 된다. 5절 1번으로 바로 갈린다.
2. 원본 627 본섭 규칙이 580과 같은지(중복 차량, 렌터카, 다른 가산 요소). 클라이언트에는 계산식이 없다. `미확인`
3. 파티 창과 길드전 대기실 목록의 레전드 필드(+22, +12)를 어느 패킷이 채우고, 580 서버가 그 자리에 무엇을 싣는지. `미확인`. 틀리면 그 두 화면에서만 날개가 빠진다.
4. 레전드카를 게임 안에서 얻는 경로(레전드 퀘스트, 상점 탭 `car_shop_tab_legend.xml`)가 지금 서버에서 동작하는지는 기능 31의 범위다. 이번에 보지 않았다.
5. 차량을 잃었을 때 즉시 갱신되지 않는 것(580 원래 동작). 표시 영향은 작다.
