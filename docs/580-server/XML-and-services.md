# XML과 서버 구성

## CenterServer 초기화

`CenterServer 0x00445E60`에서 `config.xml`을 `0x00466E40`에 전달한다. 이어 `info_server.xml`과 `info_client.xml`을 `0x00416020`에 넘긴다. 이 함수는 지역 코드로 파생 파일명을 만든 뒤 기본 파일명으로도 접근한다. 실제 패키지에는 `config_REAL.xml`과 `info_server_REAL.xml`이 들어 있다. 초기화에서 관찰한 기본 이름과 지역 변형 분기를 기준으로 볼 때, 두 `_REAL.xml` 파일의 실행 시 선택 방식은 별도 확인이 필요하다.

| 설정 | 관찰한 내용 | 근거 VA |
| --- | --- | --- |
| `CS/config_REAL.xml` | `host`의 포트·인증 설정, `Scheduler`, `slaveNote`, DB 연결과 샤드 목록 | `0x00445E60`, DB 설정 파서 `0x00424900` |
| `CS/info_server_REAL.xml` | 전역 `messenger`, `race`, `auction` 주소와 채널 4개, 채널별 트래픽·채팅 에이전트 | `0x00445E60`의 `global`, `channels`, `agent`, `MaxFill` 분기 |
| `CS/info_client.xml` | `<version>580</version>`, `codeDataHash`, `codeHash`, `magicHash` | `0x00445E60`의 파일 열기. 각 해시의 전체 참조 경로는 추가 추적 필요 |
| `CS/event.xml`, `schedule.xml`, `setting.xml` | 이벤트·스케줄·게임 설정 파일의 로딩과 GameServer 전달 경로 | `0x00445E60`, 등록 후 `PcUpdateEvent`, `PcUpdateSetting`, `PcUpdateSchedule`을 만드는 `0x0042EF60` |
| `CS/pcbangadv.xml` | PC방 관련 설정 이름 참조 | `0x00441840` |

`info_client.xml` 등 일부 파일은 선언 인코딩을 그대로 적용한 표준 XML 파서에서 오류가 났다. 목록 생성 시 실제 바이트를 UTF-8 또는 CP949 후보로 읽고 XML 선언을 제외해 구조를 확인했다. 서버의 자체 파서가 이 배포본을 읽는 동작은 실행 검증이 필요하다.

고유 EXE 7개에서 공통으로 `E:\Data_Box\SG\REV_6381_110729\...` CodeView 경로가 확인됐다. 이는 서버 빌드 계열을 식별할 단서다. 실제 클라이언트 EXE와 PDB 파일은 제공 폴더에 없다. [EXE별 빌드 정보](catalogs/build-identities.json)

## 서비스별 설정과 연결

게임 서버 세 인스턴스의 `<center port>`는 `2080`이고, 나머지 에이전트 인스턴스의 값은 `2081`이다. CenterServer 초기화에는 `host.port` 기본값 `2080`, `host.port2` 기본값 `port + 1`이 보인다. Chat·Game·Traffic의 `2`, `3` EXE는 각각 첫 번째 EXE와 SHA-256이 같다. 인스턴스의 상대 경로, 광고 주소와 포트는 해당 폴더 설정에 따라 달라질 수 있다.

| 서비스 | 설정 로더 VA | 추가 파일과 확인한 참조 |
| --- | --- | --- |
| GameServer | `0x005057F0` | `client.xml` `0x00718E60`에서 `exeHash`·`globalHash`; `CarDefaultEquip.xml` `0x006C2950`; `CarUpgradeInfo.xml` `0x006C3F70`; `RUNTrack.xml` `0x006EC980`; `tutorial.xml` `0x0052CD10`; `ZoneAgitPortals.xml` `0x004B9960` |
| AuctionAgent | `0x00409F70` | `motorshow.xml` `0x00428C80`, `0x0042D200`; 경매·모터쇼 요청 등록 `0x0040ACE0` |
| ChatAgent | `0x004345F0` | 채팅, 채널 입퇴장, TCP·UDP 릴레이 등록 `0x0043D610` |
| MessengerAgent | `0x0040C4A0` | `ztconfig.xml` `0x004AA5C0`; 길드·친구·메일 관련 수신 그룹 `0x00474220` 등 |
| RaceAgent | `0x00408E30` | `channel.xml`·`damage.xml` `0x00472BA0`; `track*.xml` `0x0040D6D0`; `matchConfig.xml` `0x004B1D70`; `race.xml` `0x0040ABB0`; `road_`·`road_dist_` 파일명 조합 `0x006D0FD0`, `0x006D1490` |
| TrafficAgent | `0x0044A970` | `traffic.xml` `0x0044B560`; 필드·차량 상태·AI 교통 수신 그룹 `0x0046C3D0` |

