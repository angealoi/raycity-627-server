# 627 클라이언트 콘텐츠 키 전수 조사와 켜기 권고

작성 2026-11-26, 해석 담당(re-analyst). 코드·DB·IDA는 바꾸지 않았다(DB는 `verify-20261125\q.sh`로 읽기만). 실기는 돌리지 않았다.
표기: `정적 확인`(CL627 `Raycity627KR-analysis.pe` 바이트·의사코드 또는 580 GS/MA 의사코드에서 직접 읽음) / `DB 확인`(작업 DB 조회) / `파일 확인` / `추론` / `미확인`. 주소는 CL627(고정 기준), 서버 주소 앞에는 `GS`·`MA`·`CS`.
선행 문서: `analysis-v2\60-server627-spec\settings\README.md`, `client-settings.csv`(108키), `recommended-627kr.md`, `specs-20261125\round27-cash-shop-balance.md`, `round23-dealer-ui-garage-range.md`. 이 문서는 그 위에서 (1) 전수 개수를 다시 세고, (2) 후보 키의 분기를 끝까지 읽고, (3) 현재 서버·DB 준비 상태를 대조해 세 묶음으로 나눈 것이다.

---

## 0. 기존 문서·검증 보고와 다른 점 (먼저 읽을 것)

| # | 기존 주장 | 이 문서의 결론 | 더 강한 근거 |
| --- | --- | --- | --- |
| 1 | `recommended-627kr.md` 1절 12행: `Cash2Free`를 `true`로 켠다 | **켜지 않는다(C).** `Cash2Free`는 "캐시 상품을 무료로 파는" 모드다: 캐시 상품 가격 칸에 `wrFreeItem`("무료")을 쓰고(`0x009599B9`), 캐시 가격 검사를 통과시키고(`0x00C47330`·`0x00C64E8B`·`0x00B6594C`가 키 참이면 즉시 1), **차 상점(`0x00C382DA`)에서만** 런처 창 게이트를 건너뛴다. 아이템 상점 송신 게이트(`0x00C478AE`~`0x00C4793A`)는 이 키를 보지 않는다. 켜면 화면은 "무료"인데 GS DLL `cash_shop`은 캐시를 차감하는 어긋남이 생기고, 27차 D2(캐시 구입 불가)도 아이템 상점에서는 그대로다 | `정적 확인`: 디스어셈블리 `0x00C471DE`~`0x00C47222`(화폐 2이고 키 참이면 `mov al,1`), 의사코드 `0x00C382DA` 225~231행(`!v144 → LABEL_25`, 게이트 `dword_119128C` 건너뜀) |
| 2 | 같은 문서: `ICafe`를 `true` | **보내지 않는다(C).** 조회 지점마다 기본값이 다르다(메뉴바 `0x00AF0781` 기본 **1**, 상점 `0x00C3C99C` 기본 0). 상점 쪽은 `NWPcBang`과 같은 "PC방" 탭(`wdPcBangShop`)을 한 번 더 만들 뿐이고, 관련 문구 `stTakeICafePremiumBonus`("ICafe Preminum")는 해외판 인터넷카페 용어다. 행을 보내면 메뉴바 쪽 기본값 1도 그 값에 묶인다 | `정적 확인`(두 지점 기본값, 탭 문자열) / 해외판 용도는 `추론` |
| 3 | 같은 문서: `newtown`을 `true` | **KR에서 꺼져 있던 것으로 본다(C).** KR 배포 `Raycity.0m`이 명시적으로 `newtown=false`이고(파일에 일부러 넣어 끈 3개 중 하나), 조회는 `0x00CD4C04` 한 곳뿐이다 | `파일 확인`(KR 값, `client-settings.csv`) |
| 4 | 27차 검증 보고: "`hasCashShop`이 19키에 없어 `PqGetCashBalance`를 안 보낸다" | 키 없음 = 기본 1. KR은 국가 조건 때문에 키와 무관하게 안 보낸다. 넣어도 동작 변화 없음(A1에 "명시"로만 넣음) | `round27-cash-shop-balance.md` 0절 1과 같음, `정적 확인` `0x005A02B9` |
| 5 | 28차 검증 보고 N2 "변환 실패 보상 미지급(추정 결함)" | **결함 아님(580 규칙대로)** | `round28-defects.md` 1절 |
| 6 | `round20-skill-remaining.md` 238행: "2200은 방 모드 5 안에서만 사용" | **627 클라 UI로는 어디서도 보낼 수 없다** | `round28-defects.md` 2절 |

---

## 1. 결론

- 627 KR 클라가 콘텐츠 설정 맵에서 읽는 키는 **108개**(타입 구분 110행, 조회 지점 295곳)이며 기존 산출(`client-settings.csv`)과 같다. 맵 접근자 `0x00503A89`의 E8 호출 295곳 = 게터 5종 호출 295곳(bool 243, string 37, u16 8, exists 6, int 1)을 이번에 다시 세어 일치를 확인했다. `정적 확인`
- 서버 7종 중 이 맵을 읽는 것은 **GS 3키(`DealPw`, `hasNewGuild2010`, `hasNewGuild2011`)와 MA 2키(`hasNewGuild2010`, `hasNewGuild2011`)**뿐이다. MA 2키는 DLL `rc627ma`(`src\ma\h_guild_keys.cpp`)가 항상 참으로 강제한다. GS DLL에는 콘텐츠 키를 강제하는 코드가 없다. `정적 확인`
- 현재 켜진 20키 외에 **지금 바로 추가해도 되는 키 29개(A)**, **서버 작업·확인 뒤 켤 키 17개(B)**, **켜지 않을 키 42개(C: KR에서 꺼짐 3, 제한 스위치 2, 동작 옵션 4, GameGuard 1, 부팅 전용 4, 외부 서비스 28)**로 나뉜다(20+29+17+42 = 108). 목록은 4절.
- 차 구입일 "1900-01-01 00:00:00"은 콘텐츠 키가 아니라 **`GameDB00.dbo.GetCarList` 10열이 상수 `'19000101'`**이기 때문이다(`RC_CarInfo`에 구입일 열 자체가 없음). SQL로 고친다. "물류 상점 이펙트 지도에 표시"(`ShowDealClientSplineEffect`)는 클라 로컬 캐릭터 설정 파일 값이라 콘텐츠 키·서버 값으로 바꿀 수 없다. → 6절.

---

## 2. 클라이언트 조회 경로 (재확인)

| 항목 | 내용 | 근거 | 상태 |
| --- | --- | --- | --- |
| 맵 | 싱글턴 `byte_1190EF0`+4, `std::map<CString,CString>`. `PrFirstPacket +28` 맵이 통째로 **교체**(병합 아님) → 서버가 안 보낸 키는 조회 지점의 하드코딩 기본값 | `0x00503A98`→`0x00485716`→`0x004860AB` | 정적 확인(선행 문서) |
| 접근자 | `0x00503A89`(this=`byte_1190EF0`, `return this+4`) — `.text` E8 호출 **295곳** | 이번 재계수 | 정적 확인 |
| 게터 | `0x004DE596` bool(243곳), `0x0048551A` string(37), `0x005B7496` u16(8), `0x004854A1` 존재 검사(6), `0x00504065` int(1). 합 295 = 접근자 호출 수 | 이번 재계수 | 정적 확인 |
| 키 인자 | 293곳은 직전 `push imm32` UTF-16 리터럴(변수 키 0곳). 함수 경계 밖 2곳(`0x00C471FF`, `0x00C64D5A`)도 리터럴 `Cash2Free` | `_work\settings-keys\bytescan_calls.csv` + 이번 디스어셈블리 `0x00C471DE` | 정적 확인 |
| 그 밖의 경로 | `byte_1190EF0` 즉치 참조 373곳 중 접근자를 거치지 않는 것은 `config.xml` 필드(+0, +65..+104)와 원본 XML 노드(`Tricod*`, 서버 목록, Lua `GameDef`) — 서버 맵과 무관 | 선행 문서 1절 + 이번 즉치 스캔 | 정적 확인 |
| 이벤트 시점 캐시 | `fieldRace`→`byte_118FFD5`, `stockRace`→`byte_118FFD6`, `seasonShop`→`byte_1190F1D`, `WeeklyRoadFightBuf`→`byte_118BA2C`는 `PrFirstPacket` 처리 때 한 번만 읽힌다 | `0x00503A98` | 정적 확인 |
| bool 값 해석 | `0x00D659D2`: 앞 공백 무시, `1/0`, `yes/no`, `true/false`, `on/off`(대소문자 무시). 해석 실패 = 기본값 | 선행 문서 | 정적 확인 |
| u16 | 10진 0..65535(`0x00D65CB7`) | 선행 문서 | 정적 확인 |
| 키 철자 | 철자 그대로 넣는다(`Race.NewLobby.RejoinButton`, 오타 `trackListNameOreder` 포함). 맵 비교 `0x00447D37`의 대소문자 처리는 `미확인` | — | 추론 |

