# 31차 결함 해석: 교통(AI) 차량 부재, 경매 마감 시각 (2026-11-26)

표기: `정적 확인` = 덤프 의사코드·DB 정의·파일 바이트를 직접 읽음, `실기 관측` = 31차 이전 실기 산출물(캡처·로그)에서 직접 읽은 값, `추론`, `미확인`. 이 문서를 쓰면서 실기·서버·DB 쓰기는 하지 않았다(DB 는 `q.sh` 읽기만).

**맨 앞 — 기존 해석과 다른 점**
1. 31차 보고서의 "TA 로그 `user car enter` 가 12585 1건뿐, 12579 없음"은 교통 부재의 증거가 아니다. 그 줄은 TA `PqEnterField` 처리기 `0x0046D0D0` 이 **위치가 (0,0,0) 일 때만** 찍는 경고(`"user car enter with pos at 0,0,0 …"`, 문자열 `0x00696E60`, 참조 `0x0046D4DC`)다(`정적 확인`). 12585 의 그 줄(12:37:10)은 클라가 경과 1432.7 s 에 `PqEnterField{field 32896, xyz 0,0,0}` 를 보낸 것과 맞는다(`native-stage31-AB\client-b.ndjson`, `실기 관측`). 12579 는 (205,−505)·(857,491) 로 들어갔으므로 줄이 없는 것이 정상이다.
2. 31차 하니스의 `rx` 목록에 `GopAICarMove` 가 없는 것도 증거가 아니다. `d4.py registry4()` 는 이름 머리가 `Pr/Pc/Mr/Mc/Qr/Qc` 인 클래스만 훅하고, `tx` 훅(`0x53F41D`)은 GS 연결 송신만 잡는다. `Gop*` 는 처음부터 관측 대상이 아니었다(`정적 확인`, `verify-20261125\d4.py` 24–32행, `native-stage10-m1\pkt-scn-built.js`).
3. 경매 마감 시각은 "와이어 시각 변환" 문제가 아니라 **SQL 결과셋 열 의미 오류**다. 날짜 형식은 627 이 정확히 해석한다(아래 2절).

---

## 1. 필드 교통(AI) 차량이 안 보임

### 1.1 결론
580 교통은 **TA 가 서버에서 시뮬레이션해 TCP 로 클라에 직접 보낸다**(GS 를 거치지 않는다). 31차와 같은 TA 바이너리(0.2.0, 14 패치)·같은 데이터로 8차에 교통 차량이 화면에 보였고 6차에는 클라 수신 카운터가 올라갔으므로, 원인은 TA 코드·데이터 회귀가 아니다(`실기 관측` + 해시·로그 대조). 31차에는 클라가 `GopAICarMove` 를 받았는지 자체가 관측되지 않았다 → 원인 `미확인`. 아래 1.6 의 한 번의 관측(클라 수신 카운터)으로 "TA 가 안 보냄 / 보냈는데 안 그림 / 그 자리에 차가 적음" 셋이 갈린다.

### 1.2 구조 (580 = 627, 와이어 변경 없음)

