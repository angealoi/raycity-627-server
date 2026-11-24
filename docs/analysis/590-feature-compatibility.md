# 590 README 기능과 한국판 627 호환성

590 README의 기능 목록과 후반 옵션을 48개 항목으로 정리하고 배포 파일, 서버 직렬화와 처리기, 627 클라이언트의 소비 코드, 백업 `.bak`의 SQL 정의를 대조했다. 이번 조사에서 `re_tools`로 선택한 함수 68개가 모두 디컴파일됐고 기능 관련 SQL 정의 23개를 읽었다. GameServer와 MessengerAgent는 580과 바이트가 같으므로, 이 패키지에서 확인한 두 모듈의 처리기는 580에서 재사용할 수 있다. 분석은 제공된 파일에서 정적으로 진행했다. [590 README](../590/README.md) · [기존 590 비교](590-reference.md) · [행별 판정 CSV](static-audit/590-reference/readme-feature-matrix.csv)

## README 기능별 판정

표의 **파일 재사용**은 확인한 파일의 해시가 일치한다는 뜻이다. **경로 재사용**은 기존 코드에서 호출·처리 경로를 확인한 범위까지 적용된다. **추가 구현**은 그 경로에 연결할 627 필드·데이터·동작이 확인된 항목이다. **미확정**은 README의 이름을 실제 구현과 연결할 근거가 부족한 항목이다.