---

## 3. 서버 쪽이 읽는 키와 준비 상태

| 모듈 | 키 | 기본 | 읽는 곳 | 영향 | 준비 상태 | 상태 |
| --- | --- | --- | --- | --- | --- | --- |
| GS | `DealPw` | 1 | `GS 0x005B54D7`(함수 `0x005B54B0`), `0x005B5677`(`0x005B5650`), 게터 `0x005E1D20` | 거짓이면 거래 비밀번호 검사 생략 | `GetCharacterPassword`·`SetCharacterPassword`·`SetCharacterPasswordError` GameDB00에 있음(`DB 확인`). DLL `deal_pwd_owner` 게이트 | 정적 확인 |
| GS | `hasNewGuild2011` | 0 | `GS 0x0057C61A`(`0x0057BEE0`), `0x0065C62E`(`PqChargeGuildFuel` `0x0065C510`) | 길드 2011(길드 점수, 길드 주유) | 이미 `true` 전송 중(round18·20) | 정적 확인 + DB 확인 |
| GS | `hasNewGuild2010` | 0 | `GS 0x00671321`(`0x006703C0`) | 길드 2010 처리 | 이미 `true` | 정적 확인 |
| MA | `hasNewGuild2010` | 0 | `MA 0x0047291C` 등 7곳(게터 `0x00473F50`) | 길드 스킬·포인트·접속 알림 | **DLL이 항상 참으로 강제**(길드 캐시 적재 시점에 맵이 비어 있을 수 있어서, `guild_keys.h` 주석) | 정적 확인 |
| MA | `hasNewGuild2011` | 0 | `MA 0x0049186C`, `0x00491BB4` | 길드 주유 스킬(`GetGuildOilSkill`) | DLL 강제 | 정적 확인 |
| AA·CA·RA·TA·CS | — | — | 맵 키를 읽지 않음(`PcUpdateContentsSetting` 처리기 없음) | — | — | 정적 확인(선행 문서) |
| CS | (출처) | — | `GameDefinition.dbo.GetContentRelease(@CountryCode)` → 열1=키, 열2=값, 열3 버림 → GS·MA로 `PcUpdateContentsSetting` | 결과가 바뀔 때만 전파(`CS 0x0044EF30`). 프로시저를 바꾸면 CS가 다시 읽거나 재시작한 뒤 반영 | 현재 20행(`DB 확인`) | 정적 확인 |

맵과 별개로 콘텐츠 키와 짝을 이루는 서버 스위치: CS `config.xml` `slaveNote/randomCapsule`(존재 검사) — GS `0x006CECA0`(캡슐 기계 목록 적재)·`0x0064D440`(보상 목록)이 본다. **현재 런타임 `server\CenterServer\config.xml` slaveNote에 없다**(`파일 확인`). `randomCapsule` 키를 켤 때 함께 필요(4.2절).

---

## 4. 권고: 세 묶음

### 4.1 A — 지금 바로 켜도 안전 (29키)

"안전" = 켜도 580+DLL이 처리 못 하는 새 요청을 보내지 않거나(정적), 보내는 요청의 서버 처리가 이미 구현·주입 시험됐다. 모두 **실기 화면 확인은 아직**이다.

| 묶음 | 키 | 근거 |
| --- | --- | --- |
| A1 기본값 1을 명시(동작 변화 없음, 11키) | `DealPw`, `hasCashShop`, `hasAuction`, `hasDealSystem`, `hasUserShop`, `hasArenaTrack`, `hasBusanTrack`, `hasCarSkill`, `SellTaxinOpenMarket`, `transformWideWheel`, `zonetonerment` | 키 없음 = 기본 1(`client-settings.csv` 기본값 열, 바이트 확인). `SellTaxinOpenMarket`은 GS DLL `auction_kr_tax`(G04)로 서버가 이미 KR 수수료만 받는다. `DealPw`는 GS도 기본 1. `정적 확인` |
| A2 KR `Raycity.0m`이 true였던 표시 키(8키) | `grade`, `lampEffect`, `tournamentPoint`, `InformYouNeedToTakeARest`, `seasonShop`, `NWPcBang`, `hasRentacarSystem`, `helpBeginnerSystem` | KR 파일 true(당시 서버도 켰을 것: `추론`). 조회 직후 분기가 창·버튼·문구 표시뿐이다(`정적 확인`: `grade` 연령등급 그림 `0x00AE4F74`·`0x00B9A71A`, `helpBeginnerSystem` 거짓이면 버튼 3개 숨김 `0x00840681`, `seasonShop` 상점 탭 문자열 `0x00B47364`·`0x00C46468`, `NWPcBang` 상점 PC방 탭 `0x00C3C99C`, `tournamentPoint` bool 반환 `0x00877EED`). `hasRentacarSystem`은 렌터카 탭·만료 표시이고 서버 렌트 경로(`GetRentCarList`·`SetRentCarLevelInfo`·`DelExpireRentCar`·`RC627_CarExt`)가 있다(`DB 확인`) — 렌트 구입 자체는 실기 미확인 |
| A3 서버가 이미 준비됨 / 표시 전용(10키) | `QuestAutoComplete`, `newMatchReward`, `chkStoragePwd`, `reportRUNBug`, `BullsShop`, `metalicPaint`, `noPolish`, `auction2Menu`, `f1GuildTagEnable`, `showResidentalDistrict` | 아래 표 |

| 키 | 켜면 | 서버 준비 | 상태 |
| --- | --- | --- | --- |
| `QuestAutoComplete` | 퀘스트 자동완료 UI 10곳. 충전 아이템(정의 범주 1·값 13) 사용 → `PqQuestAutoCompletePointAdd`(`0x007F5525`), NPC 대화 → `QqTalkNpcAutoComplete`, `QqReward` +autoComplete | GS DLL `questauto`(클래스 4종 등록·처리기, `QqReward` 처리기 `0x698070` 우회), `RAY_GetQuestAutoPoint`·`RAY_AddQuestAutoPoint`(GameDB00, `DB 확인`). 4·5차 주입 실기 E1~E3 통과 | 정적 확인 + 주입 실기 / UI 경로 미확인 |
| `newMatchReward` | 매치 결과 창으로 `GeMatchRaceResult2`(신판) 사용. 거짓이면 `GeMatchRewardDef`(구판) (`0x00C085DC` 의사코드 1036·1152·1306행) | RA DLL `match_reward`(`PcRaceChooseMatchReward`/`PqRaceChooseMatchReward`, E13) 구현됨 | 정적 확인(분기) / 두 창이 같은 결과 패킷을 읽는다는 것은 추론 |
| `chkStoragePwd` | 창고 열 때 비밀번호 검사(`0x005A9457`·`0x005A94C2`: 거짓이면 항상 통과), 메뉴바 비밀번호 버튼(`0x00AF0781`) | `PqStorageAccess`(`GS 0x0059B190`)·`PqChangeStoragePwd`(`0x0059B400`) + DLL `logout_return`(G17). `SetWarehousePassword`가 `RC627_WarehousePassword`에 저장하고 `GetCharacterInfo`가 그 표를 읽는다(`DB 확인`) | 정적 확인 + DB 확인 / 실기 미확인. 켜면 모든 캐릭터가 창고 첫 사용 때 비밀번호를 만들어야 한다(KR 문구 `stCreateStoragePassword`) |
| `reportRUNBug` | RUN 버그 신고 → `PcRUNBugUser` 송신(`0x006809D9`) | GS 처리기 `0x005AFD70` 등록(`10-server580\GameServer\handlers.csv`) | 정적 확인 |
| `BullsShop` | 상점 탭 404 "불스원샵"(키 참 **그리고** 그룹 404 상품 존재, `0x00C3C99C`) | 구입은 일반 `PqBuyStock`. 상품이 없으면 탭이 생기지 않음. `wdBullsShop`="불스원샵"은 국내 제휴 상점 이름 | 정적 확인(분기) / KR에서 켜졌다는 것은 추론 |
| `metalicPaint`, `noPolish` | 도색 창 메탈릭·무광 옵션(`0x00890C23`, 이미 켠 `coatingPaint`와 같은 함수). 문구 `wrMetalic`·`wrNoPolish` 한국어 | 도색은 기존 경로 | 추론 |
| `auction2Menu` | 메뉴에 경매 버튼(`bt_auction`, `0x00AE4F74`) | AA 경매 경로 동일 | 정적 확인(분기) / 같은 경로는 추론 |
| `f1GuildTagEnable` | F1 도움말의 길드 태그 표시(`0x00AD852F`, 참이면 `manualfilepath`를 읽음) | 없음(표시) | 추론 |
| `showResidentalDistrict` | 지도 주거 지역 표시(`0x00877F4C` bool 반환) | 없음(표시) | 추론 |

