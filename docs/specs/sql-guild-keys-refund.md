# 길드 콘텐츠 키·길드 시험 데이터·스킬 환급: 작성물과 DLL 인계

작성 2026-11-26, `sql-impl`. 설치하지 않았다(서버 기동 중). LocalDB에는 SELECT·PARSEONLY·읽기 전용 dry-run만 했다. 기준 명세 `round20-skill-remaining.md` 1·2·4절.

## 1. 파일과 설치 순서(서버 정지 후, 모두 `python <script> --apply`)

| 순서 | 명령 | 내용 |
| --- | --- | --- |
| 1 | `install-skill-fix627.py --apply --guild-testdata [--guild-reset-daily]` | `GetContentRelease` 19키(`hasNewGuild2010/2011` 추가), D5/D6 프로시저 3종(장부 기록), 장부 테이블, 선택: `verify-20261125\s22-guild-testdata.sql` |
| 2 | `install-skill-refund-fix627.py --apply` | 장부 테이블(같은 문장), `RC627_RefundSkill`(환급 = 장부 합), 위 3종(같은 원본 `skill-fix627.sql`에서 읽음) |
| 3 | CenterServer부터 서버 7종 기동 | 콘텐츠 키는 CS가 시작 때 읽음 |
| (대안) | `install-kr-time-change.py <새 폴더>` | 키만 설치. 17키 상태 허용 |

