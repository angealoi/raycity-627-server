# native627 7차 실기 검증 (2026-11-25 07:56-08:30): 런처 기동 + 레벨업 수정

판정: **런처로 서버 7종을 띄워 로그인·필드·레이스·경매·채팅·선물까지 실기 통과. 레벨업 강제 종료(F1)는 수정 확인**(3회 연속 레벨업 1→6→12→19 세션 유지, 새 캐릭터도 통과, 재로그인 후 값 유지). KR 전용 캐시 선물 통과, 26921 구매 통과(칸이 비어 있어야 함). 미실시/미검증은 표에 이유와 함께 적었다(미션 MrSuccess, NPC 퀘스트, 보상 선택 꺼진 방, 룬 제거, MA 치트, 매치, AA 칸 42–47 차량, OS 시계, Ctrl+C 와 창 닫기 직접 시험).

표기: 실기 = 627 클라이언트로 직접 봄(서버 프로세스 Frida 0, 클라이언트 쪽 Frida 만). 화면 = D3D9 백버퍼 덤프(`verify-20261125\shots\s7-*.png`).

## 판정표

| # | 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- | --- |
| A1 | `--check` | 실기 | 통과 | `rc627server.exe --check` → 오류 0, 경고 0, 종료 0 (ini 는 sample 복사 + `root=..\..\..\server`) |
| A2 | 런처 기동·7종 순서·상태표·`--status` | 실기 | 통과 | `native627\dist\launcher\log\rc627_launcher.log`(복사본 `native-stage7-live-1\launcher-run1.log`): 07:56:00.515 CenterServer → 07:56:00.921 준비 → 6종 → **GameServer 07:56:06.654 준비 + 첫 패킷 확인, 기동 완료 6.4초**(`ready_timeout=90` 안). `--status` 종료 코드 0, SQL 중계 PID = 런처. 7종 DLL 로그 `rc627gs ready: 101 patches`, `ra 23`, `ta 11`, `ma 8`, `ca 7`. 새 `.dmp` 0(8→8). GS `0xC0000409` 없음 |
| A3 | 내장 SQL 중계로 서버 DB 접속 | 실기 | 통과 | GS `rc627_gs.log` `db: connected … tcp:127.0.0.1,14330 … the database is reachable`; GS `db_0002.log` 당일 `Execute failed` 0; 중계 상태 "세션 31, 열림 23, 실패 0"(기동 직후), 87 세션 뒤에도 실패 0 |
| A4 | 클라이언트 로그인 2계정 + 필드 | 실기+화면 | 통과 | testuser(12579)·testuserkr(12585) 07:57 로그인, 필드 입장, 약 14분(레이스 포함) detached false; 필드 홀드 180초 추가 후 detached false·오류 0(`native-stage7-d6\cmd01.out`) |
| A5 | RaceAgent 강제 종료, `on_exit=stop` | 실기 | 통과 | 08:20:36 `taskkill` → 로그 `[종료] RaceAgent (PID 18336): 강제 종료됨(TerminateProcess 코드 1) 0x00000001`, DLL 마지막 로그 줄 `race_exp: race #4 …` 표시, 나머지 6종 종료, `rc627server 종료(코드 4)`, 잔류 프로세스 0 (`launcher-run1.log` 끝부분) |
| A6 | 같은 상황 `on_exit=restart` | 실기 | 통과 | 08:21:08 RA 종료 → `5초 뒤 전체를 다시 기동합니다(재시작 1/3)` → 08:21:20.639 기동 완료, 새 PID 7종 `--status` 준비됨. 재시작 뒤 클라이언트 로그인·필드 통과(`native-stage7-d8\cmd01.out`, ready 47.8) |
| A7 | 종료 3종: `--stop` / stop 파일 | 실기 | 통과 | `--stop`: "런처가 종료됐습니다", 종료 0, 잔류 0(`launcher-run2.log`). `touch stop`: 8초 안 종료(코드 0), stop 파일 소멸, 잔류 0(`launcher-run3.log`) |
| A8 | Ctrl+C / 창 닫기 | 부분 | **미검증(Ctrl+C), 미실시(창 닫기)** | 내 파이썬(`s7ctrlc.py`)이 새 콘솔의 런처에 `GenerateConsoleCtrlEvent(CTRL_C)` 를 보냈으나 런처가 30초 안 끝나지 않음. 이 환경(백그라운드 셸 자식)에서 Ctrl+C 가 무시 상태로 상속됐을 가능성이 있어 런처 결함으로 단정 못함(추론). 같은 콘솔에 `CTRL_BREAK_EVENT` 를 보내자 정상 종료(코드 0, 잔류 0, `s7ctrlc2.py`). 창 닫기는 콘솔 창 핸들이 없어 못 함 |
| A9 | `--account add nativetest2 <pw>` + 로그인 | 실기 | 통과 | `--dry-run` 통과 뒤 실제 추가 → "계정을 만들었습니다: nativetest2 (AccountID 42596)". 그 계정으로 로그인 → PqNewCharacter → `PrNewCharacter`(`native-stage7-newchar`), 다음 실행에서 캐릭터 12690 으로 필드 입장·레이스 완주(`native-stage7-d3`). 비밀번호는 `verify-20261125\s7\cred-nativetest2\local-login-password.txt` |
| B1 | 레벨 1 → 완주 → 레벨업 → 세션 유지 | 실기+화면+DB | **통과** | `native-stage7-d1\cmd01.out`: 12579·12585 레벨 1→6, `PcUpdateExp`(레벨 6)·`PcUpdateInventory` 수신 뒤 detached false 두 클라 모두, 화면 `s7-after-race1-a.png`("User Level Up!!", 레벨 6). 서버: `ForcedLogOut` 당일 줄 0, `SetMaxInventorySize Execution Failed` 새 줄 0(마지막은 stage6 07:37) |
| B2 | 연속 레벨업 | 실기+DB | 통과 | 같은 세션에서 연속 2회 더 완주: 6→12(08:01:25), 12→19/18(08:03:22), 매번 detached false(`cmd03.out`, `cmd04.out`). GS `rc627_gs.log` `cash: character 12579 reached level 19` |
| B3 | 재로그인 후 레벨·경험치 유지 | 실기+화면+DB | 통과 | 재로그인(`native-stage7-d2`): DB 12579 = 19/1908, 화면 `s7-relogin-a.png` 레벨 아이콘 19, 경험치 8.08%, 차량 레벨 34 |
| B4 | 새 캐릭터 레벨업 | 실기+DB | 통과 | 12690(nativetest2)로 완주 → 6/636, detached false(`native-stage7-d3\cmd01.out`). 유형 10 행 43921(`AddCharacter` 가 생성) |
| B5 | 유형 10 인벤토리의 클라이언트 UI | 화면 | **미확인** | 인벤토리 창(`s7-inventory-a.png`: 메뉴 → 인벤토리, 물품창 30칸 + 창고1–5 탭)에는 유형 10 이 별도 항목으로 보이지 않았다. 창의 30칸이 차 인벤토리(유형 2)인지 유형 10 인지는 구분 못 했다. 오류 팝업 없음 |
| C1 | KR 전용 캐시 차 선물 5267 | 실기+DB | **통과** | `native-stage7-d4\cmd01.out` G1: `PrGiftCar 0`, 캐시 100000→95500(`RAY_CashLog` 63 -4500), 선물 행 119(`RC627_StockGift`) |
| C2 | KR 전용 캐시 아이템 선물 25092 | 실기+DB | **통과** | G2: `PrGiftStock 0`, 캐시 -3600(로그 64), 행 120. G3 없는 상품 `PrGiftStock 2`, G4 게임머니 1404 `PcGiftPending`→`PcGiftConfirm`→`PrGiftStock 0`, G5 잔액 부족 `6`, G6 다음 선물 `0`(로그 65) |
| C3 | 받는 쪽 수령(PqAcceptGift) | – | 미실시 | 요청 배치(GiftDefID 등) 미확정 |
| C4 | RP 상품 26921 구매 | 실기+DB | **통과(조건 있음)** | RP 20000(로그인 전 DB 설정). 차고 칸 0 이 **점유(20099)된 채** `cell 0` 으로 구매 → `PrBuyStock 0x160001`(`native-stage7-d5\cmd01.out`). 같은 세션에서 **빈 칸 1** 로 → `PrBuyStock 0`, RP 20000→12500(-7500), 아이템 20752 가 칸 1(행 1273061)(`cmd02.out`). 6차의 실패는 RP 부족이라는 판정과 모순 없음. 또 하나의 실패 원인: 목적 칸이 점유되면 0x16(추론: `BuyRpItem` 의 Result≠0) |
| F1 | 필드 3분, 채팅, 경매, 캡슐 창, 럭키 스팟 | 실기+화면 | 통과 | 채팅 4/4 submitted·received·display true(`native-stage7-chat\multiplayer-verification.json`, 귓속말 포함, 예상 외 TCP 0). 경매 `native-stage7-auc\auction-live-result.json`: 등록 listing 61 result 0, 구매 result 0, 잔액 [1700,20000], 수익 메일 8800. 캡슐 창 `s7-bonus-capsule-dialog.png`("캡슐 점수 : 0"). `PcAddLuckySpot` 양 클라 수신(`native-stage7-d6\cmd01.out`) |
| D1 | 장착·해제 요청(PqMoveInventoryItem, 칸 42–47) | 실기+DB | **통과** | 12669. 레이아웃 `+20 vec<u64>, +32 from, +36 slot, +40 item, +44 vec<u8>, +56 to, +60 slot, +64 target, +68 flag, +72 token`. 해제(칸 42 → 차고 칸 2): `PrMoveInventoryItem` 결과 1, `PcUpdateInventory` 2회, DB 1273050 이 41337/42 → 100001994/2. 장착(serial 1273050): 결과 1, DB 복귀(`native-stage7-d7\cmd01.out`), 연결 유지 |
| D2 | AA 칸 42–47 장착 차 모터쇼 조회 | 실기 | **미검증** | AA 연결(0x118e408)로 `PqMotorShowQueryExt`(칸 0, 42–47 채움)과 대조(칸 0 만)를 송신(`tx result 1`, `native-stage7-d7\cmd03.out`) 했으나 둘 다 응답 없음, AA 로그에 `length mismatch`도 처리 흔적도 없음. 요청이 처리되는 조건을 몰라 결론 없음. 경매 등록·구매 자체는 F1 로 통과 |
| D3 | 미션 수락→달성→MrSuccess / NPC 퀘스트 | – | 미실시 | 주행·거리 검증 입력을 만드는 경로를 이번에도 못 만듦 |
| D4 | 보상 선택 꺼진 방 | – | 미실시 | 방 생성 함수 `0x55E49D` 의 마지막 5개 인자 중 방+470 에 대응하는 값을 모름(IDA 확인 안 함) |
| D5 | 룬 제거, MA 치트 차단, 매치 참가 | – | 미실시 | 하니스 경로·재료 없음(MA 에 PqCheatCode 보낼 경로 없음) |
| E | OS 시계 불변 | – | 미실시 | 이 세션은 관리자가 아니다(`net session` 종료 2) |