| 방향 | 패킷 | 언제 | 근거 | 상태 |
| --- | --- | --- | --- | --- |
| C→TA | `PqLoginAgent` → `PrLoginAgent{0, gsid, opcode 5개}` | 로그인 직후, 에이전트 목록의 "traffic"(포트 2181) | TA `0x0046C7D0`/`0x0046C940` | 정적 확인. 31차 양 클라 `PrLoginAgent` 5개 수신, 2181 접속(`client-*.ndjson` 경과 15.7/20.6 s) = 실기 관측 |
| C→TA | `PqEnterField`(위치 ID `+20`, 위치 f32×3 `+24/+28/+32`) | 필드 입장마다. GS 와 "traffic"(·"mov")에 같이 보냄(클라 `0x00A92E73`→`0x0053F5B6`) | TA `0x0046D0D0`: 지역 = `HIWORD(+20)`, `0x00452970` 로 지역 확인 후 `UserCar` 생성(`0x00467AD0`)·필드 등록(`0x00460B50`). 응답 없음 | 정적 확인. 31차 `WriteEnterField` 가 입장마다 2회(GS+TA) = 실기 관측 |
| C→TA | `PqLeaveField` | 필드를 떠날 때 | TA `0x0046D590` UserCar 제거 | 정적 확인 |
| C→TA | `GopCarStatus`(위치·자세·속도, 상태 비트 `+108`) | 주행 중 주기적 | TA `0x0046CD30` → `0x004687E0`: 위치 `+36..+44`, 자세 `+48..`, 속도 `+84..`, 시각 `+12` 를 UserCar `+340..+412` 에 복사. 유효 = `(+108&1) && !(+108&0x20) && !(+108&0x40)` → UserCar `+328` | 정적 확인 |
| (TA 내부) | UserCar 갱신 `0x00467F60` | 갱신 스레드 | 마지막 `GopCarStatus` 후 10 s 초과 → `"set invalid user car not updated too long"`, 30 s 초과 → `"disconnect user Car…"`, 한 번도 안 옴(입장 후 30 s) → `"[1] user car cannot receive first udp"` | 정적 확인. 11-26 TA 로그에 셋 다 없음 → 31차 동안 `GopCarStatus` 는 계속 들어왔다(`추론`; 11-24 에는 12585 로 "set invalid" 2줄이 있어 이 경로가 실제로 돈다는 것은 실기 관측) |
| TA 내부 | 교통 갱신 `0x0045D100`(TrafficManager::UpdateThread, `"aicar issue started... interval 4000"`) | 지역마다: 지역 `+68`(= `traffic.xml` 의 `aicar@freq` 합, 기본 100×개수) ≠ 0 일 때 지역의 도로·차선을 전부 돌며 `0x0045C4C0` | 차선마다 `(차 수 +44 + 1) / 밀도 +40` 이 [0,1) 이면 `0x0045C690` 으로 AI 차 1대 생성(`AICar` ctor `0x00452C90`, 차종은 `traffic.xml` aicar 목록에서 가중 선택 `0x00449550/0x00449620/0x00449910`) | 정적 확인(식). 차선 밀도 `+40` 이 구역 `density` 에서 어떻게 정해지는지(`0x0045B5A0` 에서 비례 조정)는 `미확인` |
| TA→C | `GopAICarMove`(opcode `0x1B31045D`; u64 객체 id + TeMoveInfo 객체 + u16 차종) | AI 차 경로 전환마다 새로 만들고, 관심 사용자 전원에 송신 | AICar `[128]`(+0x200), 송신 `0x00457200` → 사용자 연결(`UserCar+420` → `0x00468750`) → `0x00616A00` | 정적 확인(`ta-traffic.md` 0.4) |
| TA→C | `GopDelObject`(u64 + u16 차종) | 관심 집합에서 빠진 사용자에게 | AICar `[129]`(+0x204) | 정적 확인 |
| C→TA | `GopAICollide` | AI 차와 충돌 | TA `0x0046CDB0` → 조건부 `PcCreateTrafficMov` 를 CS 로 전파 | 정적 확인 |
| 클라 수신 | `GopAICarMove` 읽기 CL627 `0x004779D5`, `GopDelObject` 읽기 `0x00477CCC`, 처리기 `0x00657BB4`(현재 스테이지가 GameStage 인지 dynamic_cast 가드 추가) | | | 정적 확인(`network-logic-changes.md`) |

