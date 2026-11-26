# 네이티브 DLL: E19 미션 EatItemPoint · E21 RUN 폭주 · 스킬 707·708 · E18 재조사 (2026-11-25)

대상: `native627\` rc627gs.dll **0.10.0-e19-e21**(`build\bin\rc627gs.dll`, `dist\gs` 에는 복사하지 않음). RA 소스는 바꾸지 않았다.
상태 표기: `정적 확인`(원본 EXE 바이트·의사코드에서 직접 읽음) / `추론` / `미확인`. **실기 확인은 하나도 없다** — 서버·클라이언트를 띄우지 않았고, 아래는 빌드·단위 시험·이미지 시험(원본 GameServer.exe 를 매핑해 패치된 코드를 실제로 실행)까지다.

## 0. 요약

| 항목 | 결과 | 시험 | 실기 |
| --- | --- | --- | --- |
| 스킬 707·708 파라미터 | 구현(DLL 패치 1곳, 파일 불필요) | 단위 + 이미지(빈 맵 경로) | 안 함 |
| E19 미션 EatItemPoint | 구현(서버 종류 30 수용 + 객체 1 + 패킷 3 + 점수 처리) | 단위 + 이미지(팩터리 분기·기반 초기화) | 안 함. **종류 30 미션 정의 행이 DB 에 없어 지금은 발동하지 않는다** |
| E21 RUN 폭주 | 부분 구현(폭주 지정·꼬리 값·라운드 판정) | 단위 + 이미지(이름 고리 → ApplyCount 꼬리) | 안 함. **CS event.xml 에 폭주 설정이 없어 지금은 발동하지 않는다** |
| E18 RA 방 오브젝트 | 구현 안 함. 블롭 머리는 확정, 소비처를 찾았고 막힌 지점을 5절에 적음 | – | – |

`build.cmd test`: gs_tests 14,718 검사 0 실패(등록 시험 154), gs_image_test 522 검사 0 실패(+85), check_hooks 366 사이트 일치, 디투어 프롤로그 70개 해독 통과(pe-review 인터프리터). `build_ra.cmd test`: ra_tests 466 + 154, ra_image_test 140, 0 실패(소스 변경 없음; 스크립트가 `dist\ra\rc627ra.dll` 을 같은 소스로 다시 복사함).

## 1. 스킬 707·708 파라미터 (영역 `skillparam`, 스위치 `skill_param_707_708`)

**사실(정적 확인)**
- GS 스킬 정의 적재 `0x00704550`("reading SkillDef...")는 캐시 11 의 스킬마다 파라미터 행 `{u8 index, u8 hasFormat, wstr key, wstr label, wstr format}` 목록을 단다. 행은 EXE 안 표 `0x0096CCC0`(20바이트 × 23행, 끝 표시 id 0 = `0x0096CE8C`)에서만 오고, 표는 701–706 뿐이다(`0x00705781` 루프 → 맵 찾기 `0x00661A80` → 행 추가 `0x004A9590`).
- `SkillParamText.xml` 은 **행을 더하지 않는다**: `ItemID`·`ItemCount`·`Power`·`SPRecover`·`qty` 다섯 속성으로 701 첫 행들의 **라벨 문자열 5개만** 바꾼다(적재 함수 안에서 속성 읽기 `0x00735B80` 5회 → `0x0096CCCC`·`0x0096CCE0`·`0x0096CCF4`·`0x0096CD08`·`0x0096CCE4`). 따라서 `sql-kr-definition-sync-2.md` 8-3 의 "XML 이 있어야 채워진다"는 틀렸고, 파일로는 707·708 을 채울 수 없다. `WORK\server\GameServer\skillparamtext.xml` 은 지금 1바이트(공백)라 라벨도 기본값(`#sb(stSkill701Param1)` 등) 그대로이며, 이것이 KR 캐시와 같은 값이다. **`dist\gs-data\skillparamtext.xml` 은 만들지 않았다(필요 없음).**
- KR 클라이언트 캐시 11(`analysis-v2\20-client627\data-cache\cache-rows\data11.a.sub.csv`)의 707·708 행: 707 = 702 와 같은 3행(`LegendSkill.ItemID`, `LegendSkill.ItemCount`, `Trans.SPRecover`), 708 = 703 과 같은 4행(`LegendSkill.ItemID`, `LegendSkill.ItemCount`, `AirDash.Power`, `AirDash.TransTime`).

