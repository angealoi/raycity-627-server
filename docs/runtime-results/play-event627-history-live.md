# 한국판 627 플레이 이벤트와 첫 필드 입장

## 새 클라이언트의 첫 접속

`Raycity627KR-multi.exe`와 SHA-256이 같은 복사본을 두 개 실행했다. 각 프로세스가 첫 로그인으로 캐릭터를 선택하고 선릉역 사거리에 입장했다. 앞선 실기에서는 각 `PrEnterField` 뒤에 들어온 `PqUpdatePlayEvent` 때문에 580 서버가 접속을 끊었다. 패킷 처리와 DB 기록을 추가한 첫 시험에서는 `testuser`와 `testuserkr`가 각각 이벤트 ID `1`의 응답을 읽었다. 두 프로세스에서 한국어 `조작 방법`이 열렸고, NPC 목록 8건을 받은 뒤 일반 필드 연결이 유지됐다. [최초 실패 분석](../field-disconnect-live/RESULT.md) · [첫 구현의 서버 로그](../play-event627-live-v2/compat-login.ndjson) · [기본 계정 필드 화면](../play-event627-a-live/in-field.png) · [한글 계정 필드 화면](../play-event627-b-live/in-field.png)

## 패킷 처리와 저장

| 패킷 | 확인한 형식과 동작 |
| --- | --- |
| `PqUpdatePlayEvent` `0x3B6606BC` | 본문 `u32 eventId`. 로컬 627 GameServer 세션에서 네이티브 인증과 캐릭터 선택을 거쳐 `PrEnterField`를 발신한 경우에만 알려진 ID 1을 처리한다. |
| `PrUpdatePlayEvent` `0x3B7606BD` | DB가 기록을 승인한 뒤 `u32 eventId`를 보낸다. 627의 `0x00546574`는 이 ID의 대기 항목을 찾고 `0x00544F69`로 연결한다. |
| `PcPlayEventLog` `0x27B5056D` | `u32` 목록 길이 뒤에 `(u32 eventId, u32 count)` 쌍이 이어진다. `PrEnterField`를 보낸 뒤 첫 요청을 처리할 때 해당 캐릭터의 저장 이력을 한 번 보낸다. |

복원한 590 `GameDB00`에 `RC627_PlayEventVisit`와 `RC627_RecordPlayEvent`를 추가했다. 한번 승인한 접속 식별자와 이벤트 ID의 조합은 중복 행을 만들지 않으며, 캐릭터 소유권과 등록된 이벤트를 확인한다. SQL 시험에서는 재시도에 의한 중복 저장 방지, 다른 계정의 캐릭터 거절, 알 수 없는 이벤트 거절, 해당 캐릭터의 기록 합산을 확인했다. [SQL 구현](../play-event627.sql) · [로컬 저장 연결](../play-event627-store.py)

이 코드가 지원하는 카탈로그는 배포 `playeventlist.xml`에서 확인된 ID 1의 `helpkey`다. XML의 종료 날짜는 2020년 12월 31일이지만, 제공 627 빌드는 테스트 날짜에도 실제로 ID 1을 보냈고 응답으로 한국어 조작 안내를 표시했다. 복사본에서는 그 동작을 재현했다. 접속당 기록 및 이력 송신 시점은 복원 구현에서 정한 동작이다. 원본 운영 서버의 날짜 정책과 추가 이벤트·보상 규칙은 현재 자료에서 확인되지 않았다. [627 이벤트 자료](../../627-original-analysis/KR-only-workflows.md#플레이-이벤트와-보너스-캡슐-6개) · [re_tools 의사코드](re-tools-evidence.json)

## DB 이력 수신과 스폰 재검증

초기 이력 전송 시험에서는 `PrEnterField`를 읽은 1–3ms 뒤 627이 580 내부 패킷 번호 `0x39E806B0`에서 디코딩에 실패했다. 627의 소켓 종료는 `0x00F137B1` 경로였다. 이력 전송을 인증된 세션의 요청 처리 경로로 옮긴 뒤 서버가 두 캐릭터에 `PcPlayEventLog`를 각각 한 번 보냈다. DB에서 읽은 `[eventId=1, count=1]`과 두 클라이언트가 읽은 값이 일치했다. 두 프로세스에서 이후 NPC 8건을 읽었고 포트 2180–2185의 연결이 유지됐다. [수정 전 A 클라이언트의 디코딩 로그](../play-event627-history-a/field-transport-client.ndjson) · [수정 후 GameServer 이력 전송](../field-spawn627-live/compat-login.ndjson)

| 캐릭터 | 필드 코드 | DB, 627 송신, 580 수신에서 공통으로 확인된 XYZ |
| --- | ---: | --- |
| `Rc627Compat` | 32895 | `(-5, 5, 21)` |
| `한글레이서` | 32640 | `(4, -3, 21)` |

두 차량은 실제 게임 화면에서 선릉역 사거리 도로 위에 정지했다. 좌표를 수정하지 않고 재검증했으며, 두 시작점에서 지하 스폰이나 위치 검사에 따른 종료를 재현하지 못했다. 각 입장 요청 167초와 152초 뒤에도 GameServer 연결을 확인했다. 다른 캐릭터의 저장 위치와 다른 구역의 지형은 이 시험 범위 밖이다. [좌표와 연결 검증](../field-spawn627-live/verified-spawn.json) · [Rc627Compat 화면](../play-event627-history-a/position-in-field.png) · [한글레이서 화면](../play-event627-history-b/position-in-field.png)

두 차례 검증의 클라이언트 네 실행이 정상 종료했다. 제공 EXE와 두 복사본의 SHA-256이 일치했고, 원본 `DataSub` 20개와 관측한 복사본 캐시의 해시도 실행 전후 같았다. 테스트 서버 7종, SQL 릴레이, 임시 클라이언트 방화벽 규칙을 정리했다. [서버 종료 기록](../field-spawn627-live/server-evidence.json)

## NPC 레벨 표기 필드

후속 실기에서는 종류 1인 일반 미션 NPC 7개에 627이 기존 요구 레벨을 사용하도록 범위 `1~255`를 보냈다. [DB 및 클라이언트 대조](../mission-npc-state627-live/RESULT.md)

추가 6바이트는 `PcAddNpc`에서 `OcParamNpc +54`, `GoNpc +534`로 옮겨진다. 뒤쪽 두 `u16`은 원본 627의 `Lv%d ~ %d %s` 표기에 들어가며 `0x00686CE6`은 플레이어 레벨이 그 범위에 속하는지 검사한다. 첫 `u8`은 `0x00C84C17`의 NPC 종류별 한국어 라벨 선택에 쓰인다. 두 번째 `u8`의 `0x0C` 비트는 일부 라벨의 팀 인원 표기에서 1과 3을 고른다. NPC별 실제 값의 출처를 대조하기 전까지 현재 필드 시험에서는 이 6바이트를 0으로 채운다. [NPC 필드 소비 경로](npc-mission-field-evidence.json)