- TA 는 UDP 를 쓰지 않는다. `PqMoveField`(필드 칸 변경)는 TA 에 가지 않는다 — TA 클라 그룹 처리기 7개(`PqLoginAgent`, `PqKeepAlive`, `PqEnterField`, `PqLeaveField`, `GopCarStatus`, `GopAICollide`, `GopOnTrafficMov`)에 없다(`정적 확인`). TA 는 위치를 `GopCarStatus` 로만 따라간다. 따라서 "텔레포트가 구역 진입 통지를 건너뛴다"는 경로는 TA 쪽에 존재하지 않는다. 텔레포트 뒤에도 클라가 `GopCarStatus` 를 보내면 TA 위치는 바로 따라간다(`추론`: 하니스 텔레포트는 클라 메모리 위치 쓰기라 클라가 다음 `GopCarStatus` 에 새 위치를 싣는다고 봄).
- 관심 집합(어떤 사용자에게 어떤 AI 차를 보낼지)을 정하는 거리·구역 식은 `미확인`(`TrafficAgent\unresolved.md` 1, `ta-traffic.md` T-2).
- 지역·좌표(`정적 확인` + 값 대조): 위치 ID = `(floor(y/512)+128)<<8 | (floor(x/512)+128)`, 타일 = `floor(좌표/512)+1000`. 예) 12579 (205,−505) → 0x7F80=32640, (857,491) → 0x8081=32897; 12585 (148,86) → 0x8080=32896. 모두 `HIWORD=0` = `kr`(RegionCode 0). `traffic.xml` kr 구역 2(타일 X 997–1004, Y 998–1005, density 1.0) 안이다.

### 1.3 데이터·DB (현재 `WORK\server\Agent\Traffic\`)

| 항목 | 값 | 상태 |
| --- | --- | --- |
| `GetRegionList`(GameDefinition) | `RC_RegionTable` 전체 25행. 종류 0: kr(0), n1(1), d1(49), r1, f1–f6, b1–b5 | 정적 확인(q.sh) |
| 지역 폴더 | `kr\trafficdata.0m`(sha1 `adf99654…` = 580 = 627 클라), `n1\trafficdata.0m`(`5d6fcde2…` = 590 = 627 클라). d1 없음 → d1 교통 없음(오류 아님) | 정적 확인 |
| `traffic.xml` | 590 판(sha1 `32332cd8…`, 2021-06-12): kr `level=12` 구역 4개(density 1.5/1.0/1.5/1.0) + aicar 20종(1–18, 26, 2032; freq 생략 → 100), n1 `level=13` 구역 1개(minY 49 > maxY 43 → 구역 안 만들어짐) + aicar 165–169. 580 원본(`580server\TA\traffic.xml`, `c894f4c7…`)과 다름 | 정적 확인 |
| `aicarta.xml` | 590 판 169 id(`d014b08d…`) | 정적 확인 |
| 콘텐츠 키·시간대·채널·접속자 수 조건 | TA 코드에 없다(TA 는 DB 를 `GetRegionList` 하나만 부르고, 콘텐츠 키·채널 개념이 없다). 교통은 지역 전체에 하나이고 모든 채널 사용자가 같은 AI 차를 본다 | 정적 확인(부재: `TrafficAgent\overview.md` 8절) / 채널 공유는 `추론` |

### 1.4 네이티브 `rc627ta.dll`(0.2.0, 14 패치)이 하는 일
연결 판별 직렬화 루프 `0x00616B00`, `PcAddNpc` 원소 6바이트(`0x004096B7`, TA 는 PcAddNpc 를 보내지 않으므로 발동 안 함), 수신 루프 재개(`0x00615F40`, mismatch 꼬리 `0x00616582`), DestinationItem 읽기·쓰기 u16(`0x005F6F50`/`0x005F70D0`), 파일 쓰기 int3 제거, SetSystemTime 3곳 무력화, OcParam 판독 범위 가드 2곳. **교통 생성·송신(`0x0045D100`, `0x0045C690`, `0x00457200`)과 `GopAICarMove`/`GopCarStatus` 형식에는 손대지 않는다**(`정적 확인`, `src\ta\hook_table_ta.h`, `rc627_ta.log`). 31차 세션 로그에 `recv: … length mismatch` 줄 0 → TA 가 받은 클라 패킷 중 버려진 것 없음(`실기 관측`).

### 1.5 이력: "원래 안 나왔다"가 아니다