RaceAgent 폴더에는 도로 `.bin` 4개와 Lua 형태의 `.0m` 스크립트가 있다. `boot_race.0m`에 `TxBase`·`TxRace` 로딩이 보인다. TrafficAgent는 각 인스턴스에 `kr/trafficdata.0m`을 갖고 있다. `skillparamtext.xml`은 공백뿐이며, `match_*`, `aicarta.xml` 등 일부 파일에는 바이너리에서 일치하는 고정 파일명이 확인되지 않았다. 이런 파일의 목록과 지역 접미사 후보는 [XML 인덱스](catalogs/xml-index.json)에 있다. 배포본의 XML 설정에 지정된 경로 밖의 에셋 및 원래 실행 명령줄은 아직 확인되지 않았다.

## 서버 간 메시지

```mermaid
flowchart LR
    Client[580 클라이언트] -->|첫 패킷·로그인·캐릭터 선택·필드| GS[GameServer]
    GS -->|2080 · PqCenterHello| CS[CenterServer]
    Agents[AA · CA · MA · RA · TA] -->|2081 · PqCenterHello| CS
    CS -->|PrCenterHello·구성 갱신| GS
    CS -->|PrCenterHello·시간 동기화| Agents
    GS <-->|사용자 등록·캐릭터 상태| CS
    Agents -->|PqCenterUserEnterRace 등| CS
    CS -->|OLE DB| DB[(SQL Server)]
    GS -->|프로시저 호출| DB
```

도식의 포트는 제공된 XML 값이다. 화살표는 코드에서 확인한 호출 방향을 나타낸다. 접속·라우팅 상태는 실행 검증 대상이다.

- GameServer `0x0051E200`은 `PqCenterHello [0x22A30516]`를 만들고 `type=game`, `name`, `imageName`, `authenKey`, `hostPort`, 공개·사설 주소 항목을 구성한다. `PrCenterHello [0x22AF0517]`의 수신 핸들러는 `0x0051FCD0`이다.
- CenterServer `0x0042D520`은 게임 서버용 수신 그룹을 등록한다. `PqCenterHello → 0x0042DA90`, `PqCenterUserLogin → 0x0042E030`, `PqCenterUserSetCharacter → 0x0042E600`이다. 등록 핸들러는 서버 `type`과 `authenKey`를 검사한 뒤 결과를 보낸다.
- CenterServer `0x00454240`의 별도 그룹은 에이전트의 `PqCenterHello → 0x00454930`, `PqCenterUserEnterRace [0x59E3083A] → 0x00455640`을 등록한다. RaceAgent `0x004149E0`가 `PrCenterUserEnterRace [0x59F7083B]`를 받는다.
- `PqLoginAgent [0x1D8504A9]`는 보조 에이전트 접속 경로에서도 쓰인다. Auction `0x0040B0D0`, Chat `0x0043DAF0`, Messenger `0x00474E60`, Race `0x004181B0`, Traffic `0x0046C7D0`에서 각각 수신 등록을 확인했다. Auction·Chat·Messenger·Traffic 핸들러에서 `PqCenterUserEnterRace`를 만드는 코드도 확인했다.
- `PcCenterAgentList [0x39A5069F]`는 GameServer `0x00520280`에 등록된다. CenterServer에서 GameServer로 전달되는 시간, 채널, 이벤트, 설정 갱신의 전체 등록은 [수신 그룹 목록](catalogs/dispatch-groups.json)에 있다.