### 4.2 B — 서버 작업·확인 뒤 켤 키 (17키)

| 키 | 켜면 | 필요한 작업 | 상태 |
| --- | --- | --- | --- |
| `Race.NoLobby`, `Race.NewLobby`, `Race.NewLobby.RejoinButton`, `Race.UI2`, `Race.Item`, `Race.ItemBeta`(6) | KR 파일 6개 모두 true. `NoLobby` 참이면 레이스 뒤 `LobbyGameStage` 대신 마을/필드로 복귀(`0x00C27141`), 방 창 `ScRaceLobby` 사용(`0x00C1E718`·`0x00C2AB1F`), 대기 타이머 분기 등 11곳. `UI2`는 HUD 창 `ScRaceUI2`(`0x00C25105`). `NewLobby`는 신 로비 창(`0x00B7380C`, `0x00B71215`) | **26·28차 레이스 실기는 모두 이 키들이 꺼진(구 로비) 흐름으로 통과했다.** 켜면 방 만들기·입장·복귀 경로가 바뀐다. 작업: (1) `ScRaceLobby`·신 로비 창이 보내는 요청 전수(`20-client627\catalog\send-sites.csv`의 소유 창 열) 대조, (2) RA/GS가 같은 요청을 받는지 확인, (3) 레이스 회귀 실기. 서버 코드 변경 필요 여부 `미확인`. KR에서 켜져 있었으므로 최종적으로는 켜야 한다 | 정적 확인(분기) / 서버 영향 미확인 |
| `randomCapsule` | 상점 탭 405 "랜덤캡슐"(그룹 405 상품이 있을 때) | CS `config.xml` slaveNote에 `<randomCapsule/>`(GS `0x006CECA0`·`0x0064D440` 활성), GameEvent 스텁 `InitRandomCapsuleMachine`·`GetRandomCapsuleCount`·`DelRandomCapsuleReward` 구현, 없는 `GS_BuyRandomCapsule`·`BuyRainRandomCapsule`·`BuyRPRandomCapsule`(+발행사별 `AS_`/`ME_`/`NY_`) 작성(`60-server627-spec\db-gap\worklist.csv` 11·12·103·185·194·201·213·296·297행), 기계·보상 데이터(현재 `RandomCapsuleMachineList` 1행, `RC_GetRandomCapsuleRewardList` 1행), `PqQueryRandomCapsule`(`GS 0x0064FE40`) 시험 | DB 확인 / 정적 확인(서버 스위치) |
| `CapsuleCategory` | 상점 탭 411 "캡슐"(`wrItemLottery`, 그룹 411 상품이 있을 때) | `PqLotteryItem`(`GS 0x005F7C50`) 경로와 그 프로시저 확인, 그룹 411 상품 데이터 | 정적 확인(분기) / 서버 미확인 |
| `motorShow` | 메뉴에 모터쇼 항목(`0x00AE4F74`), 모터쇼 창 → `PqMotorShow*`(AA) | AA 계약 `MotorShow*` 프로시저 17개가 **어느 DB에도 없다**(`DB 확인`: GameDB00·GameEvent·GlobalAccount·GameStat 0개). AA DLL 0.5.0 `car_equip_48`은 읽기만 맞춤 — 676→772 구조·쓰기 `0x00467D60`·전시 XML 루프 `0x0042FB60`(H05) 미완(`native627\README.md`). `server\Agent\Auction\motorshow.xml`은 있음 | DB 확인 + 정적 확인 |
| `fieldRace` | `byte_118FFD5` 캐시 → 레이스 UI 배치(`0x009956D7`·`0x009B3E82`), 필드 솔로 결과 문구(`0x00878088`), 필드 레이스 상태 2/0(`0x00877E4E`) | 필드 레이싱 초대·결과의 끝까지 경로 확인(`SetFieldRaceResult`는 GameDB00에 있음, RA FieldRace 패킷 있음) | 정적 확인(분기) / 서버 미확인 |
| `stockRace` | `byte_118FFD6` → 아이템 레이스 창 버튼(`0x00991217`) | 스톡카 레이스 이벤트(`wrStockCarRaceEvent`)의 방 종류·RA 지원 확인 | 미확인 |
| `WeeklyRoadFightBuf` | `byte_118BA2C` → 로드파이트 표시 계산(`0x00A22E11`·`0x00A2BFD3`) | 로드파이트 프로시저는 있음(`GetRoadFight*`, `SetRoadFight*`, `DB 확인`). 주간 버프 규칙·값 출처 확인 | 미확인 |
| `newQuest2011` | 퀘스트 창·NPC 대화 2011판(`0x008FC323`, `0x00960B46`, `0x00B5E9EF`, `0x00B6385D`, `0x00CBEF60`) | 분기 안에서 다른 요청을 보내는지 확인(지금까지 퀘스트 실기는 꺼진 상태로 통과) | 미확인 |
| `MultiLvBoost` | 부스터 게이지 계산 14곳(클라 물리, `0x00614E01` 등) | GS·RA 속도·부스터 검사(`h_anticheat`)와 충돌 여부 확인 | 미확인 |
| `personalHomeUrl` | 캐릭터 정보 창의 개인 홈페이지 버튼·편집(`0x00877FAB`, `0x00878088`) | 편집 저장 요청이 있는지, 웹을 여는지(외부 서비스) 확인 | 미확인 |
| `manual`, `manualfilepath` | 메뉴 매뉴얼 항목·창(KR 파일 `manual=true`, `manualfilepath=manuallist.xml`) | `manualhosturl`이 KR 파일에도 없다 → 목록을 로컬에서 읽는지 HTTP로 받는지 확인. HTTP면 대체 서비스 필요 | 미확인 |

### 4.3 C — 켜지 않음 (42키)

| 종류 | 키 | 이유 |
| --- | --- | --- |
| KR에서 꺼져 있던 것으로 보임(3) | `newtown`, `Cash2Free`, `ICafe` | 0절 1~3 |
| 제한 스위치, 거짓이 "열림"(2) | `CannotMoveToTownUntilUserLevel5`, `CoexTownClosed` | KR 파일 false. 보내지 않아도 기본 0 |
| 동작 옵션(4) | `skipCursedFilterForAdminMsg`, `skipCursedFilterForNoticeMsg`, `trackListNameOreder`, `manualtest` | 기능 스위치가 아님. 기본값 유지 |
| GameGuard(1) | `nprotect` | 보내면 `PqUserLogin +101 = 1`(사용자 지시로 GameGuard 미구현) |
| 부팅·로그인 전 전용(4) | `chkDataSubDate`, `fontBufferSize`, `useSingleCore`, `sosSection` | `Raycity.0m`에서만 읽음(서버 맵 무관) |
| 외부 서비스 필요, 켜도 동작 불가(28) | `Facebook`, `FacebookAppAPI`, `FacebookAppID`, `FacebookPublishPhotoURL`, `FacebookRaycityURL`, `guildNetURL`, `chargeUrl`, `exitUrl`, `findPwdUrl`, `nwServiceMonitor`, `news`, `newsbaseurl`, `newsfilepath`, `newshosturl`, `newsport`, `uploadimage`, `uploadimagebaseurl`, `uploadimagefilepath`, `uploadimagehosturl`, `uploadimageport`, `LoadingImageBaseURL`, `LoadingImageFilePath`, `LoadingImageHostURL`, `LoadingImagePort`, `UseWebLoadingImage`, `manualbaseurl`, `manualhosturl`, `manualport` | KR에서는 켜져 있었으나(파일 값) 소멸한 pmang·Facebook 주소다. 대체 HTTP 서비스를 띄우기 전에는 넣지 않는다(넣으면 HTTP 실패, 그때의 클라 동작 `미확인`) |