| 회차 | TA | 관측 | 근거 |
| --- | --- | --- | --- |
| 6차(11-25 06:3x) | 0.1.0, 11 패치 | 클라 수신 카운터 `GopAICarMove` a 244 / b 269, `GopDelObject` 63 / 80(약 5분) | `native-stage6-d1\cmd02.py`, `cmd04b.out` = 실기 관측 |
| 8차(11-25 08:3x) | **0.2.0, 14 패치(31차와 같음)** | 화면에 흰 승용차(선릉역 사거리), 파란 트럭 | `shots\s8-field-a.png`(직접 봄), `native-stage8-live.md` R-A9 |
| 31차(11-26 12:1x) | 0.2.0, 14 패치 | 삼성1동 대로 6장·4지점·12585 선릉 지점에서 0대(지점 p4 에 서 있는 파란 트럭 1대) | `shots\s31-grid2.png`(직접 봄), 보고서 A |

`rc627_ta.log` 의 로드 줄이 8차부터 31차까지 전부 `version=0.2.0`, `features: … recv_resume=1`, `ready: 14 patches applied` 로 같고, TA 데이터 파일 날짜는 모두 2021 이다(`정적 확인`). 그러므로 TA 쪽 회귀는 배제된다(`추론`, 강함). 남는 후보(어느 것도 정적으로 갈리지 않음):

- (가) **그 자리·그 시각에 차가 적었다**: 차선 밀도식(`(n+1)/density < 1`)상 density 1.0 구역은 차선당 0대가 될 수 있다(차선 밀도가 구역 density 와 같다면). 31차 두 지점 모두 density 1.0 구역 2. 단 8차 선릉역(같은 구역 2)에서 차가 보였으므로 차선 밀도 = 구역 density 라는 가정은 약하다(`미확인`).
- (나) **TA 가 31차 사용자에게 아무것도 안 보냈다**: 관심 집합 식(`미확인`)이 사용자 상태(UserCar `+328` 유효 비트 = `GopCarStatus +108` 비트 0x20·0x40)에 걸렸을 가능성. 31차에는 럭키 레인 상시 일정이 켜져 있었다(6·8차는 아님). 상태 비트 0x20/0x40 의 의미 `미확인`.
- (다) **받았는데 안 그렸다**: 클라 `0x00657BB4` 가드, GS 0.9→0.26 사이 변경이 클라 스테이지 상태에 준 영향 — 근거 없음(`미확인`).
- 지점 p4 의 "서 있던 파란 트럭"은 AI 차일 수 있다(8차의 파란 트럭과 같은 모양). 그렇다면 (나)가 아니라 (가)/(다) 쪽이다(`추론`, 약함).

### 1.6 검증자 절차 (서버 Frida 없음, 클라 Frida 만)

1. **수신 카운터부터**: 필드 입장 직후 양 클라에 6차 스크립트(`native-stage6-d1\cmd02.py` 의 JS: `0x4779D5` move, `0x477CCC` del, `0x477AA9` collide)를 그대로 건다. 하니스 `rx` 목록에 `GopAICarMove`·`GopDelObject` 를 넣고 싶으면 `registry4()` 의 머리 필터에 `"Go"` 를 추가하면 된다(읽기 함수 `read_va` 는 `kr-registry.json` 에 있음).
2. **텔레포트 없이 8차 조건 재현**: 12585 를 저장 위치(필드 32896, (148,86), 선릉)에서 그대로 입장시키고 키 입력 없이 120 s 대기 → 카운터 읽기 → 카메라 정면 캡처 3장. 럭키 레인 임시 일정은 **끈 상태**로 먼저 한 번, 켠 상태로 한 번.
3. 판정
   - move = 0, del = 0(둘 다 120 s): TA 가 안 보냄 → (나). 같은 조건을 럭키 레인 off 로 반복해 차이가 나면 상태 비트가 원인. 서버 쪽 다음 단계는 `re-analyst` 에게 TA `0x00457200`·`0x0045A9D0`(관심 집합)·`0x00460380`(UserCar 구역 이동) 해석을 맡긴다. 서버 관측 수단: TA `config.xml` 에 `ui` 요소를 넣으면 100 ms 타이머로 AI 차를 그리는 창이 뜬다(`0x00463970`, `[%d]` 차 번호·타일 격자) — 요소 문법은 `추론`(ConfigSystem `0x0044A970` 이 존재 여부만 봄), 작업 사본에서만.
   - move > 0 인데 화면 0대: (다). `GopAICarMove` 읽기 onLeave 에서 객체 `+20..+27`(u64 id), 마지막 u16(차종)을 기록하고 차종이 클라 `aicar.xml` 169 id 안인지, 처리기 `0x00657BB4` 가 끝까지 도는지(`Interceptor.attach` 진입/반환) 본다.
   - move > 0, 선릉에서 보이고 삼성1동에서 안 보임: (가). 시험용으로만 `traffic.xml` kr 구역 density 를 3.0 으로 올려(작업 사본, 원본 `.bak` 보존) 같은 지점에서 다시 본다.