**구현**: `call 0x00707DB0`(캐시 11 빌더, thiscall 인자 3개, `ret 0Ch`) 한 곳 `0x0070585D` 를 DLL 함수로 바꿨다. DLL 은 위 7행을 서버 자신의 함수(맵 찾기 `0x00661A80`, 행 추가 `0x004A9590`, 문자열 `0x00462DE0`/`0x0041DA20`)로 707·708 노드(+0x28 벡터)에 넣고 원래 빌더를 부른다. `GetSkillList` 가 707·708 을 돌려주지 않으면 건너뛰고 로그를 남긴다. 빌더의 다른 호출자 `0x007062EF` 는 그대로다.

**수치**: 지속·쿨타임·소모 아이템(`LegendSkill.ItemID`/`ItemCount`)은 이 표가 아니라 `GetSkillInstanceList` 의 인스턴스 파라미터다(DB, 이 작업 범위 밖 — `sql-kr-definition-sync-2` 가 KR 캐시 값으로 넣음, 설치 여부 `미확인`).

파일: `src\gs\h_skillparam.cpp`, `wire_skillparam.h`, `hook_table_skillparam.h`, `tests\gs_tests_skillparam.cpp`, `tests\gs_image_e19_e21.inc`.

## 2. E19 미션 EatItemPoint (영역 `eatitem`, 스위치 `mission_eat_item`)

### 2.1 클라이언트가 하는 일 (정적 확인, CL627)
- MrMakeMission 의 목표 목록(형 ID 붙은 객체)에서 객체 +13 = 종류. 30 이면 `MiObjectiveEatItemPoint`(`0x00C79546` case 29)를 만들고 초기화 `0x00C959A3` 이 객체를 **`MOjtParamEatItemPoint` 로 RTTI 캐스트**한다(다른 클래스면 널 참조). 본문(읽기 `0x0049BD6F`): MOjtParamBase 본문 + `u32 개수` + 스폿마다 `u8 종류, 8B 오브젝트 ID, f32×3 위치, u32, u32 등급, u32 점수`(`0x00499050`) + `u32 ×7`(+48 목표 점수, +52, +56 꾸러미 모양, +60..+72).
- 목표 시작 `0x00C95C6F`: **클라이언트가 스폿마다 GoLuckySpot 을 직접 만든다**(서버가 필드 오브젝트를 보낼 필요 없음). 종류 0 = `package`(모양 +56: 0 package, 1 package_colorful, 2 package_poker, 3 package_money), 1 = `package_box`(표시 숫자 = 점수 × (등급+1)), 2 = `package_bomb`.
- 먹으면 `McEvent{type 4, 목표 인덱스, 8B 오브젝트 ID}`(`0x00C83E0B`→`0x00C84AAA`).
- `McEatItemPoint` 처리 `0x00C85DDF`(읽기 `0x0041AA25`, 와이어 순서 `u32 mission, u8 a, u32 char, u32 objIdx, 8B spot, u32 e, u32 add, u32 g, u32 combo, u32 h`): 스폿 제거, `add` 를 캐릭터 점수에 가산, `g`(목표 +124)를 이전 값과 비교(증가·감소 연출, 10 단위를 넘으면 응원 문구), `0x00C86727` 이 (+124, +52) = (현재, 목표)를 UI 에 준다. `combo` 5/10 에서 단계 0/1/2, 남은 상자 등급을 올린다. `h` 는 **콤보가 끝나는 서버 시각**(`0x00C961AB` 이 `h - 시계 보정 < 현재` 면 상자를 되돌림).
- `McTeamPoint`(`0x00C852FB`): 팀 맵에서 u8 키로 찾아 +20 = 점수. `McUpdateTime`(`0x00C7F869`): 미션 +212 에 **더한다**.
- 못 찾은 의미(`미확인`, 0 을 보냄): 객체 +52·+60..+72, 스폿의 위치 뒤 첫 u32, 패킷 u8 `a`, 팀 맵 키 체계.