### 4.4 `GetContentRelease`에 추가할 행 (A 묶음, `sql-impl`용)

`WORK\time-change627-content.sql`의 `VALUES` 목록 끝(`(N'exteriorJewel', 19)` 뒤)에 아래 29행을 덧붙인다. 열 순서·형 변환·`ORDER BY Ord`는 지금 정의 그대로(열1 키 `nvarchar(64)`, 열2 `N'true'`, 열3 빈 문자열).

```sql
-- A1 (default 1 at every lookup site, made explicit)
(N'DealPw', 20), (N'hasCashShop', 21), (N'hasAuction', 22), (N'hasDealSystem', 23), (N'hasUserShop', 24),
(N'hasArenaTrack', 25), (N'hasBusanTrack', 26), (N'hasCarSkill', 27), (N'SellTaxinOpenMarket', 28),
(N'transformWideWheel', 29), (N'zonetonerment', 30),
-- A2 (true in the KR Raycity.0m)
(N'grade', 31), (N'lampEffect', 32), (N'tournamentPoint', 33), (N'InformYouNeedToTakeARest', 34),
(N'seasonShop', 35), (N'NWPcBang', 36), (N'hasRentacarSystem', 37), (N'helpBeginnerSystem', 38),
-- A3 (server side ready, or display only)
(N'QuestAutoComplete', 39), (N'newMatchReward', 40), (N'chkStoragePwd', 41), (N'reportRUNBug', 42),
(N'BullsShop', 43), (N'metalicPaint', 44), (N'noPolish', 45), (N'auction2Menu', 46),
(N'f1GuildTagEnable', 47), (N'showResidentalDistrict', 48)
```

- 설치 전 원래 정의를 백업하고, 서버가 떠 있으면 설치하지 않는다(프로젝트 규칙). 클라는 다음 `PrFirstPacket`(로그인·채널 이동) 때 새 맵을 받는다.
- 회귀를 나눠 보고 싶으면 A1 → A2 → A3 순서로 넣는다(A1은 동작 변화가 없으므로 회귀 위험 0).
- 주석 블록(프로시저 머리)에 키별 근거 한 줄씩을 덧붙인다(지금 정의의 관례).

---

## 5. 지정 후보 키 요약

| 키 | 묶음 | 핵심 근거 |
| --- | --- | --- |
| `QuestAutoComplete` | A3 | 서버 구현 완료(GS DLL `questauto`, `RAY_*QuestAutoPoint`), 주입 실기 통과. KR 문구 한국어(`stQuestAutoCompleteConfirm` "자동완료 포인트가 %d 소모됩니다", `wrQuestInfoAutoCompletePoint`) → KR에서 켜졌던 것으로 본다(`추론`). 탭 이름 `wrQuestAutoComplete`만 영문 "Auto Complete" |
| `newMatchReward` | A3 | 결과 창 종류만 바꿈. RA DLL 보상 선택 구현(E13). KR 문구 `stMatchRewardHeader*` 한국어 |
| `motorShow` | B | KR 문구 다수 한국어·NPC 직업 "모터쇼"(`stNpcJob_MotorShow`) → KR에서 켜졌던 것으로 본다(`추론`). 서버: AA 프로시저 17개 전무 + AA 48칸 완전 지원 미완 |
| `randomCapsule` | B | KR 파일 true. 서버: slaveNote 스위치 없음, 프로시저 스텁·누락, 데이터 1행 |
| `DealPw` | A1 | 키 없음 = 클라·GS 모두 기본 1 → 지금도 켜진 것과 같다. 명시만 |
| `hasCashShop` | A1 | 키 없음 = 기본 1. KR 잔액·구입 문제는 이 키와 무관(런처 창, `round27-cash-shop-balance.md`) |
| `Cash2Free` | C | 0절 1 |
| `chkStoragePwd` | A3 | 서버·DB 준비(4.1 표) |
| `Race.*` | B | 4.2 표(KR true, 레이스 흐름 회귀 필요) |

---

## 6. 차 구입일 1900-01-01과 "물류 상점 이펙트" 옵션

### 6.1 차 목록 구입일 = `GetCarList` 10열 (SQL로 고침)

| 단계 | 내용 | 근거 | 상태 |
| --- | --- | --- | --- |
| 클라 화면 | "보유 차량 목록" 각 행의 날짜 = 창 목록 원소(40바이트) +28을 `0x00B2B837`이 `%4d-%02d-%02d %02d:%02d:%02d`로 포맷(`0x00B2802A` 240행). 정렬 버튼 "최근구매순서"(`stPurchaseDateDescSelected`, `0x00B28FF0`)가 같은 값을 쓴다 | `0x00B2802A`, `0x00B2B837`, `0x00B28FF0` | 정적 확인(포맷·정렬) |
| GS | `0x0053A890`(PqGetCarList·PqBuyCar·PqAcquireCar·접속 등 공통)이 `GetCarList` 행마다 열1 CarIDX, 열2 CarID, 열3 이름, 열6 tinyint, 열8 주행거리, **열10 smalldatetime**(`v95`)을 차 항목에 복사해 클라로 보낸다. 날짜 필드는 이 항목에 이것 하나다 | `10-server580\GameServer\db\contracts-part1.md` §93(열10 "smalldatetime → 항목, v95"), 의사코드 `0x0053A890` 116~125행 | 정적 확인(GS) / 클라 +28과의 대응은 추론(유일한 날짜 필드 + 상수 값 일치) |
| DB 현재 | `GameDB00.dbo.GetCarList`가 `CONVERT(smalldatetime, '19000101', 112) AS LegacyDate`를 돌려준다. `RC_CarInfo`에는 구입·생성일 열이 없다(열: CarIDX, CarID, NickName, CarType, CarLevel, CarExp, CarMileage, FuelQuantity, CarInventorySize, LastEquipInventoryIDX, CharacterID, PaintID_0..2, StockID, RentCarExpireDate) | `DB 확인`(정의·열 목록) | 확인 |
| 렌트 차 | `GetRentCarList`도 8·14열이 smalldatetime(계약). 렌트 시작일은 `RC627_CarExt.RentStartDate`에 이미 있음 | `contracts-gs-merged.csv`, `car-ext-rent627.sql` | DB 확인 |

수정 요구(`sql-impl`):
1. `RC_CarInfo`에 `PurchaseDate smalldatetime NULL CONSTRAINT DF_RC_CarInfo_PurchaseDate DEFAULT (GETDATE())` 열 추가. 기본값 제약이 있으면 `RC_CarInfo`에 INSERT하는 모든 프로시저(본문 LIKE '%INSERT%RC_CarInfo%' 검색에 걸린 7개: `BuyCar`, `AcceptItemCar`, `AcceptGiftCashCar`, `AcceptGiftItem`, `SetRaceResult`, `GetCarInventoryList`, `RC627_InitializeEquippedPaint` — 실제 INSERT 대상인지는 본문에서 확인, 캐릭터 생성 경로 포함)를 고치지 않아도 새 차에 날짜가 들어간다. 열 목록 없이 `INSERT RC_CarInfo VALUES(...)`를 쓰는 본문이 있으면 열 추가로 깨지므로, 추가 전에 7개 본문에서 열 목록 유무를 확인한다.
2. 기존 행 채우기: 원본 구입일 기록이 없으므로 임의 규칙. 권장: 렌트 차는 `RC627_CarExt.RentStartDate`, 그 밖은 설치 시각에서 `CarIDX` 순서대로 1분씩 앞당긴 값(정렬 "최근구매순서"가 CarIDX 순서와 같게). 임의 규칙임을 설치 스크립트 주석에 적는다.
3. `GetCarList` 10열 = `COALESCE(PurchaseDate, CONVERT(smalldatetime,'19000101',112))`. 열 순서·형은 그대로.
4. `GetRentCarList`의 날짜 열은 이 문서 범위 밖(렌트 만료 표시는 별도 열). 손대지 않는다.