| README 행 | 기능 | 627 판정 | 근거와 남은 작업 |
|---|---|---|---|
| 51 | Legend System | 경로 재사용 | `PcCharacterLegendPoint` 공통 본문 `u32,u16`. GS `0x0053A2A0`, KR `0x0059A0BF`. 590 `GetLegendCarLevelTable`은 `RC_CarLevelTable`을 읽고 첫 결과를 상수 0으로 반환한다. 627 레벨·보상 데이터는 별도 확인이 필요하다. |
| 53 | New Town / Dark City 교통 | 파일 재사용 | 590 TrafficAgent의 `kr`, `n1` 서버 `trafficdata.0m`은 추출한 한국판 파일과 바이트가 같다. `d1`은 한국판에 있고 590 서버 교통 폴더에는 없다. TrafficAgent 설정 로더 `0x0044A970`·`0x0044B560`과 590 `traffic.xml`의 지역을 대조했다. Dark City라는 이름의 정확한 지역 매핑은 미확정이다. |
| 55, 75 | 사하터널·잠실 포털 | 추가 구현 | 627의 `t5`에 `d1`행 출구 3개가 있고 `data09`의 `wrTown5`가 사하터널 마을이다. `kr` 포털에는 도곡 `t2` 표기 4개가 있다. 590 GS의 `portal.xml`, `portals.xml`은 표준 XML 파서가 6행에서 중단했다. `zoneagitportals.xml`의 20개는 별도 구역 포털이다. 627 좌표·출구와 580 필드 이동 라우팅을 연결하고 잠실 출발점은 추가 식별해야 한다. |
| 57 | LuckySpot | 경로 재사용 | 590 `GetLuckySpotList`가 `LuckySpotList`를 읽는다. GS `0x006F1C00`에서 읽고 `0x00666930`에서 `PcAddLuckySpot`을 구성한다. 양쪽 본문에서 개수와 마지막 1바이트까지 수동 검증했다. |
| 57 | Lucky Rain | 경로 재사용 | 공통 `PcUpdateLuckyRainEvent` 본문은 `u8`. GS 일정 전송 `0x004F2EC0`과 KR UI 콜백 `0x00572B10`을 연결했다. 개최 일정과 데이터는 대상 환경에 맞춰야 한다. |
| 59 | Facebook | 경로 재사용 | 공통 게시 목록 등록·삭제·갱신 패킷, MA 처리기 `0x00486130`·`0x00486190`, KR 콜백 `0x0050641A` 및 DB 래퍼가 있다. 590 백업에서 관련 SQL 본문을 확보하지 못했고 외부 게시 서비스의 동작도 미확정이다. |
| 61 | Take A Rest | 클라이언트 옵션 | 627 `InformYouNeedToTakeARest=true`와 소비자 `0x0059CF36`를 확인했다. 서버 측 정책과 연동 여부는 미확정이다. |
| 61, 248 | Korean Grade / Login & LoadingStage GameGrade | 클라이언트 옵션 | 두 클라이언트의 시작값이 `grade=true`. 627의 등급 표기 경로 `0x00B9D5F3`과 로고 에셋을 확인했다. |
| 63, 230 | Beginner Help | 클라이언트 옵션 | `helpBeginnerSystem`은 양쪽 `true`이고 `Data/ui/manual.jmd`가 일치한다. 두 자료로 서버 의존성을 확정할 수 없다. |
| 65 | File recovery / FileInfo.0m | 파일 재사용 | `FileInfo.0m`이 일치한다. 복구 서버 파일 제공과 경로는 별도다. |
| 65 | Logo Stage Intro | 파일 재사용 | `Data/ui/gamelogostage.jmd`가 일치한다. README의 인트로 동영상 재생 전체는 미확정이다. |
| 67 | UsepassPatcher | 운영 항목 | 패키지 시작 도구 항목이다. 580↔627 게임 패킷·DB 호환 작업의 필수 의존성은 확인되지 않았다. |
| 69 | Skill use information | 경로 재사용 | `data11`, `GetSkillList`, `GetSkillInstanceList`, `AddSkillUsing`에서 조회·기록 경로를 확인했다. `GetCarSkill`은 590에서 `(1011,50)` 고정값을 반환하므로 627 전체 스킬 결과를 제공하려면 보완해야 한다. |
| 71 | 프로필 / 캐릭터 생성 | 추가 구현 | `PqNewCharacter`는 580 42셀, 627 48셀이다. 기존 생성·초기 차량 처리기를 바탕으로 48셀을 받고 저장해야 한다. README의 프로필이 별도 표시 기능까지 가리키는지는 미확정이다. |
| 73 | Field NPC missions | 추가 구현 | `data16`의 NPC·작업·그룹은 590 `32/29/1` → 627 `99/115/41`. 590 `AddMission` 확인 정의는 고정값을 반환한다. 627 작업 선택·상태 저장·완료·보상 연결이 필요하다. |
| 77 | Quest NPC 일러스트·대사 | 경로 재사용 | 한국판 캐시·UI 리소스와 `0x004A78A5` 읽기 경로가 있다. 627 NPC·작업 ID에 맞춰 표시와 완료 흐름을 연결해야 한다. |
| 79, 256 | Guild System | 경로 재사용 | 590에 `match_guildBattle.xml`이 있고 GS·MA에 길드/구역 설정이 있다. 기존 길드 경로를 활용할 수 있으며 전체 저장·정산을 검증해야 한다. |
| 79, 250 | Zone Battle / tournamentPoint | 추가 구현 | GS·MA `ztconfig.xml`, `match_zone.xml`, 590 `GetZoneTournamentSchedule`·`GetZoneInfo`와 공통 토너먼트 관련 패킷을 확인했다. `GetZoneTournamentRound`는 0만 반환한다. 627 라운드·점수·정산 상태가 필요하다. |
| 81 | RoadFight | 추가 구현 | 590 정의 DB에 구역·라이벌 조회가 있고 이벤트 로그 조회·갱신 SQL이 있다. GameDB00의 `GetRoadFight`는 `SELECT 1,1`이다. `data20` 라이벌 `26→44`, NPC `0→10`, 추가 목록 `1→4`이며 KR 처리기 `0x00CAA643`·`0x00CAA6BE`를 확인했다. |
| 83 | Forced shutdown | 추가 구현 | 627 전용 수신 `PcShutdownEvent`와 송신 `PcShutdownClose`가 있다. 기능을 지원하려면 대응 상태·정책이 필요하다. |
| 85, 246 | FieldEnvironment | 추가 구현 | 627 환경 자원 소비 `0x0058F2DB`, 적용 `0x00607073`, 로그인 시간 초기값과 `PcUpdateTimeChange` 수신 `0x00573AB4`가 연결된다. 대상 580 서버에서 이 627 패킷 등록이 확인되지 않았다. |
| 85 | Xtreme Night | 미확정 | 590 일정 설정만으로 README의 특정 야간 이벤트와 627 환경 갱신을 연결할 수 없다. |
| 87 | Under Neon / Emblem / TPart | 추가 구현 | 627의 `underneon`·`Emblem`은 생성 배열의 42·43번으로 580 요청 범위 바깥이다. 627 `TPart` UI 참조 `0x007FA602`가 있다. TPart의 서버 저장 위치·타입 매핑은 미확정이다. |
| 87, 228 | Saver / 룬 | 추가 구현 | `saver`는 공통 41번이며 양쪽 `data04`의 SaverRune 계열에 8행씩 있다. 590 `GetRuneOptionHave`는 `SELECT 0,1,1`이고 627 `PqRemoveRuneItem`은 보석 제거와 다른 요청이다. 기존 슬롯을 쓰면서 룬 제거·보유 상태 저장을 추가해야 한다. |
| 89 | LevelBoost | 미확정 | 580 GS·MA와 627에서 README 이름으로 경로를 연결하지 못했다. 레벨 관련 프로시저만으로 해당 보너스를 판정할 수 없다. |
| 91 | Crash Time | 미확정 | 580 GS·MA와 627에서 README 이름으로 경로를 연결하지 못했다. 충돌 진단 메시지는 별도로 확인된다. |
| 94 | Web Loading Image | 파일 재사용 | 로딩 이미지 4개가 모두 일치한다. 627 시작값이 `UseWebLoadingImage=true`. 웹에서 내려받는 경로는 별도 확인이 필요하다. |
| 96 | Upload Image | 미확정 | 627 시작값이 `uploadimage=true`, 양쪽의 배포 `DataSub/userdata`에는 파일 0개다. 서비스 계약·저장은 확인되지 않았다. |
| 98 | AD | 파일 재사용 | 배포 `DataSub/AD` 공통 파일 1개가 일치한다. 원격 갱신은 별도다. |
| 100 | News | 파일 재사용 | 627의 배포 뉴스 파일 56개 모두 590과 일치한다. 590에는 뉴스 파일이 126개이며 `Data/ui/news.jmd`도 따로 있다. 627 배포 목록을 기준으로 쓴다. |
| 102 | Manual | 파일 재사용 | `manual.jmd` 일치, 627 `manual=true`. 양쪽 `DataSub/manual`은 비어 있어 원격 제공은 미확정이다. |
| 105 | 파란 레이스 펜스 | 미확정 | 590 트랙 구성과 로더를 확인했다. 펜스의 실제 모델·구간 ID 매핑은 미확정이다. |
| 107 | Dummy track | 미확정 | 590 `track@sg.xml` 137 ID, `track_n1@sg.xml` 43 ID, `b1–b5`·`f1–f6`는 각 1개다. README의 특정 트랙 ID는 식별하지 못했다. |
| 109 | Race UI.2 / Item mode | 경로 재사용 | `Race.UI2`와 `Race.Item`이 양쪽 `true`. 공통 `PqEnterRace`·`PqMakeRace` 및 590 로더 `0x0040D6D0`·`0x004B1D70`을 확인했다. 627 트랙·아이템 카탈로그는 별도 검증 대상이다. |
| 111 | Race Rejoin Button | 미확정 | 627 `Race.NewLobby.RejoinButton=true`와 버튼 생성 `0x009A9196`을 확인했다. 별도 MA `PqRejoinPartyRoom`의 본문 일치는 확인했으나, 레이스 버튼과의 연결은 미확정이다. |
| 117, 119, 121, 123 | Stringbag / 세트·지역·아이템 번역 | 추가 구현 | 배포 문자열은 590 2,139개, 627 4,939개다. 공통 2,075개 키 중 값도 같은 키는 1,308개다. `data07` 세트는 971→1,078, `data06` 지역은 24→25다. 627 문자열·키를 기준으로 590 DB의 이름 참조와 627 카탈로그 ID를 매핑한다. |
| 226 | Exterior2 / Jewel | 경로 재사용 | `PqOpenExteriorCell`·`PrOpenExteriorCell`·`PqRemoveJewelItem` 본문의 필드 폭이 일치한다. 627 외장 UI `0x00ABE752`, GS 처리기 `0x005AB7A0`·`0x005F0D30`을 확인했다. 627 아이템 효과와 보상·차감 규칙은 추가 대조 대상이다. |
| 232 | lampEffect | 클라이언트 옵션 | 양쪽 시작값 `true`, 627 참조 `0x00625382`·`0x008008DE`. 실제 렌더링 효과는 정적으로 확정할 수 없다. |
| 234 | CharacterName 변경 | 경로 재사용 | 양쪽 `changeCharacterName=true`. GS `PqRenameCharName` 처리기 `0x00559DE0`, 627 진입 `0x00D0BADA`와 590 이름 조회 SQL을 확인했다. 응답의 중첩 객체는 아직 비교 보류다. |
| 236 | Season Shop | 경로 재사용 | 양쪽 `seasonShop=true`, KR 조회 `0x00503A98`, GS `PqBuyStock` `0x0060BD10`, 590 `GetStockGroupList`·`GetStockGroupReleaseList`를 확인했다. 590 `data08`에서 42슬롯 차량 상품을 읽었고, 627의 상품 ID·상품 그룹·제안 그룹을 따로 복원해야 한다. |
| 238 | BullsShop | 미확정 | KR `0x00C3C99C`의 `BullsShop` 분기와 `wdBullsShop` 등록은 확인했다. 590의 구매 처리나 시즌 상점 분류와의 연결은 확인되지 않았다. |
| 240 | chkStoragePwd | 경로 재사용 | 627에 옵션 소비 코드가 있고 GS `0x0059B190`·`0x0059B400`과 창고 비밀번호 DB 래퍼가 있다. `PqStorageAccess` 문자열과 `PrStorageAccess` 1바이트는 공통이다. 627 시작 설정에는 해당 키가 없다. |
| 242 | NWPcBang / ICafe | 경로 재사용 | 590 `ICafe`와 627 `NWPcBang`을 각각 확인했다. 공통 `PcUserInPcBang`의 `u8,u32`는 재사용할 수 있고 627 혜택 지급·인증 연동은 미확정이다. |
| 244 | SingleCore | 클라이언트 옵션 | 627 시작값 `true`와 `0x005143B1`·`0x00516C00` 참조를 확인했다. 실제 CPU 배정은 확인하지 않았다. |
| 252 | SkillCancel | 경로 재사용 | `PqUnuseSkill`·`PrUnuseSkill` 양쪽 `u16,u32`, KR UI `0x00A877F4`, GS `0x00656540`, DB 취소 호출 `0x0053CE80`을 확인했다. `SetSkillUsingCancel` 정의는 확보하지 못했다. |
| 254 | transformWideWheel | 클라이언트 옵션 | 590 시작값은 `false`. 627 시작 파일에는 키가 없지만 `0x00960B46`·`0x00AC951E`에 소비자가 있다. 627 전체 기본 동작과 서버 발행 경로는 미확정이다. |
| 127–208 | 설정·진단·관리 메뉴 | 운영 항목 | README의 설치와 운영 보조 기능을 게임 플레이 호환 범위와 구분했다. |
| 19 | Turbocharger 및 주석 목록 | 미확정 | HTML 주석에만 보이는 이름이다. README의 표기에서 구현 또는 배포 여부를 확정할 수 없다. |