### 2.2 580 서버 사실 (정적 확인, GS)
- 목표 팩터리 `0x00687000` 과 기반 초기화 `0x0068BA80` 의 종류 switch 는 1..28 만 알고 **그 밖은 `int 3`** 이다(`0x00688152`, `0x0068BD0B`). 즉 DB 에 종류 30 행을 넣으면 0.9.0 이하 DLL 에서는 미션 생성 때 서버가 멈춘다.
- 서버 목표 객체는 vtable 7칸(칸 5 = 레코드 초기화, 칸 6 = 클라이언트용 파라미터 객체 생성)뿐인 데이터 객체이고 규칙은 종류 값으로 분기한다. 레코드(36바이트) = `GetMissionOJTList` 2열(종류), 3열(→+14), 12열(→+15 모드), 4–11열(dword).
- McEvent 처리기 `0x00675790`(thiscall(미션, 연결, 패킷) `ret 8`)에는 type 4 분기가 없다(잠금 후 아무 것도 하지 않고 패킷 해제). KR 세션(연결 +0xAD8 == 1)은 MD5 검사 `0x00676140` 을 한다.
- 목표 달성 처리 = `0x0066D000`(thiscall(미션, 연결, 목표, u8) `ret 0Ch`): 검사 `0x0068BF20`(모드 0 = 팀장만, 2 = 팀원 전원, 그 밖 = 통과), 팀 완료 표시 `0x0068BE10`(모드 1 = 전 팀), 보상·`McObjectiveSuccess`·팀 성공 `0x0066C5A0`. (명세 `unresolved.md` F13-1 의 "목표 성공 처리 함수"가 이것이다.)
- 미션 제한 시간은 서버가 만료 시각을 들고 있지 않고 클라이언트의 `McTimeout`(`0x00677230`)으로 끝난다(`추론`: 처리기에 시간 검사가 없음). `McSetTimeout` 값 = 틱 + `[0x00963940+0Ch]`(`0x0046C3F0`), 단위 ms.

### 2.3 구현
| 무엇 | 지점 | 내용 |
| --- | --- | --- |
| 종류 30 → 서버 클래스 | `0x006870AA` 9바이트 → `call stub` + nop×4 | 종류 30 이면 분기 값만 13h(MiObjectiveDeal)로. 다른 종류는 원래 표 그대로 |
| 기반 초기화 | `0x0068BA80` 디투어(thiscall 인자 1) | 종류 30 이면 레코드 사본(종류만 13h)으로 원본을 돌리고 객체 +13 을 30 으로 되돌림. 13h 의 플래그(+33·+34 = 0)를 빌린다. 객체 종류가 30 이라 580 의 종류별 규칙은 하나도 걸리지 않는다 |
| 파라미터 객체 | `0x0068D580` 디투어(MiObjectiveDeal 칸 6) | 종류 30 이면 DLL 클래스 `MOjtParamEatItemPoint`(EXE 의 MOjtParamBase `0x008DEDF8` 에서 파생, 쓰기 = 기반 `0x004943C0` + 꼬리) 객체를 돌려줌. 공통 필드는 EXE 의 `0x0068BD90` |
| 정의 찾기 | `0x006721C0` 디투어(MqMakeMission 처리기, 칸 6 을 부르는 두 곳 `0x006733DD`·`0x006735B8` 포함) | 처리 중인 요청의 미션 ID(패킷 +20)를 스레드 변수로. 이 안에서 만든 파라미터 객체만 상태를 새로 만든다(`0x0066D000` 이 타임어택에서 부르는 칸 6 은 기존 상태를 읽기만) |
| 점수 처리 | `0x00675790` 디투어 | type 4 + KR 검사 값 일치 + 미션 상태 4 + 해당 목표 종류 30 → 2.4 규칙 → 패킷 송신 → 580 처리기 실행 |
| 송신 | 팀별 `0x0066DD80`, 전원 `0x0066DBE0`(둘 다 참조 1개 소비) | `McEatItemPoint` 는 팀마다 따로 만들어 `g` 에 **받는 팀의 합계**를 넣는다. 팀이 2개 이상이면 `McTeamPoint{미션, 팀 번호 1..16, 합계}`. 콤보 10·20… 번째에 `McUpdateTime{미션, +5000}` |
| 목표 성공 | `0x0066D000(미션, 연결, 목표, 1)` | 팀 합계가 목표 점수에 닿을 때 한 번. 모드가 1 이 아니면 호출 동안만 +15 를 3 으로 바꿔(검사 통과·먹은 팀만 완료) 되돌린다 |
| 클래스 등록 | init ring | `MOjtParamEatItemPoint` 0x56B0081E, `McEatItemPoint` 0x26850563, `McTeamPoint` 0x18550441, `McUpdateTime` 0x1D6104A2(이름의 Adler-32 = 627 opcode, 단위 시험) |