1과 2는 순서가 강제되지 않는다(둘 다 같은 3종을 같은 텍스트로 설치, 2번째 실행은 "already installed"). 둘 다 기본은 dry-run, 서버 기동 중 `--apply` 거부, 백업(`verify-20261125\pre-install-skill-fix-<stamp>\`, `pre-install-skill-refund-fix-<stamp>\`)과 `undo` 파일, 롤백되는 자기 시험, 2차 실행 변경 0 확인 뒤 커밋.

## 2. 키를 켜면 추가로 부르는 프로시저 상태 (`DB 확인` + 계약 `analysis-v2\10-server580\{MessengerAgent,GameServer}\db\contracts*.csv`)

스텁·빈 본문은 없었다. 아래 모두 본문 있고 인자 개수·순서·타입이 계약과 같다.

| 호출자(키) | 프로시저(DB) | 판정 |
| --- | --- | --- |
| MA `PqNotifyConnect`(2010) | `GetCharacterID2GuildIDX`, `ChkGuildDailyLog`(@UpdateSource 130, 동작 1), `SetGuildLevelInfo`, `SetGuildPoint`, `GetGuildInfo`, `GetGuildGroupList`, `GetGuildMemberList`, `GetGuildSkillList`, `GetSkillImproveList`, `GetBonusGuildSkillPoint`, `GetGuildLogo` (GlobalAccount) | 정상 |
| MA `PqUseSkill`(2010) | `SetGuildPoint`(비용 차감, 원천 120) | 정상 |
| MA `PcNotifyElapsedHour`·`PcNotifyGuildMemberLevelUp`·`PcNotifyGuildExp`·`PcZoneTournamentResult` | `SetGuildPoint`, `SetGuildLevelInfo`, `GetCharacterID2CharacterName`, `AddGuildHistory`, `GetGuildHistory` | 정상 |
| MA `PcNotifyGuildMemberChange`(2010, 2011) | `GetGuildOilSkill`, `AddGuildOilSkill`, `SetGuildOilSkillExpireDate`, `SetGuildOilSkill`, `GetZoneList`(GameDefinition) | 정상 |
| GS `PqChargeGuildFuel`·`PqGetGuildFuelList`·`PqImproveGuildFuel`(2011) | `GetZoneInfo`, `GetGuildOilSkill`, `SetGuildOilTax`(원천 151/152 = 계약 -105/-104), `AddOilSkill`·`GetOilSkillUsing`(GameDB00), `ChkGuildDailyLog`(원천 152, 동작 2) | 정상 |
| GS `PqChargeFuel`(2011) | `AddOilSkill`(전부 0 = 첨가제 지움) | 정상 |
| 길드 스킬 강화·취소(MA) | `SetGuildSkillImprove`, `UndoGuildSkill`, `UndoAllGuildSkill`, `UndoGuildSkillImprove`, `AddGuildSkill` | 정상 |

고치지 않은 것(영향 없음): `GetGuildInfo`는 길드 행이 없으면 출력 인자를 NULL로 둔다(계약상 0이 낫지만 MA·GS는 길드 소속 세션에서만 부름). 필요해지면 `CREATE OR ALTER`로 `SELECT` 앞에 0 대입.

## 3. 임의 값(원본 규칙 없음)

| 항목 | 값 |
| --- | --- |
| 시험 길드 2 NP | `CurrentGP`를 1,000,000 이상으로 올림, `AccumulateGP`는 그 이상 |
| 존 소유 | `ZoneInfo` 1~10 모두 길드 2(이전 값은 백업·undo) |
| `GuildOilSkill` 길드 2 | OilPrice 100, OilSetPrice 100(비용식이 쓰는 열이 미확정이라 둘 다), 세금 0, 첨가제 901~910 = 20, 만료 +30일(7일 안이면 갱신) |
| `BuyAPSkill` 비용 | `@AcquirePoint` 그대로(GS 0x00652C80 이 2^(n-1) 로 계산, 클라 표시와 같음). 이전: 임의 1점 |
| 장부 없는 스킬 | 환급 0(보수적). 지금 시험 캐릭터 중 개별 차량 스킬이 있는 캐릭터는 없음 |
| 환급 포인트 | 요청값 무시, 잔액 + 장부 합. 장부 행은 환급과 함께 삭제 |

## 4. DLL로 넘길 항목

A. 길드 NP가 도착하게 하는 것(명세 1.8 G2·G3, 구현은 adapter-impl). SQL로는 안 된다.
1. MA `rc627ma.dll`: 로그인 직후 `PqNotifyConnect` 처리 보장(G2). 처리기 `MA 0x0047ED50`, 길드 접속 `0x004A0360`/`0x004A05C0`. `PqLoginAgent` 처리기 주소와 세션 참조수 규약은 명세도 `미확인`.
2. GS DLL(선택, G3): `GS 0x00584370` 끝에서 `GS 0x00583D70` 을 `{+20 u16 = 2}` 합성 패킷으로 호출 → `PrGetGuildInfo{1,2,GP}` 로 NP 표시.
3. 키를 켠 뒤 GS F02 방송 6종은 DLL `block_580_only` 가 이미 거른다(`native627\README.md`).

B. 환급: DLL 변경 필요 없음(판단). 근거: GS 는 DB 호출 뒤 출력 값을 세션 포인트로 저장하고 `PcUpdateSkillPoint` 를 보낸다 — `GS 0x0053B820`(AP, 세션 +164, 종류 1), `0x0053BA40`(강화, +166, 종류 2), `0x0053B930`(레전드, +168, 종류 3)는 인자 값을 그대로 쓴다(`정적 확인`, 본문 읽음). 호출처 `GS 0x00653FF0`(단일), `GS 0x006537A0`(전체)가 이 인자에 DB 출력 변수를 넘긴다는 점은 의사코드 변수 이름이 불분명해 `추론`. 서버 공식(`GS 0x004A85E0`, `0x004A8850`, `0x004A8870`, `0x004A88C0`, `0x004A8940`, `0x004A89A0`)과 클라 값 비교(ForcedLogOut 302/362)는 요청 시점 검증이라 건드리지 않는다.
 - 상쇄할 수 없는 부분: 클라가 환급 확인창에 미리 보여 주는 숫자는 클라 공식(전원 보유 501~510 포함)이라 실제보다 크게 표시된다(클라 사양, 서버 변경으로 못 고침).
 - DLL 이 필요해지는 경우: 실기에서 클라가 `PrUndoCarSkill`/`PrUndoAllCarSkill` 응답을 받을 때 자기 계산값을 `PcUpdateSkillPoint` 위에 더하는 것으로 보이면(아래 5절 V5-b), 응답 송신 순서를 바꾸거나(`PcUpdateSkillPoint` 를 응답 뒤로) 클라 쪽 분기를 막아야 한다. 이 경우 주소는 위 `GS 0x00653FF0`/`0x006537A0` 의 `0x0053B820` 계열 호출 직후.

## 5. 실기 절차(verifier)

서버 정지 중 1·2번 설치, 서버 기동.
- V1 키: 클라 로그인 후 길드 창이 새 판(크기·탭)으로 열림. CS 로그에 `hasNewGuild2010/2011`. (NP 도착은 4절 A 의 DLL 이 있을 때만; 없으면 NP 0 그대로가 정상)
- V2 NP·일일 접속(DLL G2 뒤): 12579 로그인 → `PrGetGuildGP{2, 1000000(또는 +20)}`, `RC627_GuildDailyLog` 1행(동작 1), `RC627_GuildPointChange` 원천 130. 다시 시험하려면 `--guild-reset-daily`.
- V3 길드 스킬: 길드 버프 탭 801 사용 → `PrUseSkill{801,0}`, NP 감소, 12585 `PcAffectedSkill`.
- V4 주유: 주유소 NPC → 주유 창에 길드 2 줄(존 1~10), 길드 줄로 주유 → `PrChargeGuildFuel{0}` + `PcUpdateGuildFuelUsing`(901..910 = 20), `RC627_CarFuelSkill` 행, `GuildOilSkill.int3` 세금 증가. 일반 주유 → 첨가제 0.
- V5 환급(기본 포인트 AP 1165, 레전드 11): (a) 12579 로 502 하나를 전원 보유표에서 일시 삭제하고 습득(`RC627_SkillPointSpend` 1행, AP 가 비용만큼 감소) → 12029 → AP 가 습득 직전 값, 장부 0행. (b) 환급 직후 클라 스킬 포인트 표시가 DB `RC_CharacterState` 와 같은지(클라가 자기 계산값을 더하지 않는지). (c) 12585(개별 스킬 150~160 보유)로 12028 → 150~160 행 유지.
- 되돌리기: `pre-install-*\undo*.sql`, 프로시저는 백업 텍스트를 ALTER 로 실행.

## 6. 확인 상태

| 항목 | 상태 |
| --- | --- |
| 모든 SQL·Python 구문 | PARSEONLY·`py_compile` 통과 |
| `install-skill-fix627.py`, `install-skill-refund-fix627.py` dry-run | 서버 기동 중 읽기 전용으로 실행, 통과 |
| `--apply` 경로, 자기 시험(장부·환급·길드 시험 데이터 검사) | 작성됨, 실행 안 함(미검증). 첫 `--apply` 에서 실패하면 전체 롤백 |
| 환급이 실기에서 SQL 값대로 반영 | `추론`, V5 에서 확인 |
