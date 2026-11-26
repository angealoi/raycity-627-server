# native627 27차 실기 검증 (2026-11-26): GS 0.24.0-round21 (DEF201F2...D082), MA 0.5.0-round21 (C9C662CE...B995), round25 SQL

시작: 서버·클라 프로세스 없음. python 3108/21800, sqlservr 는 내가 띄운 것이 아니므로 건드리지 않음. 서버는 `native627\dist\launcher\rc627server.exe`(출력 `native-stage27-live-1\launcher1.out`, 2회 기동 `launcher2.out`). 하니스는 s26 사본 `s27*.sh/py`(재설치 가드 lib, s18 디스패처, 실제 마우스 `mc/mca/mcb`). 캡처 `shots\s27-*.png`(직접 열어 본 것만 근거). UI = 실제 마우스·키, 주입 = 하니스 송신. 위치 이동에만 텔레포트(`hop`) 사용.

## 판정 요약
- A 통과, B 부분(차고 진입·차 4대 선택·성능 탭 9칸 통과, 앉은 자세는 불명), C 통과(트렁크 창은 거래 창 안의 칸으로만 확인, 차고 5키 트렁크 창은 안 열림), D 실패(캐시 잔액 0 표시, 구매 송신 0), E 통과(성공 문구 3종·실패 문구·포인트 표시), F 통과(UI 입력·전송·2클라 수신), G 부분 통과(트렁크 3·연료 100·차고 진입 통과, 이펙트 옵션 기본값은 꺼짐), H 대부분 미검증(시간).

