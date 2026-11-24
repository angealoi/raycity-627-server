# 한국판 627 일반 미션 NPC 호환

## 580에서 보낸 요구 레벨

580은 `GetMissionList`의 4·7·8열을 미션 정의의 `+8·+28·+30`에 보관한다. `0x006DFF40`이 이 값을 `MissionNpc`에 넣고, `0x006DECC0`이 `PcAddNpc` 레코드에 넣는다. 580 직렬화 루틴은 이 가운데 `+48`의 종류와 `+50`의 요구 레벨을 보낸다. 복원한 590 DB의 `MissionNpcSlotList`는 `MissionID`로 `MissionList`와 연결되고 `MissionRegenPort`가 재생성 위치를 가리킨다. 이번 DB에서 연결된 일반 미션 NPC는 7개이고 모두 종류 1이다. 요구 레벨은 순서대로 `1, 3, 3, 3, 3, 3, 6`이었다. [DB와 패킷 대조](verified-npc-levels.json) · [re_tools 분석](re-tools-evidence.json)

## 627의 레벨 표기와 유효 범위

627은 `PcAddNpc`의 기존 요구 레벨 뒤에서 상태 6바이트를 더 읽는다. `GoNpc`의 `0x00689AEF`와 `0x0068AD4C`는 새 범위의 최소가 1보다 크거나 최대가 255보다 작으면 기존 레벨 판정을 명시 범위 판정으로 바꾼다. 따라서 `0~0`을 채우면 실제 플레이어 레벨에서는 범위 외로 분류된다. `1~255`는 기존 요구 레벨 판정을 유지한다. NPC 표기 함수 `0x0068B598`도 이 범위에서 기존 `Lv%d` 표기를 쓴다.

GameServer 복사본에 `--npc-compat`을 추가했다. 627 세션의 `PcAddNpc`에서 기존 종류가 1–13인 NPC에 레벨 범위 `1~255`를 쓰고, 기존 종류 및 요구 레벨을 보존한다. 새 속성의 파티 종류와 플래그는 현재의 일반 미션에서 0으로 둔다. 현재 자료에서 627 전용 파티 유형의 원본 범위와 플래그 값은 확인되지 않았다. [GameServer 변환 코드](../npc627-server.js)

## 실기 패킷 검증

제공된 멀티 바이너리와 SHA-256이 같은 새 클라이언트 프로세스로 로컬 접속했다. DB·580 직렬화·627 읽기 결과에서 미션 ID, 종류, 요구 레벨 7건이 일치했고, 627의 새 범위는 모두 `1~255`였다. 퀘스트 NPC를 포함해 전체 레코드 8건을 읽었다. 같은 프로세스에서 `PcPlayEventLog → PqUpdatePlayEvent → PrUpdatePlayEvent`를 읽은 뒤 한국어 조작 안내와 일반 필드가 표시됐다. [서버 로그](compat-login.ndjson) · [클라이언트 로그](../mission-npc627-a-live/field-transport-client.ndjson) · [선릉역 화면](../mission-npc627-a-live/in-field.png)

별도로 `PcPartyMissionNpcState`는 627 읽기 함수 `0x00419D9E`에서 기존 위치 벡터 다음에 `u32`와 같은 상태 6바이트를 읽는다. 580 전송 함수 `0x00422EA0`은 위치 벡터에서 레코드를 끝낸다. 이 차이는 일반 `PcAddNpc` 변환과 별개의 구현 항목이다.

## 대화 검증에서 확인한 위치 경로

미션 1의 재생성 좌표를 기준으로 로컬 테스트 캐릭터의 위치를 잠시 바꿨다. 새 GameServer에서 627의 `CharacterInfo`는 필드 32896과 `(-43.3951, 7.498426, 22.53948)`을 읽었다. 입장 요청에는 같은 XYZ와 627이 계산한 필드 32895가 들어갔다. 그 뒤 화면에는 기존 도로 시점이 표시됐고, Enter 키는 NPC 대화 대신 일반 채팅 입력을 열었다. `MqTalkNpc`와 미션 시작 요청은 관측되지 않았다. 차량에 적용된 최종 좌표는 이 시험으로 확인하지 못했다. [캐릭터 정보와 입장 요청](../mission-npc627-dialog-live/field-transport-client-spawn.ndjson) · [Enter 입력 결과](../mission-npc627-dialog-live/mission-talk.png)

후속 계측에서 입장 요청 1.225초 뒤 627의 월드 좌표가 `(-6.0000, 5.5000, 21.6845)`로 바뀌는 것을 확인했다. 서버가 보내는 미션 1 NPC는 `(-46.3951, 7.4984, 21.7895)`에 그대로 있었다. [차량 스폰과 소켓 추적](../npc-transform627-live/RESULT.md)

정적 분석에서 627 `0x00A92E73`은 입장 요청을 만든 뒤 `0x00A938B9`에서 좌표를 다시 읽고 `0x004F04B5`에 초기 위치를 넣는다. 해당 호출에서 XYZ를 별도로 볼 수 있게 `--spawn-only` 추적을 보강했다. 두 클라이언트 실행이 정상 종료했고, 테스트용 DB 위치를 복원했다. 원본 `DataSub` 20개와 테스트 복사본 캐시는 실행 전후 해시가 일치했다. [좌표 복원 기록](position-fixture-restored.json)
