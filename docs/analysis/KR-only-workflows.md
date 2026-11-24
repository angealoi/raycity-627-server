# 627 한국판 전용 패킷과 서버 구현 근거

627의 원본 복원 PE와 580의 배포 바이너리를 대조했다. 비교한 580 등록부에 없는 627 이름 [57개](static-audit/627-only-workflows/packets.csv)의 opcode는 580 등록 opcode와도 겹치지 않았다. 52개에서 등록부 밖 참조, 34개에서 명시적 콜백, 14개에서 opcode 비교 분기, 15개에서 클라이언트 송신 큐 또는 경로에 패킷을 넘기는 지점을 확인했다. 집계는 서로 겹친다. 등록부 밖 참조를 찾지 못한 5개도 읽기·쓰기 루틴은 인덱싱했다. [전체 57개 상세](static-audit/627-only-workflows/packets.json) · [직렬화 헬퍼와 조건](static-audit/627-only-workflows/serializers.json) · [집계](static-audit/627-only-workflows/manifest.json) · [re_tools 증거](static-audit/re-tools-627-only.json)

표의 580 DB 계약은 실제 저장 프로시저 호출을 확인한 기존 기능이다. 627에서 어떤 DB를 썼는지, 플레이 결과를 검증하고 보상을 확정하는 규칙은 627 서버나 해당 기능의 실행 증거가 필요하다. 패킷의 방향은 이름 접두사와 별도로 생성·수신 근거를 확인했다. 예를 들어 `PcShutdownClose`는 클라이언트가 보내며, `PqCheckTitle`은 클라이언트 처리기에 바인딩된다. [관련 580 DB 계약과 인자](static-audit/627-only-workflows/580-db-related.json)

## 싱글 플레이 8개

| 단계 | 627 요청과 수신 후의 상태 | 확인한 함수 |
| --- | --- | --- |
| 시작 | `PqPlayAloneStart`가 32비트 값, 8바이트 필드, 고정 숫자와 개수가 붙는 `u16/u32` 레코드를 보낸다. `PrPlayAloneStart`의 본문은 `u32 결과, u16, u32`다. 결과 0에서 세 번째 값을 로컬 상태에 저장하고 두 번째 값으로 활성 상태에 진입한다. | 요청 `0x008C05DB`, 응답 `0x00D3463C`, 상태 변경 `0x00D32C42` |
| 보스 타격 | `PqHitPlayAloneBoss`는 시작 응답이 저장했거나 직전 타격 응답이 갱신한 값을 문자열 구성에 넣는다. `PrHitPlayAloneBoss`는 `u32,u16,u32,u8,u8,u32`를 읽고 마지막 32비트 값을 다음 요청의 상태로 저장한다. 두 바이트와 타격 결과에 따라 표시와 이펙트를 분기한다. | 요청 `0x00D3452C`, 응답 `0x00D349EB` |
| 아이템 획득 | `PqPlayAlonePickItem`을 만들고 송신 큐로 전달한다. `PrPlayAlonePickItem`은 `u32, u32 개수, u32 항목 N개, u8`을 읽는다. 수신 콜백이 각 항목에 같은 마지막 바이트를 넘긴다. | 요청 `0x00A98DFE`, 읽기 `0x004401C2`, 콜백 `0x00A9961D` |
| 중단 | 활성 상태에서 `PqPlayAloneStop`이 `u8` 하나를 보낸다. 인자가 0이면 로컬 종료 루틴도 호출한다. | `0x00D34C3A → 0x00D32C42` |
| 종료 통지 | `PcPlayAloneFinish` 콜백이 활성 여부를 확인하고 결과 및 목록을 UI로 넘긴 뒤 로컬 상태를 해제한다. 그 뒤 일부 양수 결과를 표시한다. | `0x00D34739` |