4. **럭키 레인 콤보 시험 절차**: 1–3 에서 차가 보인 지점을 출발점으로 쓴다. 출발점 이동에 텔레포트를 썼다면 이동 뒤 10 s 이상 정지해 `GopCarStatus` 가 새 위치로 돈 다음(카운터 move 증가 확인) 출발한다. 콤보 측정 중에는 텔레포트하지 않는다(텔레포트가 콤보를 지우는지는 `미확인`).

### 1.7 메울 위치
- 지금은 서버 수정안이 없다: 원인이 1.6 의 관측 전에는 정해지지 않는다. TA 코드·데이터·DB 를 바꿀 근거가 없다.
- 하니스(검증자 몫): `Gop*` 수신 관측 추가.
- 이미 아는 무해한 차이(수정 불필요): n1 구역이 `minY > maxY` 라 n1 에는 구역 밀도 대신 기본값이 쓰일 수 있음(`추론`), d1 교통 데이터 없음(627 클라에는 있음 → d1 필드에서는 교통이 원래 없다, `정적 확인`).

### 1.8 남은 불확실성 (영향 큰 순)
1. 관심 집합 식과 UserCar 유효 비트의 영향(`0x00457200`, `0x0045A9D0`) — (나)라면 서버 수정 지점이 여기다.
2. 차선 밀도 `+40` 의 출처(`0x0045B5A0`) — (가)라면 `traffic.xml` density 조정이 답이다.
3. 클라 `GopCarStatus +108` 비트 0x20·0x40 의 의미.

---

## 2. 경매 마감 시각 표시 (표시 2026-12-30 20:45, DB `EndsAt` 2026-11-27 12:45)

### 2.1 결론
AA 는 `GetAuctionList`/`GetAuctionIDX2Auction` 결과의 **열 7 = 등록 시각, 열 8 = 기간(시간)** 을 받아 그대로 클라에 보내고, 627 클라는 `등록 시각 + 기간` 을 마감으로 표시한다. 설치된 SQL 은 열 7 에 `EndsAt`(마감), 열 8 에 `CurEndurance`(내구도 800) 를 넣는다. 그래서 표시 = 2026-11-27 12:45 + 800 h = **2026-12-30 20:45** 로 화면과 분 단위까지 같다. 날짜 형식(SmallDateTime)은 627 이 정확히 해석한다. 수정 위치는 SQL 이다.

### 2.2 레이아웃 (`PrGetAuctionEntry`, AA 쓰기 `0x00417E80`)

