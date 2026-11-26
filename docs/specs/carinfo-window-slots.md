# 차량 정보(Y) 창의 숨은 칸 — 세이버·엠블럼·터보차저(성능 탭)와 외형·컬러·외형2 탭

작성: 2026-11-26, re-analyst. 정적 분석과 DB SELECT/EXEC 조회만 했다(서버·클라 기동 없음, IDA 쓰기 없음).
표기: `정적 확인`(627 의사코드·PE 바이트에서 직접 읽음) / `실기 확인` / `추론` / `미확인`.
근거 바이너리: `627-original-analysis\executable\Raycity627KR-analysis.pe`(CL627), 의사코드 `627-original-analysis\evidence\Raycity627KR-recovered\pseudocode.ndjson.gz`.

## 1. 결론

- 세 칸은 **서버가 보내는 콘텐츠 키**로만 결정된다. 캐릭터 레벨·차량 등급·차량 정의·장착 인벤토리 칸 수·UI 스크립트는 이 분기에 관여하지 않는다(`정적 확인`).
- `GeEquipInventory` 생성자 `CL627 0x007FA602`의 성능 탭 분기(`a2 == 0`, l.858~)가 엔진(11)·기어/트랜스미션(12)·부스터(13)·스티어(14)·타이어(15)·브레이크(16) 6칸은 무조건 만들고, 나머지 3칸은 설정 맵 bool 조회 `0x004DE596(byte_1190EF0+4, key, &default=0)`가 참일 때만 만든다:
  - 칸 41 `wrSaver` ← 키 `Saver`(문자열 `0x01082B98`), l.927–947
  - 칸 43 `wrEmblem` ← 키 `EquipEmblem`, l.949–969
  - 칸 46 `wrTurboCharger` ← 키 `TurboCharger`, l.971–991
  (모두 `정적 확인`: 칸 번호는 `sub_7F8BDE(a1: 41/43/46, …)`, 컨트롤 이름 `0x0109E180`/`0x0109E154`/`0x0109E118`를 PE에서 UTF-16으로 읽음.)
- 설정 맵(`0x01190EF0+4`)은 로그인 때 `PrFirstPacket +28` 맵으로 **통째로 교체**되고 그 출처는 `GameDefinition.dbo.GetContentRelease`다(기존 `analysis-v2\60-server627-spec\settings\README.md` 1항, `정적 확인`). 현재 그 프로시저는 7키(timeChange, hasLegendSystem, newUserLevelTable, newCarLevelTable, newCarSkill, newUserSkill, hasSkillCancel)만 돌려준다(2026-11-26 DB 조회). 세 키가 없으므로 기본값 0 → 칸 미생성. 이것이 증상의 원인이다(`정적 확인` + DB 조회. 실기 대조는 5절).
- KR `Raycity.0m`에도 세 키는 없다(`Exterior2Open="true"`만 있음, `_work\cl-core-boot\Raycity.0m.xml`). 사용자 사진(원본 KR 서버, 9칸)은 KR 서버가 세 키를 참으로 보냈다는 뜻이다(`추론`).
- 기존 문서와의 차이: 없음. `client-settings.csv`의 `TurboCharger`·`TPart` "외장 … 탭" 설명은 부정확하다 — `TurboCharger`는 **성능 탭** 칸 46, `TPart`는 외형 탭 칸 47 하나다(이 문서가 의사코드 근거로 정정).

## 2. 칸 생성 조건 표 (`CL627 0x007FA602`, `GeEquipInventory` 생성자, a2 = 탭)

bool 조회 함수 `0x004DE596(this=map, key, &default)`: 키가 없으면 `*default`, 있으면 `0x00D659D2`로 해석(`1/0, yes/no, true/false, on/off`, 대소문자 무시; 해석 실패 시 기본값). 해석 규칙은 기존 `settings\README.md` 표의 `정적 확인`을 인용.

