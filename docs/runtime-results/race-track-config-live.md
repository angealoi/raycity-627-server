# 627 레이싱 방 설정과 한국판 트랙 검증

## 트랙 선택과 방 정보 갱신

선릉역 사거리에서 레이싱 대기방에 들어가 한국판 트랙 시험 방을 만들었다. 627 클라이언트가 보낸 PqUpdateRaceTrack 본문의 u32와 u8이 580 RaceAgent에서 같은 값으로 읽혔다.

| 선택 | 클라이언트 전송 | RaceAgent 수신 |
| --- | --- | --- |
| 압구정동 코스 | 1, 0 | 1, 0 |
| 남부순환-강남대로 | 6, 0 | 6, 0 |
| 신규 트랙 랜덤 | 16387, 0 | 16387, 0 |

세 선택에서 PcRefreshRaceInfo 응답을 클라이언트가 읽었고 미리보기가 갱신됐다. RaceAgent는 각 선택 뒤 PqUpdateLapCount도 읽었다. 방 제목을 한강 트랙 시험으로 바꾸고 단체전을 선택하자 PqUpdateRaceInfo 요청과 PcRefreshRaceInfo 응답이 기록됐고, 서버 응답을 받은 화면에 바뀐 제목과 옐로우 팀·블루 팀 슬롯이 표시됐다. 방 생성과 네 번의 변경을 합해 PcRefreshRaceInfo의 발신·수신이 각각 다섯 번이다. [압구정동 코스](../kr-track-config-client/track-apgujeong.png) · [남부순환-강남대로](../kr-track-config-client/track-nambusunhwan.png) · [신규 트랙 랜덤](../kr-track-config-client/track-new-random.png) · [이름·단체전 변경](../kr-track-config-client/room-settings-confirmed.png) · [패킷 검증](verified-track-results.json)

re_tools에서 PqUpdateRaceTrack 627 직렬화 0x0047349F와 580 역직렬화 0x004CE6F0을 확인했다. PqUpdateRaceInfo의 양쪽은 패킷 객체 +20의 중첩 설정과 +84의 UTF-16 문자열을 사용한다. PcRefreshRaceInfo는 선두 u32 뒤 같은 중첩 설정과 UTF-16 문자열을 사용한다. 중첩 설정에는 문자열 목록의 u8 개수와 조건부 객체의 존재를 나타내는 u8이 있다. 방 변경 화면에서 사용한 본문 조합을 실기로 검증했다. 조건부 객체와 다른 트랙 옵션을 가진 실행은 별도 범위다. 증거 ID는 580 요청 ev_32c4b69db7eb7e8693c7c49673f4a7fe877623353b7b59474ebb262b0b5aa810, 627 요청·응답 ev_c02ad52df4671cc0bd88375fa8a3be91016921f0052b4564b071f88c57480dd8, 627 중첩 설정 ev_130c38ec6d0d455ec1639c0aa7e3c4df692c2b1c7f665b348e7f5281ed53cdfd다. [서버 추적](race-lobby-trace.ndjson) · [클라이언트 추적](../kr-track-config-client/stock-client-trace.ndjson)

## 한국판 트랙 메타데이터

서버 복사본의 track@kr.xml을 627 원본 track.jmd와 대조했다. 23·25·27번의 released를 200808에서 200803으로 맞췄고, 25번의 velocity를 250으로 채웠다. 기존 590 경로의 파일명 표기는 유지했다. 수정본을 다시 설치해도 파일 해시가 같았다. [적용된 값과 파일 해시](../race-track-metadata-loader/race-kr-files.json)

580 RaceAgent의 트랙 파서 0x0040CEB0에서 실제 로드 값을 기록했다. 세 트랙에 released 200803이 들어갔고 25번의 velocity는 250이 됐다. 트랙 초기화 반환값은 1이었다. 변경 이후 전체 서버 7종을 다시 시작했고 모두 80초 이상 실행 중임을 확인했다. 앞 단락의 실기 패킷 시험은 메타데이터 변경 전 전체 서버에서 했다. 변경 뒤에는 파서 값과 서버 기동을 검증했다. [트랙 파서 로그](../race-track-metadata-loader/race-files.ndjson) · [전체 서비스 상태](../race-track-metadata-full/all-services-observed.json) · [트랙별 대조](../race-track-metadata-loader/race-627-track-comparison.json)

627 기본 목록에 없는 590 트랙 ID 73개와 연결된 경로 파일은 모두 627 아카이브 안에 있다. 이 ID들은 590 서버에서 숨김으로 표시되지 않으므로, 실제 경기 시작에서 랜덤 선택이 반환하는 ID와 627의 처리 여부를 추가로 확인해야 한다. 이번 방에는 레이서 한 명만 있어 실제 경기 시작은 검증하지 못했다.

원본 DataSub 20개 및 기존 테스트 캐시 해시가 유지됐다. 시험용 클라이언트, 서버 프로세스, 방화벽 규칙을 정리했다. Computer-use 도구와 스킬은 사용하지 않았다. [검증 결과](verified-track-results.json)