| 필드 | 타입·폭 | 조건 | 580 AA 가 넣는 값 | 627 해석 | 31차 실측(클라 객체, 12579 경과 1893.8 s) | 근거 | 상태 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| +20 | u32 | - | 요청 캐릭터 | 같음 | 0x3123 = 12579 | AA `0x00417E80` | 정적 확인 / 실기 관측 |
| +24 | u32 | - | AuctionIDX | 같음 | 0x44 = 68 | 같음 | 정적 확인 / 실기 관측 |
| +28 | wstr | - | 판매자 이름(열 2) | 같음 | (포인터) | 같음 | 정적 확인 |
| +32 | u32 | - | ItemID(열 3) | 같음 | 0x2153 = 8531 | 같음 | 정적 확인 / 실기 관측 |
| +36 | SmallDateTime = u16 일수(1900-01-01=0) + u16 4초 단위 | - | **열 6(IDX2Auction)/열 7(List) = 등록 시각** | 등록 시각 | 0x2CD3_B50F → 일수 46351, 11475×4 s → **2026-11-27 12:45:00 (= EndsAt)** | AA `0x0041A3E0`(두 u16 순서), 계약 `AuctionAgent\db\contracts.md` 32·104행 | 정적 확인(형식) / 실기 관측(값) |
| +40 | u32 | - | **열 7(IDX2Auction)/열 8(List) smallint = 기간(시간)**, int 로 확장 | 기간(시간) | 0x320 = **800 (= 에스크로 CurEndurance)** | 같음 | 정적 확인 / 실기 관측 |
| +44 | u32 | - | 가격(열 5) | 같음 | 0x1B58 = 7000 | 같음 | 정적 확인 / 실기 관측 |
| +48 | u8 | - | 상세 있음 | 같음 | 1 | 같음 | 정적 확인 / 실기 관측 |
| +50, +52 | u16, u16 | +48 = 1 | `GetAuctionItemList` 열 3(Cur)·열 2(Max) | 같음 | 800, 800 | 같음 | 정적 확인 / 실기 관측 |
| +56, +60, +64 | u32×3 | +48 = 1 | 옵션 1–3 | 같음 | | 같음 | 정적 확인 |

- 627 클라가 마감 = `+36 + (+40) 시간` 으로 계산한다는 것은 클라 판독·표시 함수를 읽지 않았으므로 `추론`이다. 근거는 산술 일치(2026-11-27 12:45 + 800 h = 2026-12-30 20:45, 분까지 일치)와 AA 만료식(`0x00415E90`: 열7 + 열8×1h ≤ 현재 → 만료, `정적 확인`)이 같은 의미라는 점이다.
- 목록 패킷 `PrGetAuctionList` 원소도 같은 캐시 항목(`AuctionEntry` +32 등록 시각, +36 기간)에서 만들어지므로 같은 오류를 갖는다(`추론`; 원소 쓰기 함수는 읽지 않음). 31차 판매 탭의 "26-1…:45"도 같은 원인으로 본다(`추론`).

### 2.3 DB 계약과 현재 SQL

| 프로시저 | 인자 | 결과 열(서버가 읽는 순서) | 현재 설치본(`auction-escrow627.sql`, GameDB00) | 판정 |
| --- | --- | --- | --- | --- |
| `GetAuctionList` | `@FirstAuctionIDX int, @RowCount int` | 1 int AuctionIDX, 2 int SellCharacterID, 3 nvarchar 이름, 4 int ItemID, 5 tinyint 수량, 6 int 가격, **7 datetime/smalldatetime 등록 시각**, **8 smallint 기간(시간)** — 전부 읽음, 날짜 NULL·범위 밖이면 AA int 3 | 7 = `A.EndsAt`, 8 = `E.CurEndurance` | **틀림** |
| `GetAuctionIDX2Auction` | `@AuctionIDX int` | 위 2–8 (7열) | 6 = `A.EndsAt`, 7 = `E.CurEndurance` | **틀림** |
| `GetAuctionItemList` | `@AuctionIDX int` | bigint(버림), smallint Max, smallint Cur, int×3 | 맞음 | 정상 |
| `SetAuctionItem` | `… @Duration int …` | (출력) | `@Duration` 을 `EndsAt = DATEADD(hour,@Duration,GETDATE())` 계산에만 쓰고 저장하지 않음 | 기간을 다시 낼 수 없다 |