| 탭(a2) | 칸 | 컨트롤 | 조건(키, 기본값) | 지금 서버 | 원본 KR(사진) | 근거 줄(의사코드) | 상태 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 성능(0) | 11,14,15,13,16,12 | 엔진·스티어·타이어·부스터·브레이크·기어(트랜스미션) | 무조건 | 보임 | 보임 | l.860–926 | 정적 확인(실기 캡처 일치) |
| 성능(0) | **41** | `wrSaver` (x160,y100) | `Saver`, 0 | 없음 → 숨김 | 보임 | l.927–947 | 정적 확인 |
| 성능(0) | **43** | `wrEmblem` (9,9) | `EquipEmblem`, 0 | 없음 → 숨김 | 보임 | l.949–969 | 정적 확인 |
| 성능(0) | **46** | `wrTurboCharger` (307,9) | `TurboCharger`, 0 | 없음 → 숨김 | 보임 | l.971–991 | 정적 확인 |
| 외형(1) | 9,0,17,…,1,4,19,18 | 기존 외형 칸 | 무조건 | 보임 | 보임 | l.341–485 | 정적 확인 |
| 외형(1) | **47** | `wrTPart` | `TPart`, 0 | 숨김 | 미확인(사진 없음) | l.486–507 | 정적 확인 |
| 외형2(2) | 35,33,32,27,31,29,34,28,30,44 | 2차 부품·유리2 | 무조건 | 보임 | — | l.509–684 | 정적 확인 |
| 외형2(2) | **36,37,38** | lamp2·hood2(?)·plate2 위치 | `Exterior2Open`(0) **AND** `Exterior2Key`(1) | 숨김(`Exterior2Open` 없음) | — | l.611–672 | 정적 확인 |
| 컬러(3) | 24,25,26,20–23 | 페인트1–3·데칼 | 무조건 | 보임 | — | l.685–822 | 정적 확인 |
| 컬러(3) | **40** | 코팅 페인트 | `coatingPaint`, 0 | 숨김 | — | l.742–783 | 정적 확인 |
| 컬러(3) | **39** | 부스터 페인트 | `boosterPaint`(문자열 `0x010965A4`), 0 | 숨김 | — | l.750–836 | 정적 확인 |
| 컬러(3) | **42** | 언더네온 | `Underneon`(문자열 `0x0108AD1C`), 0 | 숨김 | — | l.687–851 | 정적 확인 |
| — | **45** | 드라이버 | 이 창에서 만들지 않음(`sub_7F8BDE(a1: 45)` 호출 없음) | — | — | 함수 전체 | 정적 확인 |

칸 41·43의 툴팁·갱신은 `CL627 0x007FE902`(l.698 `Saver` → 칸 41 `stSaverTooltip1/2`, l.841 `EquipEmblem` → 칸 43 `stEmblemToolTip1/2`)가 같은 키로 다시 확인한다(`정적 확인`).

## 3. DB 계약 (`GameDefinition.dbo.GetContentRelease @CountryCode nvarchar(2)`)

- 결과셋 1개, 열 순서 `ContentName nvarchar(64)` · `ContentValue nvarchar(64)` · `Description nvarchar(64)`. CS(`0x00449AE0`)는 열1→열2를 맵에 넣고 열3은 버린다(기존 문서 인용). 값은 지금 행들과 같은 `N'true'`를 쓴다(이미 동작하는 행과 같은 형식이므로 해석 실패 위험 없음 — `추론`, 파서 규칙은 정적 확인).
- CS가 시작할 때 한 번 읽는다(`추론`, 기존 설치기 주석) → 설치 후 **CenterServer 재시작 + 클라 재로그인** 필요.

## 4. 메울 위치

### 4.1 어댑터/네이티브 DLL: 바꿀 것 없음
`native627` 소스에 콘텐츠 키를 다루는 코드는 없다(grep 0건). 칸 41·43·46의 장착·저장·능력치 합산은 이미 서버에 있다: 칸 41(세이버)은 580 원래 칸, 43·46은 `native-slot48.md`의 `equip_cell_type`(42–47 → 126,127,102,128,129,130)과 `slot48_stats`(능력치 루프 48칸). 따라서 지금도 서버 능력치에는 12579의 칸 41·43·46 옵션이 들어가 있고, 클라 UI만 칸을 안 그리는 상태다(`추론`: 소스·명세 기준, 실기 미확인).

### 4.2 SQL: 키 추가 (A단계 = 이번 증상, B단계 = 같은 원인으로 숨은 외형 칸)

A단계 키: `Saver`, `EquipEmblem`, `TurboCharger`.
B단계 키(권고, 프로젝트 원칙 "기능은 전부 켠다"): `Exterior2Open`, `Exterior2Key`, `TPart`, `Underneon`, `coatingPaint`, `boosterPaint`. B는 부작용 검토가 A보다 얕다(6절).

반드시 **네 파일을 함께** 바꿔야 한다(설치기들이 서로의 키 목록을 검사함):