클라이언트 `0x00D326C9`와 `0x00D32C42`에서 `playalone_mov`를 읽는다. XML에는 그룹 **4개**, 타격 보너스 항목 **24개**, 추격 차량 **9개**, 기습 정의 **3개**가 있다. 본체와 추격 차량의 이동 객체 ID **13개** 모두 `mov.jmd/list.xml`의 `aiCarId`와 연결했다. 시간·타격 보너스·상한 등 클라이언트 설정 값을 그대로 보존했다. 580의 `GetMissionRewardTable`은 공용 미션 보상 초기화에서 읽히며, `AddMission`과 `SetMissionReward_Item`은 별도 기존 미션 경로에서 사용한다. 원본 서버가 이 설정의 보상 값을 그대로 적용했는지와 지급 확정 시점은 확인되지 않았다. [솔로 콘텐츠와 차량 연결 JSON](static-audit/627-only-workflows/client-content-definitions.json) · [580 DB 관련 계약](static-audit/627-only-workflows/580-db-related.json)

## 퀘스트 자동 완료 4개

- `PqQuestAutoCompletePointAdd` 요청 `0x007F5525`는 인벤토리 UI의 선택 레코드와 현재 대상 값을 복사해 송신한다. 읽기·쓰기는 `u32, 8바이트, 8바이트, u32`다. 두 8바이트 필드의 원본 DB 열 이름은 확인되지 않았다.
- `PcQuestAutoCompletePoint`는 `u8, u32`다. `0x005B505B`는 첫 값이 1 또는 2일 때 안내 메시지를 만들고, 두 번째 값을 캐릭터의 로컬 포인트 상태에 저장한 뒤 UI를 갱신한다.
- `0x00B5E36F`는 주어진 NPC의 퀘스트 후보에서 타입 5를 찾으면 후보 값과 NPC 요청 값을 `QqTalkNpcAutoComplete`의 두 `u32`에 채운다. 이 경로는 `0x00BCE048 → 0x0053F41D`로 연결된다. 후보가 없으면 일반 NPC 대화 루틴으로 간다.
- `QrTalkNpcAutoComplete`는 `0x00CB4531 → 0x00B6385D`에서 자동 완료 NPC 대화와 보상 화면에 쓰인다. 문자열 3개와 개수 기반 목록 3개, 후속 두 숫자를 읽는다. 목록 안의 조건부 객체는 각 타입의 직렬화에 따르며 항목 의미 전부는 확정되지 않았다.

580은 캐릭터용 `GetQuestList`, `SetQuestState`, `SetQuestReward_Item` 등을 호출한다. 정의용 `GetQuestList`의 별도 래퍼도 있다. 비교한 580 DB 목록에 자동 완료 포인트 전용 프로시저는 보이지 않았다. 호환 구현에서 결정해야 할 상태는 캐릭터의 포인트 잔액과 소비·완료·보상의 관계다. [퀘스트 DB 호출과 캐시](Database-seeds.md) · [퀘스트 자동 완료 UI](resources/extracted/Data/ui/missionquest.jmd/quest_info_autocomplete.xml)

## 플레이 이벤트와 보너스 캡슐 6개

로컬 호환 구현에서 새 클라이언트의 이벤트 ID 1 요청과 한국어 조작 안내, 재접속 시 두 캐릭터의 이력 수신을 각각 확인했다. [DB 구현 및 실기 검증](../runtime-627-headless-20261123-112708/play-event627-history-live/RESULT.md)