## 새로 알게 된 것·결함 후보
1. (런처, 추론) Ctrl+C 직접 시험 실패는 환경 상속일 수 있어 결함 확정 아님. 호출자가 실제 콘솔에서 한 번 눌러 볼 것.
2. 레벨업 캐시 보너스가 계속 붙는다(`RAY_CashLog` GRANT:2; 레벨 6 +2000, 12 +5700, 19 +11200). 의도된 규칙인지 미확인. 이 보너스로 계정 42577·42596 에 `RAY_CashBalance` 행이 새로 생김.
3. 26921 류(RP 상품)는 목적 칸이 점유돼 있으면 `0x160001` 로 거절된다 — 클라이언트가 항상 빈 칸을 지정하는지는 미확인.
4. 클라이언트 `Raycity` 창에 PostMessage 마우스 클릭이 먹힌다(인벤토리 열기에 사용).
5. 하니스: 런처는 `server-readiness.json` 을 만들지 않아 `native-stage7-live-1\server-readiness.json`(GS 포트 파일)을 직접 만들어 줬다. 재시작 뒤 GS PID 는 낡았지만 하니스는 포트만 쓴다.

## 실행 명령 (Git Bash, `. verify-20261125\env3.sh`)
```
rc627server.exe --check
rc627server.exe                       (nohup, 출력 native-stage7-live-1\launcher.out)
rc627server.exe --status ; --stop ; --account add nativetest2 <pw> [--dry-run]
python verify-20261125\d6.py native-stage7-live-1 native-stage7-d1 --race-scn   # cmd01 race1, cmd03/04 연속 완주
python verify-20261125\d6.py … native-stage7-d2 --one --race-scn                  # 재로그인
python verify-20261125\s7newchar.py native-stage7-live-1 native-stage7-newchar    # nativetest2 캐릭터 생성
D5_A=nativetest2 python verify-20261125\d7.py … native-stage7-d3 --race-scn       # 새 캐릭터 완주
python verify-20261125\d6.py … native-stage7-d4 --race-scn                        # 선물(gift.py 사본)
D8_CHAR=12669:NatTest1 D5_A=nativetest1 python verify-20261125\d8.py … native-stage7-d5 --one --race-scn   # 26921
python verify-20261125\nrun.py --mod verify-live-multiplayer … native-stage7-chat --chat
AUC=12,10000,300,1200 python verify-20261125\nrun.py verify-20261124\auction-live.py … native-stage7-auc
python verify-20261125\d6.py … native-stage7-d6 --race-scn                        # 캡슐·럭키 스팟·필드 홀드
D8_CHAR=12669:NatTest1 D5_A=nativetest1 python verify-20261125\d8.py … native-stage7-d7 --one --race-scn   # 장착·해제, AA
python verify-20261125\s7ctrlc.py ; s7ctrlc2.py <pid> 1
```
새 스크립트(모두 `verify-20261125\`): `d7.py`, `d8.py`, `s7newchar.py`, `s7ctrlc.py`, `s7ctrlc2.py`, `s7cmds\race1.py`, `s7cmds\race-newchar.py`. 시험 폴더는 `native-stage7-live-1`, `-d1`…`-d8`, `-chat`, `-auc`, `-newchar`(`native-stage7-d5-failed-start` 는 하니스 선택 실패 흔적).

## 화면 캡처 (`verify-20261125\shots\`)
`s7-race1-result-a0..a3.png`·`b0..b3`(보상 선택), `s7-after-race1-a/b.png`(레벨 6), `s7-race2-*`, `s7-race3-*`, `s7-newchar-race-*`, `s7-menu-click-a.png`, `s7-inventory-a.png`, `s7-relogin-a.png`(레벨 19), `s7-bonus-capsule-dialog.png`, `s7-after-race2-a.png`.

## 남긴 DB 행·변경 (LocalDB `RC627H231127`)
복원함: 12579 = 레벨 1/경험치 0/소지금 0/RP 2968, 12585 = 1/0/0/RP 1664, 12669 소지금 0·RP 0, `RAY_CashBalance` 42576 = 900, 42577 행(내가 만들어진) 삭제.
남음:
- 새 계정 `nativetest2`(AccountID 42596), 캐릭터 12690 `NatTest7`(레벨 6, 경험치 636, 차량 36420, 인벤토리 43919/43920/43921), `RAY_CashBalance` 42596 = 2000.
- `RC627_StockGift` 119(5267)·120(25092)·121(1404)·122(25092), 보낸 사람 12579, 받는 사람 12585 — 미수령 선물. `RAY_CashLog` 63–65(선물 -4500/-3600/-3600), 60–62(+레벨업 보너스).
- 12579 차량 34079 의 차량 레벨 34/경험치 3418(레이스로 올라감, 시험 전 값 기록 없음 → 복원 못 함). 12579·12585 의 `CharacterMileage` 는 변화 없음(24661/1471).
- 12669: 20752 새 행 1273061(칸 1, 26921 구매), 장비 인벤토리 칸 42–47 은 원래대로(19204 해제 후 재장착). 12579 경매: 6724 등은 시험 스크립트가 정리, 수익 메일 하나(8800).
- `native627\dist\launcher\rc627server.ini`(내가 만듦, 현재 `on_exit=restart` 로 둠), `log\`, `children\`.

## 정리 상태
서버 7종·런처·내 파이썬·클라이언트 모두 종료, 서버 프로세스 잔류 0(tasklist). 이전부터 있던 frida `bridge-service.py`(PID 27288, 1172)와 LocalDB sqlservr 는 건드리지 않음. `.dmp` 8→8. `native627\src\`·`launcher\` 소스, 서버 설정·EXE·DLL·SQL 수정 없음. 도중에 내 실수로 남은 `python -` 대기 프로세스 3개(파이썬 명령 입력 오류)는 내가 만든 것이라 종료함.