## 항목표
| 검증 항목 | UI | 주입 | 결과·근거 |
|---|---|---|---|
| A1 GS 로드 | - | - | 통과: `rc627_gs.log` 09:16:44 `loaded: version=0.24.0-round21`, `ready: 190 patches applied`, `skill_result_remap=1: PrImproveSkill writer 0x435400 detoured`. DLL SHA256 일치(`def201f2...d082`, `c9c662ce...b995`). 2차 기동(09:38)도 같은 값 |
| A2 MA 로드 | - | - | 통과: `rc627_ma.log` 09:16:44 `loaded: version=0.5.0-round21`, `ready: 15 patches applied`, `skill_result: ... writer 0x422320 detoured` |
| B1 12579 "내 차고" 진입 | 통과: 마을 (175,115) 표지 Enter 1회(25차 ForcedLogOut 1836 재현 안 됨). `PqChangeStage`→`PcChangeStage`, `PqGetCarList`/`PrGetCarList`, 차 13대 `PqGetCarInfo`/`PrGetCarInfo`. user_0001.log 의 마지막 ForcedLogOut 은 25차(065323) 그대로, 새 줄 0 | 텔레포트로 표지까지만 | `s27-a-garage-in.png`(Enter 직후 `native-stage27-A1/client-a.ndjson` 96.1 s) |
| B2 차 36407/36409/36410/36416 표시·선택 | 통과(이름 vfycar8/vfyacq/cashcar1/cashcar2): 각각 더블클릭 → `PqSelectCar`/`PrSelectCar`, "선택한 차량에 탑승" 팝업. 차 목록에 "1900-01-01 00:00:00" 구입일 표시(25차와 같은 관찰, 결함 후보 아님 미확인) | - | `s27-b-select-cashcar1.png`, `...-cashcar2/vfycar8/vfyacq.png` |
| B3 차량 정보 성능 탭 9칸 | 통과: 엠블럼·엔진·스티어·터보차저·브레이크·타이어·트랜스미션·부스터·세이버 9칸(12579 차 36409 선택 상태) | - | `s27-b-carinfo-perf.png`. 부품 아이콘이 비어 있는 칸은 장착 부품이 없어서(DB 미대조) |
| B4 운전자 앉은 자세 | **미검증/불명**: 마을 필드 근접 캡처(`s27-b-driver-zoom.png`)·차고 캡처(`s27-b-garage-car-zoom.png`)·592 차고(`s27-b-driver-zoom2.png`)를 확대해 봤으나 오픈카 안 운전자 형체가 어두워 자세를 판정할 수 없음 | - | 캡처 |
| C1 이관 캐릭터 연결 | 592 `malik199915`(계정 757, 차 105대, 레벨 45): `D16_A` 환경변수로 하니스 로그인(25차와 같은 방법). 차고 진입 통과: 차 목록 15쪽(`PqGetCarInfo` 117 건), 20 ms 뒤 로그아웃 없음 | - | `s27-c-a-garage-in2.png`. 첫 Enter 는 마을 지점이 아니라 표지 밖이라 무반응, (67,180) 근처에서 표지 표시 후 Enter. 마을 코드 0x10028080(4098 도곡동) |
| C2 트렁크 창 | 부분: 차고에서 `5` 키·차량 선택 후 `5` 키로는 창이 열리지 않음(송수신 0, `s27-c-a-trunk3/4.png`). 딜러 거래 창에서는 왼쪽 트렁크 3칸+잠긴 6칸이 열림(DB: 592 차 11905 트렁크 InventoryType 2, IDX 43992 행 있음, 이관 차 트렁크 지연 생성 확인) | - | `s27-c3-a-deal-shop.png`. "5번을 누르면 트렁크를 열고 닫을 수 있습니다" 문구는 있으나 5키 동작은 안 봄(키 매핑 미확인, 결함 판정 아님) |
| C3 물류 상점 옵션·딜러 대화 | 통과: 전체지도 옵션 "물류 상점 이펙트 지도에 표시"가 꺼진 상태에서 Enter 시도는 대화 없음(25차와 같음), 체크 후 딜러 16548(클릭 PC방) 앞에서 Enter → `PqTalkDealClient`/`PrTalkDealClient`/`PqGetDealQuest`/`PrGetDealQuest`, 두 번째 Enter(거래하기) → `PqGetDealItem`/`PrGetDealItem` | - | `s27-c-a-mapopt.png`, `...-checked.png`, `s27-c2-a-dealer-enter.png`, `s27-c2-a-deal-shop.png` |
| C4 물류 구입 | 통과(계약 후): 계약 없는 592 는 상품 3개 모두 자물쇠("계약 없음", `s27-c2-a-deal-shop.png`). 시험을 위해 DB 에 `RC627_DealClient` 592 4건(16548, 6353, 10493, 10915) + `RC627_DealInventory` 3502/3503/3504 3행을 넣은 뒤 재로그인하니 잠금 해제. 초코핸드폰 1개 구입 → `PqDealBuyItem`→`PcUpdateInventory`,`PcUpdateMoney`,`PrDealBuyItem{0,3502,19,138}`. DB 트렁크 43993 칸 0 에 3502 행, 소지금 100,000,000→99,999,862 | - | `s27-c3-a-buy1.png`, 세션 C3 j02. 참고: 계약 없는 딜러·상품은 UI 가 잠금 처리(21차 "계약 없는 구입도 받아들임"은 주입 경로) |
| C5 물류 판매 | 통과: 트렁크 칸의 아이콘 클릭 후 판매 → `PqDealSellItem`→`PcUpdateInventory`,`PcUpdateMoney`,`PcUpdateExp`,`PcUpdateCarExp`,`PrDealSellItem{0,3502,138,138}`. DB 트렁크 행 0, 소지금 100,000,000 | - | `s27-c3-a-sell.png`, 세션 C3 j03 |
| D1 캐시 상점 VIP 탭 | 화면: VIP 탭에 상품 2개 표시(`s27-d-b-vip.png`). 12585(계정 42577, DB `RAY_CashBalance` 100,000) | - | 캡처 |
| D2 캐시 구입 | **실패**: 상점 화면 하단 캐시 칸이 0 으로 표시(`s27-d-b-shop-after-inject.png`). VIP 두 상품·잡화 상품 구입 시도(구입 버튼 → 확인) 모두 클라 송신 0(`PqBuyStock` 없음, 이벤트 창 비어 있음), 서버 호출 없음. DB·`RAY_CashLog` 불변 | 주입 `PqGetCashBalance` 1회 → `PrGetCashBalance` 100,500(DB 100,000→100,500, 일일 지급 `LastDailyKey` 20261126). 그래도 상점 재진입 후 화면 캐시 0 | 재현: 12585 로그인 → 하단 "캐쉬샵" → 예 → 게임 샵 VIP/잡화 탭 구입. 기대: 캐시 100,000 표시·구입 송신. 실제: 0 표시·구입 무반응. 추정(미확인): 이번 세션에서 PrGetCashBalance 가 클라 요청 없이 자동으로 오지 않고(상점 진입 때 `PqGetCashBalance` 송신 0), 주입으로 받은 잔액도 상점 화면에 반영되지 않음. 4차(`native-stage4-d1`)에는 PrGetCashBalance 가 표시에 쓰였으므로 클라 표시 경로·`hasCashShop` 설정 키(GetContentRelease(82) 19키에 없음; 클라 `0x5A02B9` 는 이 키로 `PqGetCashBalance` 송신 여부를 정함) 확인 필요 |
| D3 구매한 VIP 카드 사용 | **미검증**(구매 못 함). 참고: 12585 물품창에서 칸 (765,372) 아이템을 더블클릭하자 `PqUseCharmItem` → `PcUpdateSkillUsing`×2, `PcRemoveInvenItem`(이 아이템이 어떤 부적인지 미확인, VIP 카드가 아님) | - | 세션 A2 j12 |
| E1 길드 스킬 강화 성공 문구 | 통과: 12579 길드 2, 메신저→길드→길드버프→평속의 축복 "강화" → 지속시간 "+" → 확인 "예". 팝업 제목 "스킬 강화 성공" 문구 "스킬을 강화했습니다."(25차의 "스킬 배우기 실패/획득한 스킬입니다" 사라짐). `PrImproveSkill` words[0]=0x70002 (+14h 레벨 2, +16h = 7). MA 로그 `skill_result: PrImproveSkill result 6 -> 7 ... level 2 (converted #2)`. 줄이 "2레벨 15분→3레벨 20분"으로 갱신, NP 995,140→994,140→993,140(길드 2 CurrentGP 993,140) | - | `s27-e-improve-after-b.png`, 세션 A1 j16(이벤트), j27 |
| E2 차량 스킬 강화 성공 문구·강화 포인트 | 통과: 스킬창(K)→차량 탭→평속의 축복(501) 더블클릭이 아니라 아이콘 클릭 → "스킬 강화" 창 → 소모NP "+" → 예. 팝업 "스킬 강화 성공 / 스킬을 강화했습니다." `PqImproveSkill`→`PcUpdateSkillPoint`,`PcUpdateCarSkill`,`PrImproveSkill`(0x9070002: 결과 7). 강화 포인트 표시 3→2(DB `RC_CharacterState.ImprovePoint` 3→2, `GetSkillImprove`(12579,501,0) 레벨 2), 두 번째 강화 2→0(레벨 3, 단계 2의 비용 2) 도 DB 0 과 화면 0 일치. GS 로그 `skillresult: ... result 6 -> 7 ... value 2 (converted #1)`, `value 0 (#2)` | - | `s27-e-carimp-after-a.png`(포인트 2, 성공 팝업), `s27-e-carimp-fail-b.png`(포인트 0), DB `RC627_SkillPointSpend` 2행 |
| E3 실패 경로 문구 | 통과(클라 로컬): 포인트 0 에서 다시 "+" → 팝업 "스킬 강화 실패 / 스킬강화 포인트가 부족합니다." 이때 클라 송신 0(서버 경로 아님). **서버가 실패(7 -> 8, 9 -> 10) 코드를 보내는 경로의 문구는 미검증**(UI 로 만들 수 없음) | - | `s27-e-carimp-fail-b.png`, 세션 A1 j24~j25 |
| F 확성기 | 통과: 12585 물품창에서 확성기 11154 더블클릭 → 입력창 → "megatest" 입력·전송 → `PqConfirmUseItemMic`/`PrConfirmUseItemMic`/`PcChatMsg`/`PrChatMsg`/`PcUseItemMic`/`PcRemoveInvenItem`. 수신 쪽(12579 아닌 592 세션 A)에 `PcChatMsg` 1건, 화면에 "한글레이서: megatest" 표시. 12585 DB 11154 2→1 | - | `s27-f-a-mega-recv.png`, `s27-f-b-mega-dbl.png`, 세션 A2 j05. (Alt+H 는 안 해 봄) |
| G1 새 캐릭터 | 통과(부분): 계정 `s27newacct`(AccountID 42597)를 런처 `--account add` 로 만들고 `PqNewCharacter` 를 `newchar.py` 변형(트렁크 3·연료 100·페인트 3610; 하니스가 보낸 값)으로 보냄 → 12756 `S27Newbie`. DB: 차 36502 `CarInventorySize` 3, `FuelQuantity` 100, 트렁크(종류 2) 행 43995 존재. 필드 진입, 마을 이동, 차고 진입 정상(Enter 후 차 목록 1/1, 성능 탭 연료 40%·엔진만 장착) | 캐릭터 생성은 주입(UI 생성 화면은 안 거침) | `s27-g-a-garage-in.png`, `s27-g-a-carinfo.png`. 25차 보고서와 같이 실제 UI 생성은 값이 3/100 으로 나오는 것을 12585 에서 확인한 바 있음. 이번에는 하니스 값이 이미 3/100 이라 서버 방어(0→3)는 시험 못 함 |
| G2 "물류 상점 이펙트" 기본값 | **기본값 꺼짐**: 새 캐릭터 설정 파일 `12756_settings.xml`(로그인 40초 뒤 생성)에 `ShowDealClientSplineEffect=0`, `FullMapShowAllDealClient=0`. 같은 시점 새 캐릭터 592 등 기존 파일도 0. 즉 "새 캐릭터가 옵션을 켠 채 시작"하지 않으므로 딜러 대화는 옵션을 켜야 함(클라 기본값, 서버가 정할 수 없는 클라 로컬 설정) | - | `s27\12756_settings.xml.after-login` |
| H 펜치·강화 상자·NPC 상점·우편·옵션 굴림·HUD 세이버 도움말·경매 107/407·직위 없는 길드원·레이서 207 | **미검증**: 시간 부족(서버 재기동 3회·하니스 세션 8회). 이번 회차에서 한 것은 A~G | - | - |
| 회귀 로그인→캐릭터 선택→필드 | 통과: 12579, 592, 12585, 12756 로그인·필드 진입 모두 정상 | - | 세션별 `client-a.ndjson` `PrEnterField` |