### 6.2 "물류 상점 이펙트 지도에 표시" = 클라 로컬 설정 (키·서버로 못 바꿈)

| 항목 | 내용 | 근거 | 상태 |
| --- | --- | --- | --- |
| 저장소 | 캐릭터별 설정 `byte_118FBA4`, 파일 `Documents\Raycity\<CharacterID>_settings.xml`의 `<ShowDealClientSplineEffect type='bool'>` | `round23-dealer-ui-garage-range.md` | 정적 확인 + 파일 확인 |
| 기본값 | 읽는 곳마다 호출자가 기본값 0을 넘긴다: `0x006379B3`(v43=0), `0x00B59FDB`(v96=0), `0x00B5CF05`(v148=0). 키가 없으면 `0x005B6C73`이 그 기본값으로 만든다 | 의사코드 | 정적 확인 |
| 서버 영향 | 콘텐츠 맵(`byte_1190EF0`)과 다른 저장소다. 서버 패킷이 이 값을 쓰는 경로 없음(`0x005B6EC7` 쓰기는 옵션 창 `0x00A2B966`에서만) | 의사코드 | 정적 확인(쓰는 곳은 옵션 창) / 다른 쓰기 경로 부재는 호출 전수 미실시로 추론 |
| 딜러 대화 | Enter → 딜러 대화(`PqTalkDealClient`)는 이 옵션 ≠ 0이어야 한다(`0x00B59FDB`, `0x00B5CF05`) | `round23-dealer-ui-garage-range.md` | 정적 확인 |

→ 콘텐츠 키·서버 값으로 바꿀 수 없다. 원본 627에서도 새 캐릭터는 0으로 시작했을 것이다(`추론`: 기본값이 코드 상수). 사용 편의가 필요하면 서버가 아니라 **클라 실행기**(`rc627server.exe`가 아닌 클라 쪽 실행 도구, `specs-20261125\launcher.md`)가 클라 기동 전에 해당 파일이 없으면 `ShowDealClientSplineEffect=1`로 만들어 두는 방법뿐이다(클라 실행 중 수정은 종료 때 덮어써짐, `추론`). 이것은 원본 동작을 바꾸는 편의 기능이므로 하려면 별도 결정이 필요하다.

---

## 7. 검증 방법 (실기, `verifier`)

| # | 관찰 | 기대 |
| --- | --- | --- |
| V1 | A 29행 설치 후 `EXEC GameDefinition.dbo.GetContentRelease N'kr'` | 49행, 열 순서 키/값/설명 |
| V2 | 로그인 직후 Frida로 `0x004DE596` 반환값을 키별 기록(28차 N1과 같은 방법) | A 키 전부 1. `Cash2Free`·`ICafe`(상점 지점)·`newtown`은 0 |
| V3 | 퀘스트 창(L)·자동완료 충전 아이템 더블클릭 | 자동완료 탭·포인트 표시, `PqQuestAutoCompletePointAdd` 송신·`PcQuestAutoCompletePoint` 수신 |
| V4 | 창고 열기(차고 "창고1") | 비밀번호 생성 창 → `PqChangeStoragePwd` → `RC627_WarehousePassword` 1행 → 다시 열 때 입력 창 → `PqStorageAccess` |
| V5 | 2클라 매치 완주 | 결과 창이 `GeMatchRaceResult2`, 보상 선택 창(`ChooseMatchRewardDlg`), RA `chose slot` 로그 |
| V6 | 상점 탭 | "PC방"(NWPcBang) 1개만, "불스원샵"(상품이 있을 때), 시즌 상점 문구 |
| V7 | 메뉴 | 경매 버튼(auction2Menu), 거래 비밀번호(DealPw), 등급 표시(grade) |
| V8 | 차 목록(6.1 수정 뒤) | 새로 산 차 = 구입 시각, "최근구매순서" 정렬이 그 순서 |

---

## 8. 남은 불확실성 (영향 큰 순)

1. **`Race.*` 6키**: KR에서 켜져 있던 핵심 UI지만 켰을 때 방 생성·입장 요청이 바뀌는지 정적으로 끝까지 따라가지 않았다. 켜기 전에 송신 전수 대조와 레이스 회귀 실기가 필요하다.
2. **`newMatchReward`**: `GeMatchRaceResult2`가 구판과 같은 결과 패킷 필드를 읽는다는 것은 `추론`. 다르면 결과 창이 비거나 틀린 값을 보인다(V5에서 갈림).
3. **`chkStoragePwd`**: 켜면 모든 캐릭터에 창고 비밀번호가 강제된다. 비밀번호 분실 시 해제 경로(GM 도구)는 확인하지 않았다.
4. **A2 키의 "표시 전용" 판정**은 조회 직후 분기만 읽은 것이다(`helpBeginnerSystem`은 버튼 표시만 막고, 실제 도와주기 요청은 MA로 간다 — MA 580 처리기 존재는 패킷 표 수준 확인).
5. `Cash2Free`를 KR에서 썼는지 원본 기록 없음. 이름·동작상 이벤트용 무료 배포 모드로 본 것은 `추론`.

---

## 9. 전체 키 표 (108키, 110행)

`권고` 열: `이미 켬(20키)` / `A 안전(…)` / `B 서버 작업·확인 후` / `C 켜지 않음` / `C(외부 서비스)` / `C(부팅·로그인 전 전용)`. 효과 열의 상태는 맨 오른쪽 열(기존 `client-settings.csv` 값을 이번 재확인 결과로 덮은 것). `현재 DB` = 지금 `GetContentRelease`가 보내는 값.