근거: 계약 `analysis-v2\10-server580\AuctionAgent\db\contracts.md` 97·104행(`정적 확인`), 설치본 `OBJECT_DEFINITION` 직접 조회(`정적 확인`). `RC627_Auction` 열: AuctionIDX, SellerID, SellerName, ItemID, ItemAmount, SellPrice, RegistrationTax, EndsAt, State, BuyerID, SellerMailIDX, ClosedAt — 기간·등록 시각 열이 없다(`정적 확인`). 현재 판매 중 행은 68 하나(EndsAt 2026-11-27 12:45, CurEndurance 800, 24 h 등록).

**부작용(같은 원인)**: AA 는 캐시 항목의 만료를 `열7 + 열8 시간`으로 판정한다(`0x00415E90`, 60 s 주기, `정적 확인`). 지금은 `EndsAt + 내구도 시간`이라 내구도 있는 아이템은 마감 뒤에도 최대 수십 일 동안 만료 반환(`CancelAuctionItem @Expired=1`)이 안 된다. 그동안 목록에는 AA 캐시로 남고(구매는 SQL 의 `EndsAt>GETDATE()` 로 실패), 판매자에게 아이템이 돌아가지 않는다(`추론`). 내구도 0 인 아이템(소모품)은 우연히 맞게 보인다.

### 2.4 메울 위치 (SQL, `sql-impl`) — 권장안 B

1. 스키마: `ALTER TABLE dbo.RC627_Auction ADD DurationHours smallint NOT NULL CONSTRAINT DF_RC627_Auction_DurationHours DEFAULT(24);` 기존 행은 24 로 채워진다(행 68 은 실제로 24 h 등록이라 맞다. 66·67 은 State 2 라 무관).
2. `SetAuctionItem`: `INSERT dbo.RC627_Auction(…, EndsAt, DurationHours) VALUES(…, @End, CONVERT(smallint,@Duration))`. 그 밖은 그대로(@Duration 은 이미 12/24/48 로 검사됨).
3. `GetAuctionList`: 열 7 = `DATEADD(hour, -A.DurationHours, A.EndsAt)`(smalldatetime 유지), 열 8 = `A.DurationHours`. `CROSS APPLY … CurEndurance` 는 이제 쓰지 않으므로 지우되, **에스크로 행이 없는 경매를 빼는 효과**(현재 CROSS APPLY 가 하는 일)는 `EXISTS(SELECT 1 FROM dbo.RC627_AuctionEscrow WHERE AuctionIDX=A.AuctionIDX)` 로 유지한다(`GetAuctionItemList` 0행이면 AA 가 항목 전체를 실패시키므로).
4. `GetAuctionIDX2Auction`: 같은 두 열(6·7번째).
5. 같은 파일(`auction-escrow627.sql`)과 설치 스크립트(`install-recovery-auction627.py`, 104행이 `GetAuctionList` 를 1행 조회)를 함께 고친다. 설치는 서버가 꺼져 있을 때.

대안 A(스키마 무변경, 권장하지 않음): 열 7 = `EndsAt`, 열 8 = `CONVERT(smallint,0)`. 표시·만료는 맞아지지만 클라가 등록 시각이나 기간(12/24/48)을 따로 보여 주거나 검사한다면 틀린다(`미확인`).

선택(같은 작업 묶음에서 판단): `GetFirstAuctionIDX`·`GetAuctionList` 의 `EndsAt>GETDATE()` 조건 때문에 AA 가 내려가 있는 동안 마감된 경매는 재기동 후 캐시에 실리지 않아 영영 만료 반환되지 않는다(만료 반환을 거는 것은 AA 뿐, `CancelAuctionItem` 은 `@Expired=1 AND EndsAt<=GETDATE()` 를 이미 허용). 두 프로시저에서 이 조건을 빼면 AA 의 60 s 주기가 반환한다(`추론`; 그 사이 최대 60 s 목록에 보일 수 있음, AA 목록 구성 `0x00413D70` 이 시간으로 거르는지는 `미확인`).

어댑터·네이티브 DLL(AA/GS) 수정은 필요 없다. 와이어 형식은 580 = 627.