상태는 목표 객체 포인터를 키로 DLL 메모리에 둔다(미션 생성 때 만들고 6시간 뒤 정리). 스폿 오브젝트 ID = 상위 `0x627E0000 | salt`, 하위 `0x1E000000 | 목표 인덱스<<16 | 스폿 번호` (salt = 목표 생성마다 증가).

`패치 목록 E19` 의 나머지 이름 `GeMissionBarDlg`·`GeDuelMissionBarDlg`·`GeDuelScoreDlg` 는 클라이언트 UI 클래스(the::GeControl 파생)라 서버가 등록·송신할 대상이 아니다(`정적 확인`: `registered-objects.csv` base_chain). `LevelledGaugeDef` 는 RmTimedGauge 안에 실리는 객체로 5절(E18) 소관이다.

### 2.4 정의 데이터
- 기본값(파일 없음): 스폿 40개(= `LuckySpotList` 6270141–6270160·6270171–6270190 의 도로 위 좌표, kr 필드 중앙 타일 999–1000), 5번째마다 상자, 10번째마다 폭탄, 목표 300, 모양 0.
- 선택 파일 `MissionEatItem.txt`(GS 폴더, 형식·예: `native627\dist\gs-data\MissionEatItem.sample.txt`): 미션·목표 인덱스별 목표 점수·모양·스폿 목록.
- **DB 행이 따로 필요하다(이 작업에서 쓰지 않음, 설치 안 됨)**: `GameDefinition.dbo.MissionOJTList` 에 `taskId = 30` 인 목표 행. 예(표본 미션 241 의 첫 목표를 바꾸는 경우; 임의):

```sql
-- NOT INSTALLED. rc627gs.dll 0.10.0 이상과 함께만 설치할 것(이전 DLL 은 종류 30 에서 int 3).
UPDATE dbo.MissionOJTList SET taskId = 30, DestShapeList = 1 WHERE MissionID = 241 AND seq = 1;
-- DestShapeList(계약 12열) = 모드: 1 = 한 팀이 목표 점수에 닿으면 모든 팀의 목표 완료(협동), 그 밖 = 닿은 팀만 완료.
-- param2..param4·rewardGauage(4–7열)는 종류 30 에서 쓰이지 않는다. 8–11열(게이지·시간 보너스·레인·SP)은 다른 종류와 같은 의미.
```

## 3. E21 RUN 폭주 (영역 `run`, 스위치 `night_run`)

**사실(정적 확인)**: RUN 시작 `0x006EC980`(thiscall, RUN 관리자 = `[ebp-0A6Ch]`, 관리자 +480 = run id)이 설정 노드의 자식 요소 `<EventName>` 을 `0x007366C0`(자식 요소 텍스트)로 읽는다(`0x006ED958`). run id 는 `PcRUNApplyCount +20`(`0x006ECD08`)과 게임 생성 `0x004CB610` → 신청 단계 `PcRUNPrepare +68` 로 간다. 라운드의 `PcRUNPrepare`(`0x004CE0B0`)는 +68 을 채우지 않지만 RUNPacket ID 두 dword(+20/+24)가 게임·라운드에 공통이다. 라운드 객체: +32 상태(2 = 진행), +56 목적지 벡터(28바이트, +12 = 시작부터의 제한 ms), +100 참가자 맵(참가자 +32 탈락, +33 "검사 생략"), +124 진행 맵(+32 완주 순번), +152 시작 틱. `0x004CF470` 이 제한을 넘긴 참가자를 탈락시키고, `0x004CF6E0`(thiscall 인자 4, `ret 10h`)이 목적지 통과를 처리한다.