| 키 | 타입 | 기본값 | 조회 주소(CL627) | 켜면 바뀌는 것 | KR `Raycity.0m` | 현재 DB | 권고 | 상태 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `auction2Menu` | bool | 0 | 0xae4f74 | 메뉴 창(0xAE4F74) 항목 높이 +23·경매2 메뉴 항목 표시 |  |  | A 안전(서버 준비됨/UI) | 정적 확인(분기)/의미 추론 |
| `boosterPaint` | bool | 0 | 0x76ce85 0x7fa602 0x7fc89d 0x8939c8 0x895863 0x896533 0xaa7b9e 0xc558a5 0xc594fc | 차량 외장 UI: 부스터 도색 칸·탭 표시(0x7FA602, 0x76CE85 v24[592]=1 등 10곳) |  | true | 이미 켬(20키) | 정적 확인(분기)/의미 추론 |
| `BullsShop` | bool | 0 | 0xc3c99c | 상점 탭 404 "불스원샵"(wdBullsShop) — 키 참 AND 그룹 404 상품이 있을 때(0xC3C99C) |  |  | A 안전(서버 준비됨/UI) | 정적 확인(분기) |
| `CannotMoveToTownUntilUserLevel5` | bool | 0 | 0xaef3e3 0xb47e04 | 참이면 캐릭터 레벨<5일 때 타운 이동 금지(0xAEF3E3), TownGameStage 진입 차단(0xB47E04) | false |  | C 켜지 않음 | 정적 확인 |
| `CapsuleCategory` | bool | 0 | 0xc3c99c | 상점 탭 411 "캡슐"(wrItemLottery) — 그룹 411 상품이 있을 때(0xC3C99C) |  |  | B 서버 작업·확인 후 | 정적 확인(분기) |
| `Cash2Free` | bool | 0 | (함수 밖 2곳) 0x9599b9 0xb6594c 0xc382da 0xc39136 0xc47330 0xc64e8b | 캐시 상품을 "무료"(wrFreeItem)로 표기(0x9599B9), 캐시 가격 검사 통과(0xC47330·0xC64E8B·0xB6594C), 차 상점 구입(0xC382DA)에서만 런처 창 게이트를 건너뜀. 아이템 상점 송신 게이트(0xC478AE)는 그대로 |  |  | C 켜지 않음 | 정적 확인(분기) |
| `chargeUrl` | string | 빈 문자열 | 0xb64f15 0xc46468 | 캐시 충전 웹 URL(ShellExecute "open") |  |  | C(외부 서비스) | 정적 확인 |
| `chkDataSubDate` | bool | 0 | 0x4d9612 | 기동 시 raycity.exe와 DataSub 파일 시각 비교 후 정리 |  |  | C(부팅·로그인 전 전용) | 정적 확인(core-boot launch.md #12) |
| `chkStoragePwd` | bool | 0 | 0x5a9457 0x5a94c2 0xaf0781 | 창고 비밀번호 검사(0x5A9457·0x5A94C2: 거짓이면 항상 통과), 메뉴바 비밀번호 버튼(0xAF0781) |  |  | A 안전(서버 준비됨/UI) | 정적 확인(분기) |
| `coatingPaint` | bool | 0 | 0x7fa602 0x890c23 0x8939c8 0xc558a5 0xc594fc | 외장 UI: 코팅 도색 탭/항목 |  | true | 이미 켬(20키) | 추론 |
| `CoexTownClosed` | bool | 0 | 0x59e23e 0x9cd812 0xa2a42c 0xb46289 0xb48e09 | 코엑스 타운 닫힘: 지역 이동 목록·포털에서 해당 타운 제외, 4097/4098 분기(0xB48E09) | false |  | C 켜지 않음 | 정적 확인(분기)/의미 추론 |
| `DealPw` | bool | 1 | 0xae4f74 0xaec3f0 | 메뉴 거래 비밀번호 항목·bt_password(0xAE4F74), PqChkDealPwdforSetting 송신(0xAEC3F0). GS도 읽음 |  |  | A 안전(기본값 1 명시) | 정적 확인(분기) |
| `EquipEmblem` | bool | 0 | 0x7fa602 0x7fe902 0xc3c99c | 상점 탭 410 엠블럼(wrEmblem), 외장 탭 칸 43 |  | true | 이미 켬(20키) | 정적 확인(분기) |
| `exitUrl` | string | 빈 문자열 | 0x4dbd8a | 종료 시 여는 웹 URL(0x4DBD8A) |  |  | C(외부 서비스) | 정적 확인 |
| `Exterior2Key` | bool | 1 | 0x7fa602 | Exterior2Open과 AND: 외장2 탭 열쇠 표시(기본 1) |  | true | 이미 켬(20키) | 정적 확인(분기) |
| `Exterior2Open` | bool | 0 | 0x7fa602 0x87339a | 외장2(신 외장 슬롯) 탭 열기 | true | true | 이미 켬(20키) | 추론 |
| `exteriorJewel` | bool | 0 | 0x812b00 0x960b46 0x9f30bf 0xa070f1 | 외장 보석 UI(0x812B00, 0xA070F1: 아이템 종류 405 처리) | true | true | 이미 켬(20키) | 추론 |
| `f1GuildTagEnable` | bool | 0 | 0xad852f | 매뉴얼/길드 태그 F1 표시(0xAD852F) |  |  | A 안전(서버 준비됨/UI) | 추론 |
| `Facebook` | bool | 0 | 0x5064e4 0x50c47d 0x82d8fe 0x881099 0x887fff 0x9146d2 0x9232a0 | 페이스북 연동 전체(초기화 0x5064E4 = PrFirstPacket 처리 끝에서 호출, UI 7곳) | true |  | C(외부 서비스) | 정적 확인(호출) |
| `FacebookAppAPI` | string | 빈 문자열 | 0x5064e4 | 페이스북 API 키 | 9cba11f0f0ce2169abeb6e55… |  | C(외부 서비스) | 정적 확인 |
| `FacebookAppID` | string | 빈 문자열 | 0x5064e4 | 페이스북 앱 ID | 117302701653986 |  | C(외부 서비스) | 정적 확인 |
| `FacebookPublishPhotoURL` | string | 빈 문자열 | 0x5064e4 | 사진 게시 URL | http://dl.pmang.com/rayc… |  | C(외부 서비스) | 정적 확인 |
| `FacebookRaycityURL` | string | 빈 문자열 | 0x5064e4 | 레이시티 페이지 URL | http://raycity.pmang.com |  | C(외부 서비스) | 정적 확인 |
| `fieldRace` | bool | 0 | 0x503a98 0x877e4e 0x878088 0x87cc0f 0x87df1d | byte_118FFD5 캐시 → 레이스 UI 배치(0x9956D7·0x9B3E82), 필드 솔로 결과(0x878088), 필드 레이스 상태값 2/0(0x877E4E) |  |  | B 서버 작업·확인 후 | 정적 확인(분기) |
| `findPwdUrl` | exists | 없음(존재 검사) | 0x705ad3 0x70f751 | 로그인 화면 "비밀번호 찾기" 버튼 표시(존재 검사) 및 URL |  |  | C(외부 서비스) | 정적 확인 |
| `findPwdUrl` | string | 빈 문자열 | 0x70bc79 | 로그인 화면 "비밀번호 찾기" 버튼 표시(존재 검사) 및 URL |  |  | C(외부 서비스) | 정적 확인 |
| `fontBufferSize` | int | 512 | 0x5026b8 | 폰트 버퍼 크기(+60, 기본 512) |  |  | C(부팅·로그인 전 전용) | 정적 확인 |
| `grade` | bool | 0 | 0xae4f74 0xb9a71a 0xb9a8e2 0xb9adfd | 등급(연령 등급) 표시 | true |  | A 안전(KR 파일 true, UI) | 추론 |
| `guildNetURL` | string | 빈 문자열 | 0x52c9b0 0x52d46a 0xae4f74 0xaefec8 0xbc14a2 | 길드 웹 URL(빈 값이면 길드 웹 버튼 숨김) | http://www.pmang.com/gam… |  | C(외부 서비스) | 정적 확인(길이 0 검사) |
| `hasArenaTrack` | bool | 1 | 0x9b810c | 트랙 목록에 아레나 트랙 포함(기본 1) |  |  | A 안전(기본값 1 명시) | 추론 |
| `hasAuction` | bool | 1 | 0xa5d2fb | 경매장 기능(0xA5D2FB, 기본 1) | true |  | A 안전(기본값 1 명시) | 정적 확인(분기)/의미 추론 |
| `hasBusanTrack` | bool | 1 | 0x9b810c | 트랙 목록에 부산 트랙 포함(기본 1) |  |  | A 안전(기본값 1 명시) | 추론 |
| `hasCarSkill` | bool | 1 | 0x9d9429 0x9dcb23 0x9e0d59 | 차량 스킬 UI(기본 1, 꺼지고 종류 2면 숨김) |  |  | A 안전(기본값 1 명시) | 정적 확인(분기) |
| `hasCashShop` | bool | 1 | 0x5a02b9 0xabe344 0xae4f74 0xaef2d4 0xaf038e 0xaf0781 0xb47364 | 하단 캐쉬샵 버튼(0xAEF2D4), 캐시 아이템 확장키 경고(0xABE344). PqGetCashBalance 송신(0x5A02B9)과 하단 캐시 칸(0xAF038E)은 "키 참 AND 국가≠KR" → KR은 키와 무관하게 안 함 |  |  | A 안전(기본값 1 명시) | 정적 확인(분기) |
| `hasDealSystem` | bool | 1 | 0xa27006 0xa7b474 | 거래(Deal) 시스템 UI(기본 1) | true |  | A 안전(기본값 1 명시) | 추론 |
| `hasLegendSystem` | bool | 0 | 0x877dfc 0x878088 0x9dcb23 0x9de2dc 0x9df9f0 0xc308ca | 레전드 시스템 UI(acqPoint_icon2 등, 기본 0) | true | true | 이미 켬(20키) | 정적 확인(분기)/의미 추론 |
| `hasNewGuild2010` | bool | 0 | 0x7d09bb 0xccd267 | 길드 UI 신판(창 크기 398/174 vs 408/208 등). **MA도 같은 키로 분기**(7곳) |  | true | 이미 켬(20키) | 정적 확인 |
| `hasNewGuild2011` | bool | 0 | 0x5a437e 0x881099 0x8f05e1 0xbc14a2 0xca8c3c | 길드 2011(길드 점수·길드전 UI). **GS(2곳)·MA(2곳)도 같은 키로 분기** |  | true | 이미 켬(20키) | 정적 확인 |
| `hasRentacarSystem` | bool | 0 | 0x5a7e17 0xb23329 0xc308ca | 렌터카 시스템 UI | true |  | A 안전(KR 파일 true, UI) | 추론 |
| `hasSkillCancel` | bool | 0 | 0xa877f4 | 스킬 취소 허용(꺼지면 즉시 1 반환) | true | true | 이미 켬(20키) | 정적 확인(분기) |
| `hasUserShop` | bool | 1 | 0xae4f74 | 개인 상점 메뉴 항목(기본 1) |  |  | A 안전(기본값 1 명시) | 추론 |
| `helpBeginnerSystem` | bool | 0 | 0x840681 | 초보자 도움 UI(꺼지면 숨김) | true |  | A 안전(KR 파일 true, UI) | 정적 확인(분기) |
| `ICafe` | bool | 0/1 | 0xaf0781 0xc3c99c | 상점 "PC방" 탭 두 번째 경로(0xC3C99C, 기본 0), 메뉴바(0xAF0781, 기본 1) — 해외판 인터넷카페용 |  |  | C 켜지 않음 | 정적 확인(분기)/용도 추론 |
| `InformYouNeedToTakeARest` | bool | 0 | 0x59cf36 | 장시간 플레이 휴식 안내 | true |  | A 안전(KR 파일 true, UI) | 정적 확인(core-boot protection.md) |
| `lampEffect` | bool | 0 | 0x625382 0x8008de 0xc558a5 0xcbe750 | 램프 이펙트 외장(꺼지면 해당 처리 생략) | true |  | A 안전(KR 파일 true, UI) | 정적 확인(분기)/의미 추론 |
| `LoadingImageBaseURL` | string | 빈 문자열 | 0xc6f979 0xc6fda9 0xc70224 | 로딩 이미지 HTTP 경로 | raycity/download/client/… |  | C(외부 서비스) | 정적 확인 |
| `LoadingImageFilePath` | string | 빈 문자열 | 0xc70224 | 로딩 이미지 목록 파일 | loadingImageList.xml |  | C(외부 서비스) | 정적 확인 |
| `LoadingImageHostURL` | string | 빈 문자열 | 0xc6f979 0xc6fda9 0xc70224 | 로딩 이미지 호스트 | dl.pmang.com |  | C(외부 서비스) | 정적 확인 |
| `LoadingImagePort` | u16 | 80 | 0xc6f979 0xc6fda9 0xc70224 | 로딩 이미지 포트(u16, 기본 80) | 80 |  | C(외부 서비스) | 정적 확인 |
| `manual` | bool | 0/1 | 0xabdb0a 0xad7446 0xae4f74 0xaec3f0 | 게임 매뉴얼(도움말) 메뉴·창 | true |  | B 서버 작업·확인 후 | 정적 확인(분기) |
| `manualbaseurl` | string | 빈 문자열 | 0xad8bca | 매뉴얼 HTTP 경로 |  |  | C(외부 서비스) | 정적 확인 |
| `manualfilepath` | string | 빈 문자열 | 0xad7e60 0xad852f | 매뉴얼 목록 파일 | manuallist.xml |  | B 서버 작업·확인 후 | 정적 확인 |
| `manualhosturl` | string | 빈 문자열 | 0xad8bca | 매뉴얼 호스트 |  |  | C(외부 서비스) | 정적 확인 |
| `manualport` | u16 | 80 | 0xad8bca | 매뉴얼 포트(u16, 기본 80) |  |  | C(외부 서비스) | 정적 확인 |
| `manualtest` | bool | 0 | 0xad7e60 0xad81eb | 매뉴얼 테스트 모드(참이면 다른 경로) |  |  | C 켜지 않음 | 추론 |
| `metalicPaint` | bool | 0 | 0x890c23 | 외장 UI 메탈릭 도색 탭 활성 |  |  | A 안전(서버 준비됨/UI) | 추론 |
| `motorShow` | bool | 0 | 0xae4f74 | 메뉴에 모터쇼 항목(+23 높이) |  |  | B 서버 작업·확인 후 | 추론 |
| `MultiLvBoost` | bool | 0 | 0x614e01 0x6ed2ae 0x8b32b7 0x8b3792 0x8b7e1e 0x8b8bb0 0x8b963c 0x8ba0bf 0x8bab33 0x8bb5bf 0x8bc05a 0x8bcae6 0x96a583 0xb4ab9a | 다단계 부스터(부스트 게이지 계산식 15*a2+5*tbl+31 사용, 14곳) |  |  | B 서버 작업·확인 후 | 정적 확인(분기)/의미 추론 |
| `newCarLevelTable` | bool | 0 | 0x5b4ac0 0xadda03 | 차량 최대 레벨 200(참)/150(거짓) |  | true | 이미 켬(20키) | 정적 확인 |
| `newCarSkill` | bool | 0 | 0x57a453 0x57d465 0x58402e 0x954153 0x9d382a 0x9d5f92 0x9e2119 0xba111c 0xba192d 0xba3600 | 신 차량 스킬 체계(스킬 ID 701~708, 수치 표시) |  | true | 이미 켬(20키) | 정적 확인(분기) |
| `newMatchReward` | bool | 0 | 0xc085dc | 매치 결과 창: 참이면 GeMatchRaceResult2(신판), 거짓이면 GeMatchRewardDef(구판) (0xC085DC 3곳) |  |  | A 안전(서버 준비됨/UI) | 정적 확인(분기) |
| `newQuest2011` | bool | 0 | 0x8fc323 0x960b46 0xb5e9ef 0xb6385d 0xcbef60 | 퀘스트 UI 2011판(퀘스트 창, NPC 대화) |  |  | B 서버 작업·확인 후 | 정적 확인(분기)/의미 추론 |
| `news` | bool | 0 | 0xb1f7e4 | 뉴스(HTTP newslist.xml) 표시 | true |  | C(외부 서비스) | 정적 확인 |
| `newsbaseurl` | string | 빈 문자열 | 0xb1ff2d 0xb2040d 0xb20864 | 뉴스 경로 | raycity/download/client/… |  | C(외부 서비스) | 정적 확인 |
| `newsfilepath` | string | 빈 문자열 | 0xb20864 | 뉴스 파일 | newslist.xml |  | C(외부 서비스) | 정적 확인 |
| `newshosturl` | string | 빈 문자열 | 0xb1ff2d 0xb2040d 0xb20864 | 뉴스 호스트 | dl.pmang.com |  | C(외부 서비스) | 정적 확인 |
| `newsport` | u16 | 80 | 0xb1ff2d 0xb2040d 0xb20864 | 뉴스 포트(u16, 기본 80) | 80 |  | C(외부 서비스) | 정적 확인 |
| `newtown` | bool | 0 | 0xcd4c04 | 신 타운(꺼지면 0xCD4C04에서 생략) | false |  | C 켜지 않음 | 추론 |
| `newUserLevelTable` | bool | 0 | 0x5b4a65 0x994aed | 캐릭터 최대 레벨 50(참)/45(거짓), PqMakePartyRoom u16 필드 |  | true | 이미 켬(20키) | 정적 확인 |
| `newUserSkill` | bool | 0 | 0x9d9bcd | 신 캐릭터 스킬 목록 정렬/표시 |  | true | 이미 켬(20키) | 추론 |
| `noPolish` | bool | 0 | 0x890c23 | 외장 UI 광택 없음 옵션 |  |  | A 안전(서버 준비됨/UI) | 추론 |
| `nprotect` | exists | 없음(존재 검사) | 0x5404e5 0xd09564 | GameGuard 사용(존재 검사 0x5404E5, 값=이름) / **PqUserLogin +101 = 존재 여부(0xD09564, 서버 맵 교체 직후에 읽음)** | RayCityKR |  | C 켜지 않음 | 정적 확인 |
| `nprotect` | string | 빈 문자열 | 0x5404e5 | GameGuard 사용(존재 검사 0x5404E5, 값=이름) / **PqUserLogin +101 = 존재 여부(0xD09564, 서버 맵 교체 직후에 읽음)** | RayCityKR |  | C 켜지 않음 | 정적 확인 |
| `NWPcBang` | bool | 0 | 0xc3c99c | 상점 "PC방" 탭(wdPcBangShop, 0xC3C99C) | true |  | A 안전(KR 파일 true, UI) | 정적 확인(분기) |
| `nwServiceMonitor` | exists | 없음(존재 검사) | 0x59bb9e 0x5b4b1b | 서비스 모니터 웹 보고(존재 검사) | true |  | C(외부 서비스) | 정적 확인(호출) |
| `personalHomeUrl` | bool | 0 | 0x877fab 0x878088 | 개인 홈 URL 버튼 |  |  | B 서버 작업·확인 후 | 추론 |
| `QuestAutoComplete` | bool | 0 | 0x7f5525 0x8e4cc3 0x8e576b 0x8e5a84 0x8e5ec1 0x8e9aaf 0x8eaec5 0x8eba6b 0x8ec9e9 0x8ed7f5 | 퀘스트 자동완료 UI 10곳: 충전 아이템 사용(0x7F5525) → PqQuestAutoCompletePointAdd, 퀘스트 창·NPC 대화 → QqTalkNpcAutoComplete |  |  | A 안전(서버 준비됨/UI) | 정적 확인(분기) |
| `Race.Item` | bool | 0 | 0x991217 0x9a9196 | 레이스 아이템 모드 UI | true |  | B 서버 작업·확인 후 | 추론 |
| `Race.ItemBeta` | bool | 0 | 0x9afa86 | 레이스 아이템 베타 | true |  | B 서버 작업·확인 후 | 추론 |
| `Race.NewLobby` | bool | 0 | 0xb71215 0xb7380c | 신 로비 창 객체(0x9AFA86 생성, 0xB7380C)·방 목록 요청 분기(0xB71215) | true |  | B 서버 작업·확인 후 | 정적 확인(분기) |
| `Race.NewLobby.RejoinButton` | bool | 0 | 0x9a9196 | 신 로비 재참가 버튼 | true |  | B 서버 작업·확인 후 | 추론 |
| `Race.NoLobby` | bool | 0 | 0xaebdb3 0xb6ff75 0xb701a8 0xc1e718 0xc1efcb 0xc24873 0xc27141 0xc2ab1f 0xc2c2b6 0xd2fddc | 참이면 레이스 뒤 LobbyGameStage 대신 Town/FieldGameStage로 복귀(0xC27141), 방 창 ScRaceLobby 사용(0xC1E718·0xC2AB1F), 대기 타이머 분기 등 11곳 | true |  | B 서버 작업·확인 후 | 정적 확인(분기) |
| `Race.UI2` | bool | 0 | 0xc25105 | 레이스 HUD 창 ScRaceUI2 vs ScRaceUI(0xC25105) | true |  | B 서버 작업·확인 후 | 정적 확인(분기) |
| `randomCapsule` | bool | 0 | 0xc3c99c | 상점 탭 405 "wdRandomCapsule" — 그룹 405 상품이 있을 때(0xC3C99C) | true |  | B 서버 작업·확인 후 | 정적 확인(분기) |
| `reportRUNBug` | bool | 0 | 0x6809d9 | RUN 버그 사용자 신고(PcRUNBugUser 관련) |  |  | A 안전(서버 준비됨/UI) | 추론 |
| `Saver` | bool | 0 | 0x7fa602 0x7fe902 0x82d8fe 0x9f30bf 0xb44b2d 0xb46289 | Saver(세이버) 매치·외장 UI 7곳 |  | true | 이미 켬(20키) | 추론 |
| `seasonShop` | bool | 0 | 0x503a98 | PrFirstPacket 때 byte_1190F1D 캐시 → 상점 탭 문자열 선택(0xB47364·0xC46468·0xC51C84·0xC63CD7) | true |  | A 안전(KR 파일 true, UI) | 정적 확인(분기) |
| `SellTaxinOpenMarket` | bool | 1 | 0x9f3ac3 0x9f740f 0x9f7aa1 0x9f8146 0xa0957d 0xa0f70f 0xa1168a | 경매 등록 수수료 공식: 참=KR(max(price/100,300)), 거짓=580식 |  |  | A 안전(기본값 1 명시) | 정적 확인(trade-car-auction 묶음) |
| `showResidentalDistrict` | bool | 0 | 0x877f4c | 주거 지역 표시 |  |  | A 안전(서버 준비됨/UI) | 추론 |
| `skipCursedFilterForAdminMsg` | bool | 0 | 0x4ffef4 | 운영자 메시지 욕설 필터 생략 |  |  | C 켜지 않음 | 정적 확인(이름) |
| `skipCursedFilterForNoticeMsg` | bool | 0 | 0x4ffef4 | 공지 메시지 욕설 필터 생략 |  |  | C 켜지 않음 | 정적 확인(이름) |
| `sosSection` | bool | 0 | 0x5404e5 | nprotect 키가 없을 때 SOS 검사 통과 플래그(0x5404E5) |  |  | C(부팅·로그인 전 전용) | 정적 확인(core-boot protection.md) |
| `stockRace` | bool | 0 | 0x503a98 | byte_118FFD6 캐시 → 아이템 레이스 창 버튼 표시(0x991217) |  |  | B 서버 작업·확인 후 | 정적 확인(분기) |
| `timeChange` | bool | 0 | 0x59eb9c 0x600eed 0xaf578d | 시간대(낮/노을/밤/새벽) 환경 사용: PrUserLogin @74 적용(0x59EB9C), 미니맵 표시(0xAF578D), 0x600EED |  | true | 이미 켬(20키) | 정적 확인 |
| `tournamentPoint` | bool | 0 | 0x877eed | 토너먼트 포인트 표시 | true |  | A 안전(KR 파일 true, UI) | 추론 |
| `TPart` | bool | 0 | 0x7fa602 | 외장 T파트 탭 |  | true | 이미 켬(20키) | 추론 |
| `trackListNameOreder` | bool | 0 | 0x9a9196 | 트랙 목록 이름순 정렬 |  |  | C 켜지 않음 | 추론 |
| `transformWideWheel` | bool | 1 | 0x960b46 0xac951e | 와이드 휠 변환(기본 1) |  |  | A 안전(기본값 1 명시) | 추론 |
| `TurboCharger` | bool | 0 | 0x7fa602 | 외장 터보차저 탭 |  | true | 이미 켬(20키) | 추론 |
| `Underneon` | bool | 0 | 0x625b73 0x7fa602 0xc51c84 0xc558a5 0xc5b411 0xc5c3c0 | 언더네온 외장(6곳, 탭 수 8/9) |  | true | 이미 켬(20키) | 정적 확인(분기)/의미 추론 |
| `uploadimage` | bool | 0 | 0x5aa87b | 스크린샷 업로드 | true |  | C(외부 서비스) | 정적 확인 |
| `uploadimagebaseurl` | string | 빈 문자열 | 0x5aa87b | 업로드 경로 | pmang/gamepub |  | C(외부 서비스) | 정적 확인 |
| `uploadimagefilepath` | string | 빈 문자열 | 0x5aa87b | 업로드 파일 | gamepub_post_proc.nwz |  | C(외부 서비스) | 정적 확인 |
| `uploadimagehosturl` | string | 빈 문자열 | 0x5aa87b | 업로드 호스트 | boardw.pmang.com |  | C(외부 서비스) | 정적 확인 |
| `uploadimageport` | u16 | 80 | 0x5aa87b | 업로드 포트(u16, 기본 80) | 80 |  | C(외부 서비스) | 정적 확인 |
| `useSingleCore` | bool | 0 | 0x705ad3 | 단일 코어 사용(0x705AD3 로그인 스테이지) | true |  | C(부팅·로그인 전 전용) | 정적 확인(호출) |
| `UseWebLoadingImage` | bool | 0 | 0x7273e2 0xc74633 | 웹 로딩 이미지 사용 | true |  | C(외부 서비스) | 정적 확인 |
| `VIPSystem` | bool | 0 | 0x7f5525 0xc3c99c | 상점 탭 412 VIP(wdVIP), 603/604 부적 사용(0x7F5525) |  | true | 이미 켬(20키) | 정적 확인(분기) |
| `WeeklyRoadFightBuf` | bool | 0 | 0x503a98 | PrFirstPacket 때 byte_118BA2C 캐시 → 로드파이트 표시 계산(0xA22E11·0xA2BFD3) |  |  | B 서버 작업·확인 후 | 정적 확인(분기) |
| `zonetonerment` | bool | 1 | 0xa25db7 0xbc982a | 영역전(ZoneMasterInfo) UI(기본 1) |  |  | A 안전(기본값 1 명시) | 정적 확인(분기) |