[시작 플래그·파일·캐시 집계](static-audit/590-reference/readme-feature-assets.json) · [백업 프로시저 정의와 위치](static-audit/590-reference/readme-feature-sql.json) · [장비 셀 전체 표](static-audit/implementation-readiness/starter-slots.csv) · [627 전용 사용처](KR-only-workflows.md)

## 공통 패킷 수동 확인

- `PcAddLuckySpot` GS `0x00417CB0→0x004159F0`, KR `0x00414374→0x0041259C`. 양쪽이 `u32` 개수 뒤에 8바이트, 좌표 스칼라 3개(4바이트씩), 마지막 `u8`을 반복한다. KR `0x004125DF` 읽기와 GS `0x00415A53` 쓰기에서 마지막 필드를 확인했다. 자동 폭 비교는 값을 후속 스트림 호출로 넘기는 경로를 놓쳐 이 쌍을 차이로 분류했다.
- `PqRejoinPartyRoom` MA `0x00431110→0x0042EA00`, KR `0x0046930D→0x0046741B`. 바깥 `u32,u8`, 안쪽 `u32,u8,길이 접두 UTF-16,u16,길이 접두 UTF-16` 순서가 양쪽에서 같다. 레이스 재입장 버튼과의 연결 근거는 확보하지 못했다.
- `PrRenameCharName` GS `0x004204A0`, KR `0x00445B70`의 바깥 `u32`와 목록 개수 `u32`는 공통이다. GS `0x0044AAD0→0x0040A730`, KR `0x0047C444→0x0040BA87`은 각 원소를 공통 객체 직렬화로 위임한다. 전송되는 원소의 타입별 분기와 필드 폭의 동등성은 보류한다.