| 기능 | 확인한 627 흐름 | 확인한 580 범위 |
| --- | --- | --- |
| 플레이 이벤트 | `PcPlayEventLog`가 카운트가 붙은 32비트 값 두 개의 목록을 넘긴다. `0x005461A2`는 이 로그에 따라 로컬 이벤트를 평가한다. `PqUpdatePlayEvent`는 `0x00543C65`에서 `u32` 하나를 큐로 보내고, `PrUpdatePlayEvent`의 `u32`는 `0x00546574`에서 대기 항목을 찾는 데 쓰인다. | 로그인 이벤트 조회와 선물 처리는 580에 별도 존재한다. 627 플레이 이벤트 ID별 로그를 저장하는 동등한 호출은 확인되지 않았다. |
| 보너스 포인트 | `PcUpdateBonusPoint`의 본문은 `u8,u8,u16,u16,u16,u8`이다. `0x005B4D36`은 첫 바이트로 캐릭터 쪽 값을 갱신하고 마지막 바이트로 안내 분기를 고른다. | 627 포인트 적립 조건·상한·지속성은 확인되지 않았다. |
| 캡슐 선택과 결과 | `PqBonusCapsule`은 `u8,u32,u8,u32`다. UI 생성 `0x009CB223`에서 슬롯 선택과 상태 값을 채운다. `PrBonusCapsule`은 `u8,u32,u8,u32,u32`다. `0x00ABAA22 → 0x009CB406`에서 첫 바이트 0은 성공 처리다. 성공 시 후반 두 32비트 값을 아이템 ID 조회와 수량 표시·처리에 쓴다. | 공통 랜덤 캡슐은 `PqQueryRandomCapsule`, `PcRandomCapsuleResult`, `PcRandomCapsuleReward`와 `GetRandomCapsuleRewardList`, `SetCapsuleReward_Item` 등을 사용한다. 627 보너스 포인트의 적립·차감 및 보상 테이블은 이 호출들에서 확인되지 않았다. |

627 `0x005432E8`에서 `PlayEventList` 요소와 로그 콜백을 초기화한다. 배포 XML에는 이벤트 ID 1, 레벨 1–5, 로그인당 최대 1회 조건과 `helpkey` 동작이 있다. 문서에 주석으로 들어 있는 다른 이벤트 예시는 집계에서 제외했다. [배포 이벤트 XML](resources/extracted/Data/etc/playevent.jmd/playeventlist.xml)

## 레이스 매치·환불 7개

- `PcMatchCancelduetoTimeoverandNeedtoRefund`의 `u32,u32`를 수신한 함수 `0x00536372`는 두 값을 `0x00537D48`로 넘긴다. 후자는 진행 플래그가 없을 때 매치 조회에서 가져온 값 하나와 전달받은 둘로 `PqAskRefundFee`를 만들고 진행 플래그를 세운다. `PrAskRefundFee`의 `u32,u8`은 `0x00538268`에서 처리된다. 이 경로는 환불 요청과 응답 상태를 보여 주며 실제 금액 변경과 최초 비용의 저장 위치는 미확인이다.
- `PcRaceChooseMatchReward`는 `u32,u8,u32` 뒤 4×3개 바이트를 처리한다. `0x005590BA`가 옵션 배열과 관련 값을 로컬 보상 선택 상태에 보관한다. UI `0x00C0808A`는 선택 값 `u8`을 `PqRaceChooseMatchReward`로 보낸다. `0x0053CE4A → 0x00D042E3`에 넘기는 연결 라벨은 복원 PE `0x01082B8C`의 `race`다.
- `PcNotifyMatchComplete`와 `PcNotifyMatchCrRaceResult`는 직렬화까지 확보했다. 등록부 밖 참조는 확인되지 않았다.

580 RaceAgent에서 `SetRaceResult`, `SetClassRaceResult`, `GetTrackRankingTOP1000` 호출을 확인했다. 배포 `matchschedule.xml`과 `matchconfig.xml`은 580 매치 설정이다. 이 계약은 결과·랭킹·일정의 재사용 후보이며, 627 보상 옵션 생성과 환불 정산을 저장하는 호출은 확인되지 않았다. [580 매치 일정](../580server/RA/matchschedule.xml) · [627 보상 선택 UI](resources/extracted/Data/ui/racingresult.jmd/createchoosematchrewarddlg.lua)

## 필드 객체와 이동 16개

`0x006459DA`는 전용 타입 12개를 `0x00656F1C`로 등록하고 공통 처리기 `0x006575C7`로 연결한다. 개별 객체의 8바이트 키로 로컬 객체를 찾고 vtable 슬롯 `+116`에 패킷을 넘긴다. `GoPacketLump`의 처리기 `0x006577C9`는 안쪽 목록을 순회해 같은 함수로 넘긴다. `0x0066430B`와 `0x006D4DF4`의 타입별 비교에서 이동·교통·피해·차량 속성의 소비 위치를 확인했다.