## 새 결함·이상
1. **D2 (높음) 캐시 상점에서 캐시 잔액 0 표시, 구입 무반응.** 위 표 참조. 재현 절차·추정 원인 기재. 서버 DB 는 100,000(→100,500).
2. **B4 앉은 자세는 이번 캡처로 판정 불가**(미검증, 결함 아님).
3. (관찰, 결함 후보 아님) 차 목록 구입일이 모두 "1900-01-01 00:00:00".
4. (관찰) 차고에서 `5` 키로 트렁크 창이 열리지 않음(592·12579, 클라 문구는 "5번을 누르면 트렁크를 열고 닫을 수 있습니다"). 클라 키 처리 조건 미확인.
5. (관찰) 길드 스킬 DB 변경 때와 같은 방식으로 12579 에 길드 강화 행이 늘었다(아래).

## DB 에 남긴 것 (서버 가동 중 쓴 것은 UI 로 한 변경, 되돌리지 않음)
- 12579: `GlobalAccount.RC627_GuildSkillImprove` 에 (2,801,4,2), (2,801,0,2) 행 추가(기존 (2,801,2,2),(2,821,3,2) 유지), 길드 2 NP 995,140→993,140; 차량 스킬 `GetSkillImprove` (12579,501,0,레벨 3) 추가, `RC_CharacterState.ImprovePoint` 3→0, `RC627_SkillPointSpend` 2행. `StartPos` 를 외곽 필드(4097, 32640, 204.93,-505.49,20.36)로 UPDATE(25·26차 값, 마을에 저장되지 않음).
- 12585: 확성기 11154 2→1, 물품창에서 부적 1개 소모(어느 것인지 미확인), `RAY_CashBalance` 계정 42577 잔액 100,000→100,500(`LastDailyKey` 20261126). 12585 StartPos 는 마을 저장이 아닌 값 그대로.
- 592 `malik199915`: 시험 데이터 준비로 레벨 50·소지금 100,000,000·RP 100000/200000, `RC627_DealClient` 4행(16548, 6353, 10493, 10915), `RC627_DealInventory` 3행(3502,3503,3504). 백업 `s27-prep1-backup-20261126-093824.json`. 구입·판매는 상쇄(소지금 100,000,000 복원). 트렁크 43993 행은 판매로 삭제. `StartPos` 는 원래 값(4098, 268599424, 69.7,175.2)에서 시험 중 마을에 저장돼 외곽 필드(32891, -2169.89, 72.21, 20.0)로 되돌렸다(원래 값은 `s27\db-writes.txt`).
- 신규 계정 `s27newacct`(AccountID 42597, 비밀번호는 `verify-20261125\s27\cred-s27newacct\local-login-password.txt`), 캐릭터 12756 `S27Newbie`, 차 36502(CarID 803), 차고 100004576, 설정 파일 `Documents\Raycity\12756_settings.xml`(생성). 
- 클라 설정 파일: `Documents\Raycity\592_settings.xml` 의 `ShowDealClientSplineEffect` 를 1 로 바꿨다가 0 으로 복원(`s27\592_settings.xml.after-s27` 가 복원 전 사본). 12579·12585 설정은 안 건드림.
- 프로시저·정의·스키마·EXE·DLL·`rc627.ini`·`event.xml` 변경 없음(`cmp` 동일 확인).

## 정리 상태
- `rc627server.exe --stop` 으로 서버 7종·SQL 중계 종료, Raycity 클라 프로세스 없음. 남은 프로세스: python 3108·21800, sqlservr(내가 띄운 것이 아님, 그대로). GS `.dmp` 15 그대로(`0xC0000409` 종료 이번 회차 없음), GS 로그 `DbSp...Error`·`invmove: refused` 0건(`s27gs.sh`).
- 새 파일: `s27*.sh/py`, `s27two.py`, `s27prep1.py`, `s27newchar.py`, `crop.py`, `s27\*`, `native-stage27-*`, `shots\s27-*.png`.