### 2.5 검증 방법
1. 설치 후 `EXEC dbo.GetAuctionList 0,0`(GameDB00): 행 68 의 열 7 = 2026-11-26 12:45, 열 8 = 24.
2. AA 재기동 → 12585 오픈마켓 구매 탭 → 성능/엔진 검색: 마감 열 = "2026-11-27 12:45"(DB `EndsAt` 과 같음). 클라 Frida 로 `PrGetAuctionEntry` 객체 `+36` = (일수 46350, 4초 단위 11475), `+40` = 24.
3. 새 등록(12 h·48 h 각 1건): 표시 마감 = 등록 시각 + 12/48 h, DB `DurationHours` 12/48.
4. 만료: 12 h 등록 건을 `EndsAt` 을 현재−1분으로 당겨(시험 행만, 백업 후) 두고 60–120 s 안에 AA 가 `CancelAuctionItem @Expired=1` 을 불러 State 가 바뀌고 판매자에게 반환되는지(우편 또는 인벤토리 — 현재 SQL 동작대로).

### 2.6 다른 날짜 표시 간단 점검
- **형식**: 31차 실측으로 SmallDateTime(u16 일수 + u16 4초 단위)을 627 이 정확히 해석함을 확인했다(+36 이 EndsAt 과 분까지 일치). 같은 `the::SmallDateTime` 직렬화를 쓰는 다른 날짜(우편·선물·길드·기간제·VIP)에 "형식" 문제는 없다고 본다(`추론`: 그 패킷들의 쓰기 함수가 같은 `0x0041A3E0` 계열인지는 개별 확인 안 함).
- **의미(열 대조)**: 남는 위험은 이번과 같은 "SQL 열 의미 오류"뿐이다.
  - 우편 수신일: `GetMailList` 열 6 = `ReceiveDate`, GS 계약상 열 6 은 3일 경과(자동 반송) 판정에 쓰는 받은 날짜(`contracts-part2.md` 164) → 의미 일치(`정적 확인`).
  - 아이템 기간제 만료(`ExpireDate`), VIP 만료, 길드 날짜, 렌트카 만료(`GetRentCarList`/`SetRentCarExpireDate`): 이번에 계약과 열을 대조하지 않았다(`미확인`). 이 중 "등록 시각 + 기간"을 서버·클라가 더하는 형태가 있는지가 확인 포인트다. 화면에서 볼 곳: 인벤토리 기간제 아이템 툴팁의 만료일 ↔ `RC_GetInventoryItem.ExpireDate`, 캐시샵 VIP 탭의 만료 ↔ 해당 DB 행.

### 2.7 남은 불확실성 (영향 큰 순)
1. 627 클라가 `+36`/`+40` 을 그 밖에 어디에 쓰는지(판매 탭의 등록 시각 표시, 기간 표시) — 권장안 B 는 이 경우에도 맞다.
2. `PrGetAuctionList` 원소 레이아웃이 같은 두 필드를 싣는지(AA `0x00413D70` 이하 미독).
3. 만료 반환 경로(선택 항목)의 실제 동작.

## 파일
- 이 문서: `WORK\specs-20261125\round31-defects.md`
- 근거: `WORK\verify-20261125\native-stage31-live.md`, `WORK\native-stage31-AB\client-{a,b}.ndjson`, `WORK\server\Agent\Traffic\log\{main_0001,rc627_ta}.log`, `WORK\server\Agent\Traffic\traffic.xml`, `WORK\auction-escrow627.sql`, `WORK\native-stage6-d1\cmd02.py`·`cmd04b.out`, `WORK\verify-20261125\shots\s8-field-a.png`·`s31-grid2.png`, `analysis-v2\10-server580\TrafficAgent\overview.md`, `analysis-v2\10-server580\common\data-files\ta-traffic.md`, `analysis-v2\10-server580\AuctionAgent\db\contracts.md`, TA 덤프 `580server2\evidence\TrafficAgent\pseudocode.ndjson.gz`(`0x0046D0D0`, `0x00467F60`, `0x004687E0`, `0x0045D100`, `0x0045C4C0`, `0x0045C690`, `0x00457200`, `0x0044B560`)
