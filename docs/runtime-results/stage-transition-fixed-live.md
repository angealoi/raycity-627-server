# 627 필드와 마을 전환 패킷 검증

## 기본 실행의 마을 이동

627 복사본의 한글레이서로 선릉역 사거리에 들어갔다. 마을로 메뉴와 코엑스 마을 확인을 선택한 뒤 마을 화면이 열렸다. 627은 두 장면에서 각각 FieldGameStage와 TownGameStage를 보냈다. GameServer에서는 초기 FieldGameStage 본문 읽기가 한 번 기록됐지만 PqChangeStage 처리기는 실행되지 않았다. 이후 약 112초가 지난 마을 화면에서 클라이언트가 0xC0000005로 종료됐다. 이 종료의 호출 위치는 확보하지 못했다. 서버는 시험을 정리할 때까지 유지됐다. [마을 선택](../kr-stage-transition-client/town-prompt.png) · [마을 화면](../kr-stage-transition-client/town-arrived.png) · [기본 실행 기록](../kr-stage-transition-client/client-evidence.json)

## PqChangeStage 형식과 처리 검증

627 직렬화 0x00430645는 길이를 가진 UTF-16 문자열 세 개를 쓴다. 580 역직렬화 0x0043B630은 두 개를 읽는다. 580 수신 검사 0x00761AE0은 본문이 남으면 처리기 실행 전에 패킷을 버리고 길이 불일치를 기록한다. 양쪽 기존 로그에서 그 동작을 확인했다.

627 버전에 한해 세 문자열의 길이와 전체 경계를 확인한 뒤 580 판독기에 공통 두 문자열을 전달하는 어댑터를 추가했다. 시험 요청 두 건은 각각 104바이트에서 36바이트가 됐다. 두 건 모두 서버의 PqChangeStage 처리기 0x005B0BD0과 PcChangeStage 직렬화에 도달했고 627이 대응 응답을 읽었다. 세 번째 값의 내용은 시험 로그에 기록하지 않았다. 한국어 문자열이 포함된 정상 본문이 그대로 유지되고 불완전한 길이·누락·여분이 거부되는 것을 별도 테스트에서 확인했다. [서버 어댑터 로그](compat-login.ndjson) · [처리기 추적](game-login-trace.ndjson) · [클라이언트 수신 추적](../kr-stage-fixed-client/stock-client-trace.ndjson)

## 이후 필드 입장 응답과 현재 적용 범위

장면 응답 뒤 627이 PqEnterField를 보냈다. 580이 PrEnterField를 보내고 627이 역직렬화를 완료했다. 같은 응답의 세 u32는 양쪽에서 0, 1, 32896으로 일치했다. 두 번의 재현에서 필드 입장 응답 뒤 클라이언트가 로그인 화면으로 돌아왔다. 주요 TCP 연결이 끊긴 뒤 CenterServer 로그아웃 통지가 기록됐다. 실험 중 네이티브 클라이언트 관찰기에 접근 위반은 기록되지 않았고 GameServer 프로세스는 유지됐다. 현재 단서만으로 이 응답의 의미나 뒤따르는 패킷 중 어느 것이 연결 종료를 유발했는지는 확정할 수 없다. [서버 필드 응답](field-entry-server.ndjson) · [클라이언트 필드 응답](../kr-stage-fixed-client/field-entry-client.ndjson) · [로그인 화면 복귀](../kr-stage-fixed-client/retry-in-field.png)

PqChangeStage 어댑터는 --stage-compat 시험 옵션에 연결했다. 기본 모드에서는 기존 장면 처리 경로를 사용하며, 기존 로그인·캐릭터 생성 어댑터는 계속 등록된다. 두 설정의 등록 차이를 검사했고 이전 필드 경로를 실험 모드로 덮어쓰지 않았다. 마을 너머 차고 진입과 필드 복귀는 이번 시험에서 검증되지 않았다.

## 마지막 마을 저장

580과 627의 PqSetLastTown 본문은 u16이다. 580 처리기 0x0057BE20은 마을 코드 범위를 검사하고 SetCharacterLastTown을 호출한다. 복원 LocalDB에서 그 프로시저와 StartPos_TownCode 필드가 확인됐고 테스트 캐릭터의 마을 값은 4097이었다. 이미 선택된 코엑스 마을로 이동한 이번 시험에서는 새 PqSetLastTown 요청이 기록되지 않았다. 다른 마을 선택과 재접속 후 저장 확인은 남아 있다. [마을 패킷 추적](town-packet-trace.ndjson)

re_tools 증거는 627 장면 직렬화 ev_53471a2445ef12f04f8772a274cddf916b6fcce562e60a238ca057c49757fb1b, 580 판독기 및 처리기 ev_f11fe9dfa936c7ee3ce08b40b1ebc124e6836bae0f46cca3195d755772c04099, 580 길이 검사 ev_1b3a1f57112639c2388f7dfbbf585a106eda3c1a63332e367d02354dafc43fec, 마을 저장 RPC ev_cdede29aa47d62cd33c9cfc0d162d9bcca31a7adf586b890a097afb86b9e0931에서 확인할 수 있다.

원본 DataSub 20개와 보존 대상 테스트 캐시의 해시가 유지됐다. 테스트 클라이언트와 서버, 격리용 방화벽 규칙을 정리했다. Computer-use 도구와 스킬은 사용하지 않았다. [종합 검증](verified-stage-transition.json)