580에도 `GoPacketLump`가 있다. GameServer `0x00415000 → 0x0044AA00`은 개수와 형식 객체를 읽으며, 627 `0x0044AA46 → 0x0047C444` 역시 개수에서 중첩 객체를 읽는다. 따라서 필드 구현 범위에는 공통 컨테이너 안쪽의 새 타입 등록, 객체 ID 수명, 상태 전이와 전달 경로가 포함된다. `PcNotifyMovDestroy`는 `0x00662285`가 생성·전달하는 `8바이트 + u8` 통지다. `GopcMovEvent_Spline`도 직접 생성 참조를 찾았다. `GopAlive`와 `PcMovTest`의 실행 지점은 미확인이다. [개별 필드 패킷과 콜백](static-audit/627-only-workflows/packets.csv)

580의 지역·도로·NPC·교통 관련 조회와 XML은 재사용 후보이다. 개별 이동 패킷 처리에서 필요한 영속 DB 행은 확인되지 않았다. [리소스와 교통 데이터](Resources.md)

## 미션 점수 3개와 PvE 순위 1개

`0x00C7938F`는 `McUpdateTime`을 `0x00C7CFFB`, `McTeamPoint`를 `0x00C852FB`, `McEatItemPoint`를 `0x00C85DDF`에 묶는다. 첫 패킷은 32비트 시간 값을 넘기고, 팀 점수는 `u8`로 팀 상태를 찾아 `u32`를 저장한다. 획득 통지는 위치·객체 상태·로컬 플레이어 비교를 거친다. 580에 `GetMissionRewardTable`과 기존 미션 상태·보상 호출은 있으나 한국판 점수 규칙이나 이벤트 상태 저장소는 확인되지 않았다.

`PcPveTeamRank`는 `0x0054BC77`에서 두 개의 목록을 별도 로컬 슬롯으로 복사하고 표시 콜백을 부른다. 읽기 `0x0046BACE`는 공통 32비트 필드 뒤 개수가 붙는 32비트 목록 두 개를 읽는다. 580의 트랙 순위 프로시저는 비교 대상이며 팀 PvE 순위를 저장하는 근거는 없다. [미션·PvE DB 비교](static-audit/627-only-workflows/580-db-related.json)

## 레이스 방 3개

`RoomGame` 생성자 `0x0056D477`에 세 수신 콜백이 있다. `PcGameRoomAddRmObject`의 `0x0056EE61`은 버퍼에서 룸 객체를 복원하고 ID로 등록한다. `PcGameRoomMessageRmObject`의 `0x0056EEF4`는 같은 ID의 객체를 먼저 찾은 뒤 본문이 있을 때 메시지를 전달한다. 읽기 형식은 공통 `u32`, 객체 ID `u32`, 길이가 붙은 버퍼다. `PcRoomIncreaseSp`는 `u32` 하나를 받아 SP 관련 상태를 갱신한다. 580은 이미 레이스 결과를 기록한다. 이 세 패킷의 직접 근거는 레이스 방과 세션 안의 상태에 있다. [레이스 방 직렬화와 콜백](static-audit/627-only-workflows/packets.csv)

## 차량 강화와 룬 3개

`PqCarUpgradeChange`와 `PqUndoCarUpgrade`는 각각 `0x0078434C`, `0x0077FF2B`에서 큐에 전달된다. 읽기·쓰기 슬롯은 한국판 공통 무동작 함수에 연결되므로 패킷 본문이 비어 있다. 이에 대응하는 선택과 되돌리기의 대상은 앞선 강화 세션에서 유지해야 하며 627 원본 서버의 확정·취소 규칙은 확인되지 않았다. 공통으로 존재하는 `PqCarUpgrade`의 580 처리기 `0x005B7CC0`은 차량과 다음 단계, 비용, 아이템 사용을 평가한다. 580의 `SetCarLevelInfo`, `SetItemUsing`, `GetCarInfo`와 배포 `CarUpgradeInfo.xml`이 관련 계약이다.

