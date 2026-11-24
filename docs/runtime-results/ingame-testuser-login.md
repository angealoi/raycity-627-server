# 627 채널 선택과 로그인 화면 검증

- 실행 인수와 채널 설정을 적용한 테스트 복사본에서 로컬 채널 목록이 표시됐다. `일반-1`의 `접속하기`를 선택하자 아이디와 비밀번호를 넣는 로그인 화면이 열렸다. [채널 목록](channel-live.png) · [로그인 화면](channel-clicked.png)
- 별도 TCP 확인에서 로컬 580 GameServer `172.17.208.1:2180`은 `PcFirstAccept`를 보냈다. 복사본에서 로그인 화면이 표시될 때까지 GameServer로 향하는 소켓은 관찰되지 않았다. 캐릭터 선택과 필드 입장 단계에 도달하지 않았다. [클라이언트 실행·TCP 로그](client-evidence.json) · [580 서버 로그](server-evidence.json)
- 복원한 `GlobalAccount.dbo.RC_Account` 2,506행 가운데 `EmailID='testuser'` 행은 0개였다. 같은 DB의 `dbo.Login`은 AccountID 등을 인수로 받지만 정의가 빈 본문이며, 580에 호출 경로가 있는 `dbo.AddAccount`는 복원 DB에 없었다. 계정 조회 결과가 위 로그인 화면을 열었다는 증거는 없다.
- 원본과 기존 복사본, 이번 테스트 복사본의 `DataSub/data*.0m` 각 20개는 실행 전후 SHA-256이 일치했다. 이번 테스트에서는 Windows 프로그램에서 게임 창에 접속 버튼 메시지를 보냈고 computer-use 스킬은 사용하지 않았다.