**구현**
| 무엇 | 지점 | 내용 |
| --- | --- | --- |
| 폭주 지정 | `call 0x007366C0` @ `0x006ED958` → DLL 스텁 | 원래 호출을 한 뒤 이름이 `Night` 로 시작(대소문자 무시)하면 run id 를 폭주로 기록. 개발용 `[run] night_hours=22-6`(설정 시 그 시간대에 시작한 RUN 전부; 기본 미설정) |
| C05 | `PcRUNApplyCount` 쓰기 `0x0045C6D0` | 꼬리 u32 = 폭주 3 / 일반 0 (클라 `0x005A9C53`: >2 면 "(폭주)") |
| C07 | `PcRUNPrepare` 쓰기 `0x0045BB60` | 꼬리 u8 = 폭주 1 / 일반 0 (run id 또는 RUNPacket ID 쌍으로 판단) |
| 라운드 판정 | `0x004CF470` 디투어(thiscall 인자 0) | 폭주 게임의 라운드: 중간 탈락 없음. 마지막 목적지 제한 2초 전(짧은 라운드는 절반 시점)에 탈락·완주가 아닌 참가자 전원을 `0x004CF6E0(라운드, 캐릭터, 상태, 목적지 수, 0)` 으로 통과시킨다(호출 동안 참가자 +33 = 1) |

C08(`PcRUNResult` 꼬리)은 0,0 그대로다 — 보상 문구는 580 이 따로 보내는 `PcRUNReward` 로 나온다.

**발동 조건(배치 담당)**: CS `event.xml` 의 `RUNEvent` 에 `<EventName>` 이 `Night` 로 시작하는 설정과 그 설정을 쓰는 일정이 있어야 한다. 지금 파일에는 `survival` 설정 하나뿐이라 폭주는 일어나지 않는다. 표본(임의, `arbitrary-rules.csv` 의 22:00·10분·채널 1·100명; **이 작업에서 event.xml 은 건드리지 않았다**):

```xml
<setting name='nightrun' dedicated='false'>
	<EventName>NightRun1</EventName>
	<GameSet maxUser='160' maxTotalUser='100' />
	<ApplyTime>60</ApplyTime>
	<WaitTimeAfterApply>10</WaitTimeAfterApply>
	<WaitTime>10</WaitTime>
	<PeerCheck><minPeerCount>10</minPeerCount><threshold>0.25</threshold><close>true</close></PeerCheck>
	<Survival>
		<round survivorPercentage='100'><MissionGlobalReward.Param1>2</MissionGlobalReward.Param1></round>
	</Survival>
</setting>
<event name='NightRun1' beginDate='20100616' endDate='20270331' beginWeekday='0' endWeekday='6' minutes='10' time='2200' maxPlayers='100' scheduleId='102' channelId='1' setting='nightrun' track1='Tracks00802_1' track2='Tracks00802_2' />
```
`<EventName>` 이 설정 노드의 **자식 요소**라는 점은 `정적 확인`(`0x007366C0` 은 자식 벡터에서 이름을 비교). 일정의 `minutes`·`time`·`channelId` 해석과 `survivorPercentage='100'` 의 효과는 이 작업에서 읽지 않았다(`미확인`).

## 4. 임의 규칙 표