[re_tools 디컴파일 근거](static-audit/re-tools-590-features.json) · [공통 패킷 검토표](static-audit/implementation-readiness/common-packet-review-queue.csv)

## 구현 범위에 반영할 사항

1. **부팅·로그인·첫 캐릭터와 차량**부터 627 어댑터를 붙인다. 590 SQL의 실제 테이블과 GS 25열 `GetItemList` 반환 계약을 기준으로 627 아이템 ID를 반영한다. 627에만 있는 아이템은 1,238개이며 타입 39·126–130의 167개는 590 `data04`에 해당 타입이 없다. 로그인 시간, 48셀 장비 및 새 장식 슬롯은 별도 구현 대상이다. [구현 준비 보고서](Implementation-readiness.md) · [GetItemList 25열 대조](static-audit/590-reference/GetItemList-590-580-627.csv)
2. **필드 이동과 현장 기능**에서 한국판 포털·스폰 경로, 시간 갱신·룬 제거 패킷, NPC 미션과 RoadFight 저장 계약을 먼저 확정한다. LuckySpot·LuckyRain·스킬 취소·외장 슬롯은 확인한 공통 경로를 연결한다. [DB 초기 데이터](Database-seeds.md) · [627 전용 기능](KR-only-workflows.md)
3. **길드·레이스·상점**은 공통 처리기와 590 스케줄·상품 조회를 활용하고 627 라운드·점수·카탈로그를 채운다. 590 `data08`의 차량 상품 슬롯 너비와 `53 02` 컨테이너의 체크섬을 확인했다. 627 상점 데이터와 기능별 DB 연결은 남아 있다. [후속 캐시 대조 및 접속 검증](../runtime-627-headless-20261123-112708/stock-e2e-live/RESULT.md)

이 범위의 근거는 파일·패킷·DB 정의에 대한 정적 확인이다. 서버 기동이나 한국판 클라이언트 플레이를 실행하지 않았으므로 기능의 종단 간 호환은 아직 검증되지 않았다.