1. `WORK\time-change627-content.sql` — `FROM (VALUES …)` 둘째 줄 끝을 바꾼다.
   현재:
   ```
                      (N'newCarSkill', 4), (N'newUserSkill', 5), (N'hasSkillCancel', 6)) AS Entries(ContentName, Ord)
   ```
   A단계:
   ```
                      (N'newCarSkill', 4), (N'newUserSkill', 5), (N'hasSkillCancel', 6),
                      (N'Saver', 7), (N'EquipEmblem', 8), (N'TurboCharger', 9)) AS Entries(ContentName, Ord)
   ```
   A+B단계: 위 `(N'TurboCharger', 9)` 뒤에 `, (N'Exterior2Open', 10), (N'Exterior2Key', 11), (N'TPart', 12), (N'Underneon', 13), (N'coatingPaint', 14), (N'boosterPaint', 15)`.
   주석 한 줄 추가 권장: `-- Saver / EquipEmblem / TurboCharger create car-info performance-tab cells 41 / 43 / 46 (CL 0x007FA602); absent = hidden.  2026-11-26.`
   (`install-content-release627.py`는 정규식 `\(N'([^']+)',\s*(\d+)\)`로 이 목록을 읽으므로 그 파일은 수정 불필요.)
2. `WORK\skill-fix627.sql` l.22–39의 `GetContentRelease` 본문을 1과 **글자 그대로 같게**(공백 압축 비교 `squash`) 바꾼다. 다르면 `install-skill-fix627.py`가 `differs from time-change627-content.sql`로 멈춘다.
3. `WORK\install-skill-fix627.py` l.42 `KEYS_WANTED`에 같은 순서로 `"Saver", "EquipEmblem", "TurboCharger"`(B단계면 6개 더) 추가. l.100·l.301이 이 목록과 정확히 같은지 검사한다.
4. `WORK\install-kr-time-change.py`
   - `EXPECTED`에 `("Saver", "true", "")`, `("EquipEmblem", "true", "")`, `("TurboCharger", "true", "")`(B단계면 6개 더) 추가.
   - **함께 고칠 것**: 지금 DB 상태(7키)는 새 `EXPECTED`와 다르고 허용 목록 `([("",)], TIME_ONLY, LEVEL_TABLES_ONLY)`에도 없어서, 그대로 두면 `"The content procedure has its own settings"`로 멈춘다. `LEVEL_TABLES_ONLY` 아래에 `SKILL_KEYS_ONLY = EXPECTED[:7]  # the procedure after install-skill-fix627.py`를 두고 허용 목록에 넣는다:
     `if before not in ([("",)], TIME_ONLY, LEVEL_TABLES_ONLY, SKILL_KEYS_ONLY):`