| 기능 | 항목 | 값 | 출처 |
| --- | --- | --- | --- |
| 13 | 꾸러미 1개 | 스폿 점수(기본 10) + 콤보 단계 1 이면 5, 단계 2 면 10 | arbitrary-rules.csv |
| 13 | 콤보 | 같은 캐릭터가 5,000 ms 안에 다시 먹으면 +1, 아니면 1; 단계 = 5 이상 1, 10 이상 2 | csv + 클라 임계 |
| 13 | 상자 | 점수 × (min(2, 등급 + 단계) + 1) — 클라이언트가 상자에 그리는 숫자와 같게 | **이번에 정함** |
| 13 | 폭탄 | −점수(기본 20), 콤보 끝, 점수·팀 합계는 0 아래로 안 감 | **이번에 정함** |
| 13 | e / a / g / h | e = 이번 변화량의 절댓값, a = 0, g = 받는 팀의 합계, h = 콤보 종료 서버 시각 | csv 는 g = 누적·h = 0; h 는 클라 판독 결과로 바꿈 |
| 13 | 목표 점수 | 300 | csv |
| 13 | 시간 연장 | 한 콤보의 10·20… 번째에 +5,000 ms (서버 쪽 만료 시각은 없음) | csv |
| 13 | 팀 점수 | 팀원 변화량의 합, teamKey = 팀 번호 1..16 | csv 는 "0부터" — 서버 팀 번호(C09 와 같은 값)로 바꿈 |
| 13 | 기본 스폿 | LuckySpotList 좌표 40개, 5번째 상자·10번째 폭탄, 등급 0 | **이번에 정함** |
| 13 | 스폿 오브젝트 ID | `0x627E<salt>` / `0x1E<목표><번호>` | **이번에 정함** |
| 13 | 서버 클래스 | 종류 30 → MiObjectiveDeal(13h) 를 빌림 | **이번에 정함** |
| 12 | 폭주 지정 | 설정 `<EventName>` 이 Night 로 시작 | csv |
| 12 | 채널 종류 값 | 폭주 3 · 일반 0 | csv |
| 12 | 폭주 판정 | 탈락 없음, 종료 2초 전 남은 전원 완주. **순위 = 캐릭터 ID 오름차순**(참가자 맵 순서) | csv 는 "참가 순서" — 참가 순서를 서버가 따로 들고 있지 않아 바꿈 |
| 12 | 폭주 보상 ×1.5·보너스 50%, isCarExp | 구현 안 함 | – |
| 23 | 707·708 행 | KR 캐시 11 의 행 그대로(임의 아님) | 캐시 |

## 5. E18 RA 방 오브젝트 — 구현하지 않음, 알아낸 것과 막힌 곳

`정적 확인`(CL627):
- 블롭 머리: `0x00458ACE` 는 패킷의 MemBlock 위에 판독기를 만들고 범용 "형 ID 붙은 객체 읽기" `0x0040BA87` 을 한 번 부른다 → **블롭 = `u32 형 ID`(클래스 이름 Adler-32: RmGame 0x078B0239, RmTeam 0x07BB0246, RmTimedGauge 0x1D7C049B) + 그 클래스 본문**. 앞에 u8 은 없다(RmTimedGauge 본문 안의 선택 객체만 u8 플래그를 따로 읽는다).
- 메시지: `0x0056EEF4` → `0x004CEBE6` 이 `u32 메시지 ID` 를 읽고 객체(+20 하위 객체) vtable 칸 1 에 넘긴다. 이벤트 이름 문자열: `RmGame::evMemberCount`, `RmGame::evTeamRmIds`, `RmTeam::evPoint`, `RmTeam::evMainGaugeId`, `RmTimedGauge::evGaugeEvent`, `RmTimedGauge::evGaugeDef`.
- **소비처는 한 곳뿐**: `RmTimedGauge` 로 캐스트하는 코드는 `0x00B532E8` 하나다. 조건: 방 +400 플래그 ≠ 0, 방 객체 ID 1 = RmGame(+188 벡터 = 팀 Rm ID 들), `팀 = 멤버 값 % 방 +308`, RmTeam +188(MainGaugeId) → RmTimedGauge → Lua `ui.MissionQuest.darkcity.CreateComboGaugeViewer` 의 `SetGauge`, RmTimedGauge +248(TimedGauge → LevelledLinearGauge)의 현재 단계가 바뀌면 `combo_level_up/down`. 즉 Rm 객체는 **세이버(다크시티) 팀 콤보 HUD** 전용이다.

막힌 곳(`미확인`):
1. 방 +400 과 +308 을 누가 채우는지(`0x00B532E8` 의 `v103+400`, `v92+308`) — 어떤 방 종류가 이 HUD 를 켜는지 모른다. 이걸 모르면 일반 레이스 방에 객체를 보내도 화면에 쓰이지 않는다. 명세 14 의 "첫 골인 10초 게이지"는 이 클라이언트에서 표시 경로가 없다(`추론`).
2. `LevelledGaugeDef`(읽기 `0x004D3532`: 12바이트 원소 벡터)의 원소 3값과 RmTimedGauge 의 이벤트 쌍 벡터(+236, `{u32,u32}`)의 의미, 게이지를 만드는 `0x004D4F0C`.
3. 메시지 ID 값(이벤트 이름과의 대응 방식)과 메시지 본문.
4. RmObject 기반의 이름(WSTR)과 u32(+40)가 무엇을 가리키는지("Attach" Lua 메서드 `0x004819F3`).