`PqRemoveRuneItem`은 인벤토리 UI `0x009316D8`에서 대상 슬롯의 값을 복사하고 큐에 넣는다. 관찰한 본문은 `u32, 8바이트, 8바이트, u32`다. 580의 `GetRuneOptionHave`, `GetRuneOptionGroupHave`는 룬 옵션 정의를 읽고 `SetItemConversion`은 일반 아이템 변환에 쓰인다. 제거 시 기존 룬·슬롯·비용·결과가 어떻게 바뀌는지는 확인되지 않았다. [580 강화 XML](../580server/GS/CarUpgradeInfo.xml) · [580 차량·아이템 DB 계약](static-audit/627-only-workflows/580-db-related.json)

## 세션과 UI 6개

| 패킷 | 확인한 사용 방향과 동작 |
| --- | --- |
| `PcShutdownClose` | 클라이언트 `0x0059BB9E`에서 생성해 큐에 보낸다. 본문은 비어 있다. |
| `PcShutdownEvent` | 클라이언트 콜백 `0x005B44A9`에서 받는다. 길이 붙은 바이트 문자열, UTF-16 문자열, `u8`을 읽으며 마지막 값에 맞춰 안내 처리한다. |
| `PcUpdateTimeChange` | 클라이언트 `0x00573AB4`는 현재와 다른 `1..4`를 받아 `PrUserLogin` 성공 응답의 추가 바이트와 같은 전역 `0x01190F60`과 환경 적용 함수 `0x00607073`을 갱신한다. 전송 시각 정책은 확인되지 않았다. [초기값과 시간대 코드](Implementation-readiness.md#로그인과-시간대-동기화) |
| `PqCheckTitle` | `0x0059A0BF`가 클라이언트 처리기 `0x005ABEA9`를 등록한다. 이 함수는 목록을 로컬 자료에 복사하고 콜백을 실행한다. 제목 목록을 최초로 보내는 서버 조건은 미확인이다. |
| `PrResetSocket` | `0x00ABAA22`의 opcode 분기에서 `u32`를 검사하고 강화 UI의 성공·오류 경로로 넘긴다. 이 처리기에서 소켓을 재설정하는 동작은 확인되지 않았다. |
| `PqCrashEvent` | 입출력 함수만 확인했다. 580의 `AddCrashDump`와 `SetCrashDump`는 기존 진단 DB 계약이다. 이 메시지와의 직접 연결은 확인되지 않았다. |

## 커버리지와 구현 전 남은 확인

57개 전부 읽기·쓰기 루틴이 있으며 중복을 접은 방향별 루트는 106개다. 자동 목록의 폭·분기 개요는 IDA에 보이는 경로다. 반환 레지스터를 통해 반환된 스트림이나 인자 누락 때문에 개요에서 빠지는 필드는 본문이 비어 있다고 해석할 수 없다. 예를 들어 `PcUpdateBonusPoint`, `PcShutdownEvent`, `PrPlayAlonePickItem`의 끝 필드를 개별 코드로 확인해 `manually_checked_wire_body`에 반영했다.

등록부 밖 참조를 찾지 못한 다섯 이름은 `GopAlive`, `PcMovTest`, `PcNotifyMatchComplete`, `PcNotifyMatchCrRaceResult`, `PqCrashEvent`다. 복원 PE의 실행 섹션에서 opcode 전역 주소, RTTI 주소, vtable 주소를 각각 32비트 값으로도 대조했다. 참조는 각 타입의 등록 스텁과 생성자 범위에 있었다. `re_tools`의 opcode 전역 xref도 각각 등록 스텁 한 곳을 가리켰다. 간접 호출을 통한 사용 여부, 원본 서버의 보상 공식, 정산 시점과 저장 구조는 남아 있다. [다섯 타입의 PE 피연산자 위치](static-audit/627-only-workflows/registration-only-absolute-references.json) · [re_tools xref 증거](static-audit/re-tools-627-only.json) · [다시 생성하는 스크립트](tools/index_627_only_workflows.py)