설치 경로: 서버 정지 상태에서 `python install-content-release627.py --apply`(백업 `verify-20261125\pre-install-content-release\<stamp>\` 자동). 그 뒤 CS 재시작.

## 5. 검증 방법 (verifier)

1. DB: `EXEC GameDefinition.dbo.GetContentRelease N'KR'` 결과가 7행 + 추가 키(값 `true`)인지.
2. 패킷: CS→클라 `PrFirstPacket`의 +28 맵에 `Saver`/`EquipEmblem`/`TurboCharger` 문자열이 실리는지(CS 재시작 뒤).
3. 화면: 캐릭터 12579로 Y 창 성능 탭 → 엠블럼(좌상)·터보차저(우상)·세이버(차 그림 가운데) 3칸이 생기고, 각각 실버 엠블럼 19798·터보차져 A 세트 20750·세이버 18937 아이콘이 들어 있는지(`item-test-loadout.md`). 12669는 빈 칸 3개가 보여야 한다.
4. 칸 41 툴팁(`stSaverTooltip1/2`, `0x007FE902`)과 칸 43 툴팁이 뜨는지.
5. 칸 43·46에 아이템을 끌어 넣고 빼기 → `PqMoveInventoryItem` 셀 43/46, 서버 결과 0, `RC_GetInventoryItem.InventoryCellNo` 행 갱신, 재접속 후 유지.
6. B단계를 넣었다면: 외형 탭 칸 47, 외형2 탭 칸 36·37·38, 컬러 탭 칸 39·40·42 표시.
7. A단계 부작용 관찰(6절): 경매 분류 107·407 목록, HUD 세이버 도움말 버튼, d1 인스턴스 로딩 후 필드 진입·채널 이동 정상, 상점 엠블럼 탭(분류 410).

## 6. 키를 켰을 때 함께 바뀌는 것 (같은 키를 읽는 다른 지점)

설정 맵 조회(`0x004DE596` on `0x01190EF0+4`)만 셌다. `0x005350DC`·`0x0053643A`·`0x00537AA9`·`0x0083A602`·`0x0083E3A1`·`0x008F514D`·`0x008F7573`·`0x00AE13DB`·`0x00AE1718`·`0x00AE1B16`·`0x00D20053`의 `"Saver"`는 **매치 이름 비교**(`0x00447D37`/`0x0053A14B`)라 키와 무관하다(`정적 확인`).

| 키 | 지점 | 켜면 하는 일 | 서버 영향 | 상태 |
| --- | --- | --- | --- | --- |
| `Saver` | `0x007FA602`, `0x007FE902` | 칸 41 생성·툴팁 | 없음(칸 41은 580 원래 칸) | 정적 확인 |
| `Saver` | `0x0082D8FE` l.2449 | HUD에 `button_help_saver_1` 버튼 생성, 레벨(`0x00840A43`) ≥ 15면 활성 상태값이 다름 | 클릭 동작 `미확인`. `0x0083A602`는 매치 목록에 `Saver` 매치가 있을 때만 이 버튼을 갱신 → RA에 Saver 매치가 없으면 동작 없음(`추론`) | 생성 정적 확인 / 동작 추론 |
| `Saver` | `0x009F30BF` | 경매 분류 트리: 분류 1의 하위 개수 6→7(분류 107 추가), 분류 4 마지막에 407 추가 | `PqGetAuctionList`에 종류 125(세이버)·36이 실림(기존 `server-impact-2.md` l.38, `exteriorJewel` 분기 안). AA가 모르는 종류면 빈 목록(`추론`) | 정적 확인(분기) |
| `Saver` | `0x00B44B2D`, `0x00B46289` | 인스턴스(`inst`) 적재 지역 목록에 `d1`(다크시티)을 추가하고, 노드 지역 필터에 `t5`·`d1` 허용 | 클라 자료만 사용(`Data\field\d1`, `fieldinfo\d1.jmd` 존재 확인). 서버 패킷 없음(`추론`). 로딩 시간·메모리 증가 가능 | 분기 정적 확인 / 영향 추론 |
| `EquipEmblem` | `0x007FA602`, `0x007FE902` | 칸 43 생성·툴팁 | 칸 43 장착(종류 127) — native slot48 | 정적 확인 |
| `EquipEmblem` | `0x00C3C99C` l.607 | 상점 창에 분류 410 탭 `wrEmblem` 추가 | 상점 데이터에 엠블럼 상품이 없으면 빈 탭(`추론`). 구매 패킷은 기존 것 | 생성 정적 확인 |
| `TurboCharger` | `0x007FA602`만 | 칸 46 생성 | 칸 46 장착(종류 129) — native slot48 | 정적 확인 |
| B단계 키 | `client-settings.csv` funcs 열: `Underneon` 6곳, `boosterPaint` 10곳, `coatingPaint` 5곳, `Exterior2Open` 2곳(`0x0087339A`: 107 관련 UI), `TPart`·`Exterior2Key` 1곳 | 칸 생성 외 상점·튜닝 UI 변화 | 이 문서에서 개별 지점은 읽지 않음 | 미확인 |

세 키 모두 **클라가 새 요청 패킷을 보내게 만드는 지점은 찾지 못했다**(위 지점 안에서 송신 호출 없음, `정적 확인` — 단 `0x0082D8FE` 버튼의 클릭 처리기는 읽지 않음).

## 7. 남은 불확실성 (영향 큰 순)

1. `Saver` 켬 → `d1` 인스턴스 적재(`0x00B44B2D`)가 언제 실행되는지(부팅 시 1회인지 필드 진입마다인지)와 실패 시 동작 `미확인`. 관찰: 키 설치 후 첫 필드 진입·채널 이동에서 멈춤/크래시가 없는지.
2. `0x0082D8FE` 세이버 도움말 버튼 클릭 시 `PqMatchJoin`(Saver) 송신 여부 `미확인`. 관찰: 버튼 클릭 시 GS/RA 로그의 수신 opcode.
3. 칸 41(세이버) 해제·교체 시 627 클라가 보내는 요청: 590의 `PqSaverRelease`는 627에서 삭제됐다(기존 문서). 627이 일반 `PqMoveInventoryItem`으로 칸 41을 다루는지, 580 `0x0055EC20`의 칸 41 특수 처리와 맞는지 `미확인`. 관찰: 칸 41에서 아이템을 빼는 조작의 패킷과 결과 코드.
4. 칸 생성이 `GeEquipInventory` 생성 시점 1회인지(창을 처음 열 때) `추론`. 키 설치 후 클라를 새로 로그인하지 않으면 반영되지 않을 수 있다.
5. B단계 키의 상점·튜닝 UI 부작용 `미확인`(6절 마지막 행).