틀린 본문은 클라이언트 예외로 이어지므로 보내는 코드는 넣지 않았다. `src\ra\` 는 그대로다.

## 6. 배치할 파일

| 파일 | 어디로 | 필수 |
| --- | --- | --- |
| `native627\build\bin\rc627gs.dll` (0.10.0-e19-e21) | GS 폴더(통합 담당이 `dist\gs`·`WORK\server` 로) | 이 작업의 전부 |
| `native627\dist\gs-data\MissionEatItem.sample.txt` → `MissionEatItem.txt` | GS 폴더 | 선택(없으면 기본 정의) |
| `skillparamtext.xml` | – | 바꾸지 않음(1절) |
| CS `event.xml` 폭주 설정·일정(3절 표본) | CenterServer | 폭주 RUN 을 열 때만 |
| `MissionOJTList` 종류 30 행(2.4 표본) | GameDefinition(sql-impl, 서버 정지 중) | EatItemPoint 미션을 열 때만. **DLL 0.10.0 과 함께** |

새 스위치(개발용, 기본 켬): `night_run`, `skill_param_707_708`, `mission_eat_item`; 선택 설정 `[run] night_hours`. `dist\gs\rc627.ini.sample` 에 적었다.

## 7. 실기에서 볼 지점

1. 기동 로그 `log\rc627_gs.log`: `skill param: 7 row(s) filed ...`(7 이 아니면 `GetSkillList` 에 707·708 이 없음), `eat item: built-in definition (40 spots, target 300)`, `init ring: mission_eat_item done`, `switches:` 줄에 새 스위치 3개. 기동이 `0x627` 로 끝나면 기대 바이트 불일치다.
2. 스킬 창: 707·708 툴팁의 파라미터 줄 3·4개(캐시 11 이 다시 내려가는지 — 서버 캐시 내용이 바뀌므로 첫 접속에 `PcUpdateCacheData` 11 이 한 번 온다).
3. 종류 30 미션(행 설치 뒤): 미션 생성 시 로그 `eat item: mission <id> objective <n>: 40 spot(s) ...`, 클라이언트가 죽지 않고 꾸러미가 도로에 보이는지(좌표 순서 x·y·높이가 맞는지 — `추론`), 먹을 때 `McEvent type 4` 로그와 `eat item: ... : +10, combo 1, team total 10`, 화면의 점수·콤보 연출, 상자 숫자, 폭탄 감점, 300 점에서 `objective success ... -> 1` 과 미션 성공.
4. 콤보 10번째: 남은 시간이 5초 늘어나는지(단위 ms 는 `추론`).
5. 팀 미션: `McTeamPoint` 로 팀 점수판이 바뀌는지(teamKey 체계 `미확인`).
6. 폭주 RUN(event.xml 반영 뒤): 로그 `run: RUN <id> starts, event name 'NightRun1': night RUN (name)`, 신청 창 채널 이름 뒤 "(폭주)", 참가 후 폭주 상태·교통, 라운드 끝 직전 로그 `run: night round ...: n of n player(s) passed`, 결과창·보상. 일반 RUN 은 `normal RUN` 로그와 "(질주)".
7. 회귀: 일반 미션(종류 1 등) 생성·완료, 일반 RUN 꼬리(0)가 그대로인지.

## 8. 못 한 것

- E18 전체(5절).
- E19: 종류 30 미션 정의 행(DB), MrMakeMissionFail 사유 8·9·10 조건, MrSuccess 팀 목록 실값, 의미 미확인 필드(2.1 끝), 미션 실패·포기 때 상태 즉시 정리(6시간 뒤 정리만).
- E21: 폭주 보상 ×1.5 와 `PcRUNResult` 내장 보상(C08), 다른 GS 로 중계되는 `PcRUNApplyCount` 의 종류 값(중계 사본은 580 길이라 값이 실리지 않음 — 여러 GS 면 RUN 을 연 서버에서만 "(폭주)"), TA 교통 처리, CS event.xml 반영.
- 스킬: 707·708 의 DB 행(스킬·인스턴스) 설치 여부 확인.
- 실기 검증 전부.
