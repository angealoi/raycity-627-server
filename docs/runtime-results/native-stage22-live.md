# native627 22차 실기 검증 (2026-11-26 04:58 - 05:45): 남은 스킬. GS 0.20.0-round17, RA 0.5.0, MA 0.3.0-round18 (rc627ma.dll AE85E91B...46AF), 서버 Frida 0, 클라 쪽 Frida만

판정: **부분 실기. 146개 중 실기 95(조건부 6 포함), 실기(패킷 주입) 23, 클라 사양 17, 미구현 9(세이버 101~109), 미검증 2(207, 2200).** MA 0.3.0 이 길드 NP 도착을 고쳤다(로그인 직후 PrGetGuildGP 1,000,000, 길드 창 NP 표시, 일일 접속 +20). **새 결함: 길드 스킬 UI 경로가 막힌다(MA 의 PcUpdateGuildSkill 이 빈 목록 -> 길드 버프 탭이 "획득" 표시, 클라가 PqUseSkill 을 송신하지 않음).** 길드 스킬 801~824 는 MA 로 PqUseSkill 을 주입해 서버 경로만 확인했다. 스킬 취소권 환급은 장부대로 정확(초과 없음), 12585 의 유저 스킬 150~160 도 보존. GS 생존, `.dmp` 15 -> 15, `0xC0000409` 0회, 클라 크래시 0, ForcedLogOut 은 내가 일으킨 1건(CTC_Skill.cpp 210, 잘못된 습득 비용)뿐.

표기: 화면 = `verify-20261125\shots\s22-*.png`(직접 열어 본 것만 근거). 송수신 = 클라 Frida 이벤트(`native-stage22-<세션>\jNN.out`). DB = 직접 SELECT. 하니스 `s22new.sh`/`s22run.sh`/`s22lib.py`(재설치 가드)/`s22disp.py`/`s22j.sh`/`s22sub.sh`(원자적 제출)/`s22sql.py`/`s22setcells.py`(모두 새 파일). 서버는 `native627\dist\launcher\rc627server.exe`(`native-stage22-live-1\launcher1.out`). 세션: A1(12579 길드 창), B1(2클라 길드 스킬·주유), C1~C3(부적류, 미션 241), D1(파티·2400·152), E1~E2(AP 구매·취소권 12029/12028), F1~F2(12585 12028), G1~G3(12669 길드 없음·206·207).
20차 표 정정: 20차 보고서의 "실기 62 / 미검증 82" 는 표를 세어 보면 실기 61(조건부 6 포함) / 사양 2 / 미 83 이다.

## A. 기동·회귀
| 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- |
| 7종 기동, GS `ready: 188 patches`, patch fail 0 | 실기+로그 | 통과 | `server\GameServer\log\rc627_gs.log` 04:58:06 (`patch fail` 0줄), 런처 출력 `native-stage22-live-1\launcher1.out` |
| MA `ready: 12 patches applied`, `guild_login: login job 0x475220 detoured` | 로그 | 통과 | `server\Agent\Messenger\log\rc627_ma.log` 04:58:06. 로그인 줄은 처음 5회만 남는 설계(#1 12579, #2 12579, #3 12585 ... guild 2) |
| 19키 `GetContentRelease` | DB | 통과 | `exec GetContentRelease @CountryCode='KR'` 19행, `hasNewGuild2010`·`hasNewGuild2011` 포함 |
| 12579 로그인 -> 필드(< 0x10000) -> 미션 1건 | 실기 | 통과 | 매 로그인 `PrEnterField` 32895(A1), 32896(C1~C3), 32638(B1~G3) 모두 0x10000 미만. 미션 241 `MqTalkNpc`->`MrMakeMission`->`MrAccept`+`MrStart`(C3 j02, 완료까지는 안 함) |
| 길드 없는 캐릭터(12669) 로그인 | 실기 | 통과 | G1 j01: `PrLoginAgent` 5건만, `PrGetGuildGP`·`PcUpdateGuildSkill` 0건, 메신저 창 정상·길드 탭 비활성 `s22-g1-messenger-noguild.png`, 필드 32638 |
| 2클라 동시 로그인(12579+12585) | 실기 | 통과 | B1·D1·F1·F2: 두 클라 입장, MA(7660)·GS 생존 끝까지. 12579 가 접속 중일 때 12585 접속 시 12579 에 `PrGetGuildGP` +20 방송 수신(B1 j01 38.66 s) |
| 길드 창 탭 열기 | 실기 | 통과 | `s22-a1-guildtab.png`(NP 1,000,020), `s22-a1-guildtab-0.png`(버프), `-1.png`(유류 "길드 점령자만 사용할 수 있습니다"), `s22-a1-gtabs-sheet.png`(길드원·초대·홍보·권한·내역·파티): 크래시·깨짐 없음 |
| `.dmp`·0xC0000409·db 오류 | 로그 | 통과 | GS `.dmp` 15 -> 15, 에이전트 `.dmp` 0, `db_*.log` `-2147217900` 0건 |

## B. 길드 (길드 2, 12579 마스터 / 12585 직위 254)
| 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- |
| 로그인 시 `PrGetGuildGP`·`PcUpdateGuildSkill` 수신, NP 0 아님 | 실기 | 통과 | A1 j01: `PrGetGuildGP{2,0xF4240}` 16.851 s(= `PrLoginAgent` 직후), 클라 메모리 `0x01190568`=1,000,020(j03), 화면 NP 1,000,020. 단 `PcUpdateGuildSkill` 은 빈 목록(결함 1) |
| 일일 접속 기록 | 실기+DB | 통과 | `PcGuildGPChanged{2,+20}`, `RC627_GuildDailyLog` (2,12579,1,2026-11-26,130), `RC627_GuildPointChange` (원천 130, +20) 두 행(12579 04:59:15, 12585 05:05:32). 같은 날 재로그인은 추가 없음 |
| MA `guild_login:` 로그 | 로그 | 통과 | `rc627_ma.log` 04:59:15 `#1 character 12579 ... (guild 2)` |
| 길드 스킬 801~806,808~810,821~824 사용(서버 경로) | 실기(주입) | 통과 | B1 j02/j03: `PqUseSkill` 을 relay(`0x53CE4A`)로 MA 에 주입. 각각 `PrUseSkill{id,0}`, 12585 `PcAffectedSkill`(스킬 ID 일치)+`PcUpdateGuildSkillUsing`, 시전자·길드원 `PrGetGuildGP`+`PcGuildGPChanged`. NP: 801~810 은 100 씩 감소(1,000,040 -> 999,140, DB `CurrentGP`·클라 `0x1190568` 일치), 821~824 는 정의 NP 0 이라 감소 없음. `RC627_GuildPointChange` 원천 120, -100 x9. 화면 `s22-b1-guild-a.png`(채팅 "평속의 축복을 시전합니다", "<길드 포인트> : +0 NP", GUILD BUFF 아이콘, SP 121->122) |
| 같은 스킬 재사용 거절 | 실기(주입) | 통과 | B1 j06: 12579 재사용 `PrUseSkill{801,2}`, 12585(직위 254) 사용도 `{801,2}`(이미 사용 중), GP 불변 |
| 직위 254 사용 허용 / 직위 없음(4) | 실기 | 미검증 | 12585 가 사용 중인 스킬이라 2 가 먼저 나옴. 직위 없는 길드원이 없어 4 는 못 봄 |
| **클라 UI 경로(길드 버프 탭 "사용")** | 실기 | **실패** | 결함 1 |
| 길드 스킬 효과 수치(버프 값) | 실기 | 미검증 | 아이콘·채팅만 확인 |

## C. 주유 첨가제 901~910
| 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- |
| `PrGetGuildFuelList` 에 길드 줄 | 실기 | 통과 | A1 j01: 로그인 때 `PqGetGuildFuelList` -> `PrGetGuildFuelList` 벡터 10개(존 1~10), `PcUpdateGuildFuelInfo` |
| 길드 주유(서버 경로) | 실기(주입) | 통과 | B1 j09: `PqChargeGuildFuel{zone 1, guild 2, 현재, 현재+10}` -> `PrChargeGuildFuel{0, 연료}`, `PcUpdateMoney`, `PcUpdateGuildFuelUsing`, DB `RC627_CarFuelSkill`(12579,34079) 901~910 전부 20, `GuildOilSkill.int3`(세금) 0 -> 2,685 = 비용/5, 연료 66.7 -> 76.7 |
| 비용 = (100+75) x 리터 | 실기(주입) | 통과(첫 청구 제외) | j10: +5 L -> 875, +10 L -> 1,750 |
| 클라 버프 아이콘·툴팁 | 실기 | 통과 | `s22-b1-fuel-tooltip.png`: "주유 버프" 열 줄(평속/최속/토크/부오/부지/맑은정신 첨가제, 미션 경험치 +10%, RP 10%, 보석드랍 +10%, 드랍율 +10%), 아이콘 "BUFF" |
| 일반 주유 -> 첨가제 0 | 실기(주입) | 통과 | j11: `PqChargeFuel` 후 `PcUpdateGuildFuelUsing`, `RC627_CarFuelSkill` 20 -> 0. 단 응답 `PrChargeFuel` 첫 값이 2(NPC 0 을 줬기 때문일 수 있음) |
| 로그인 재적재 | 실기 | 통과 | C1 로그인 화면 `s22-c1-inv.png` 에 "BUFF" 아이콘(연료 > 0 이면 GetOilSkillUsing) |
| 주유소 NPC 대화 -> 주유 창 -> 길드 줄 선택(UI) | 실기 | 미검증 | 주유소 NPC "머슴이"(QuestRegenPos 1000 = 4097 (235,160))로 텔레포트해도 NPC 가 보이지 않음(`s22-b1-oilnpc-near.png`). 골골박사(4098 (70,79))는 바깥 필드의 건물 지붕 위(z 76)로 올라가 대화 불가(`s22-d1-b-npc.png`). 20차는 같은 좌표로 대화에 성공했으므로 텔레포트 높이 처리 차이로 보이나 원인 미확인 |
| 효과 907(미션 경험치)·908(RP)·909(보석)·910(드랍) 게임 내 반영 | 실기 | 미검증 | 툴팁 문구까지만 |

## D. 조건부 묶음
정의 값과 DB `SkillUsingInfo` 행(Param0, AffectTime)으로 대조했다. 새 인벤토리 행은 ItemIDX ≠ 0. 같은 종류 중첩 거절 `{6}` 은 보지 않았다(각 아이템을 한 번씩만 사용).
| 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- |
| 1101~1103, 1203, 1205~1212, 1301, 1302, 20001~20010 | 실기 | 통과 | 아래 146개 표. 1205 정의 이름 "(사용불가)"인데 사용됨(클라 차단 없음). 1203 Param0 0.0, 1210·1211 지속 1800 s |
| 2001~2005, 2101 | 실기 | 통과 | 미션 밖에서는 송신 없음(`s22-c1-outside-mission-12640.png`), 수락 후 2001~2005 는 `PcUpdateSkillExecuting`+`McEvent` 송신, 2101 은 Executing 없음 |
| 2300 니트로 | 실기 | 통과 | 정지 상태 송신 없음, 주행 중 송신·DB 행 |
| 2400 파티 부스터 | 실기 | 통과 | 아이템 15526 의 내구도가 0 이면 서버가 `PcItemCannotUse`("내구도가 0입니다", `s22-c3-n2400-driving.png`)로 거절 -> 시험 데이터를 5 로 올린 뒤 성공 |
| 10001 | 실기 | 클라 사양 | 12488 더블클릭, 송신 없음(C3 j05, 정지 상태) |
| 2200 업다운 캡슐 | - | 미검증 | 모드 5 방(방 +349)을 만들 경로를 못 찾음(시간) |
| 152 MaxSP 구매 | 실기(주입) | 통과 | `PqAcquireUserSkill{152,2}` -> `PrAcquireUserSkill{0}`, 돈 -10,000,000, 행 레벨 2 |
| 206 / 207 | 실기 | 206 통과 / 207 미검증 | 12669 는 버프 1006 하나만 있고 다른 수치는 동일 |
| 601/602 | - | 클라 사양 | 시험 스위치 없음 |

## E. 취소권 환급 (R1~R5 장부)
| 검증 항목 | 방법 | 결과 | 근거 |
| --- | --- | --- | --- |
| AP 구매 비용 = 클라·GS 합의 값 | 실기(주입) | 통과 | E2 j01: 전원 보유표에서 502·503 을 임시 삭제한 뒤 `PqAcquireCarSkill{502,128}` -> `PcUpdateSkillPoint`, `PcUpdateCarSkill`, `PrAcquireCarSkill`, AP 1165 -> 1037, 장부 (502,255,1,0,128). 이어 `{503,256}` -> 781, 장부 256. 비용은 GS 공식 2^(n-1)(n=8, 9) |
| 비용이 다르면 거절 | 실기(주입) | 통과(원본 동작) | E1: `{502,256}` -> 응답 없음, `user_0001.log` 05:23:42 `ForcedLogOut CTC_Skill.cpp(210)`, 클라 접속 종료(AP 불변 1165). 시험자가 n 을 잘못 센 것 |
| 12029 단일 취소 환급 = 장부 | 실기(UI) | 통과 | E2 j05~j07: 아이템 더블클릭 -> 목록에서 최속의 축복(502) 선택 -> "선택 스킬 초기화" -> 성공 창(`s22-e2-undo-confirm.png`). AP 781 -> 909(+128 = 장부), 502 장부 행 삭제(503 행 유지), 12029 1 -> 0. 20차는 +256 |
| 환급 뒤 화면 포인트 = DB | 실기 | 통과 | `PcUpdateSkillPoint` 값 909·3, 스킬 창 차량 탭 "획득 포인트 909 / 강화 포인트 3"(`s22-e2-skillwin-car.png`). 클라가 자기 계산값을 더하지 않음 |
| 12028 전체 취소 환급 = 장부 | 실기(UI) | 통과 | E2 j13~j14: 확인창 예 -> AP 909 -> 1165(= 구매 전 값, 20차는 +511), Legend 11 불변, Improve 3 불변, 장부 0행, 12028 2 -> 1, 개별 차량 스킬 0 |
| 12028 이 유저 스킬 150~160 을 유지 | 실기(UI) | 통과 | F2 j02: 12585(AP 200 -> 502 구매 -> 72)가 12028 사용 -> `PrUndoAllCarSkill{0}`, AP 200, 502 삭제, `RC_GetSkillListOwner` 150~160 열한 행(레벨 14,3,2,2,3,3,3,3,10,4,1) 그대로 |
| 차량 스킬이 없는 캐릭터의 12028 | 실기(UI) | 관찰 | F1 j03: 12585 에 개별 차량 스킬 0 일 때 `PrUndoAllCarSkill{1}`(실패 코드), 아이템 미소모, 행 불변 |
| 강화·레전드 장부 환급 | - | 미검증 | 이번에 강화(`SetSkillImprove`)·레전드 구매를 하지 않음 |
| 확인창에 보이는 환급 예고 수치 | 실기 | 미검증 | 12029/12028 확인창에는 수치가 표시되지 않았음 |

## F. 시간이 남으면 항목
유저 스킬 150~160 구매 전후 효과 수치, T17 금지 스테이지, T20 하향: 하지 않았다(시간).

## 결함·이상
1. **(높음) 길드 스킬 UI 경로 차단 — 길드 버프 탭이 "획득"만 보이고 "사용"이 송신되지 않는다.** 재현: 서버 기동(키 19개, MA 0.3.0) -> 12579 로그인 -> 메신저(R) 길드 탭 -> 길드 버프 탭(746,523): 스킬마다 "사용/강화" 가 아니라 "획득" 버튼(`s22-a1-guildtab-0.png`; 20차에는 `PcUpdateGuildSkill` 이 아예 없어 "사용/강화" 가 보였다 `s20-d6-guildbuff.png`). 클라 `0x57A453(801)` 직접 호출은 NP 1,000,020 인데도 메시지 없이 0 반환, `PqUseSkill` 송신 0건(`native-stage22-A1\j05.out`). 로그인 때 받는 `PcUpdateGuildSkill` 4개가 모두 빈 벡터(begin==end 포인터, A1 j01, B1 j01: 두 로그인 모두), DB `GlobalAccount.dbo.GetGuildSkillList 2` 는 13행(801~806,808~810,821~824). SQL Server 프로시저 통계(`sys.dm_exec_procedure_stats`)에서 `GetGuildSkillList` 는 서버 가동 중 2회(05:01:33, 05:12:05)만 실행됐고 `GetGuildInfo` 는 32회: MA 가 길드 스킬 목록을 로그인 경로에서 읽지 않는 것으로 보인다(추론). 기대: `PcUpdateGuildSkill` 에 801 등 13개, 버튼 "사용/강화". 실제: 빈 목록. 서버의 `PqUseSkill` 자체는 정상(위 B표, 주입). 담당: MA(DLL 또는 길드 적재 시점 — 길드 적재가 콘텐츠 키 수신 전에 끝나 `hasNewGuild2010` 이 거짓으로 목록을 안 읽었을 가능성, 추론).
2. (낮음, 관찰) 첫 길드 주유 청구가 1,342.5/L: 12579 첫 `PqChargeGuildFuel`(DB 연료 66.7 -> 목표 76.7)이 13,425 원 청구(= 175 x 76.7, 세금 2,685). 이후 같은 요청은 +5 L 875, +10 L 1,750 로 175/L 였다. 서버 세션의 현재 연료가 로그인 직후 0 이라 목표 전체를 청구했을 수 있다(추론).
3. (낮음, 관찰) 일반 주유 주입 응답 `PrChargeFuel` 첫 값 2 인데 첨가제는 지워졌다(NPC 0 주입이라 정상 경로인지 불확실).
4. (정보) 서버 길드 스킬 사용은 MA 가 스킬 보유 여부를 보지 않는다(명세 0절 6번과 일치): 결함 1 의 목록이 비어도 주입은 성공.
5. (하니스) 바깥 필드에서 NPC 대화 위치로의 텔레포트가 건물 지붕으로 올라가는 경우(z 76): 주유소·스킬 교사 NPC UI 시험 불가. 20차와 다른 점은 확인 못 함.

## DB에 남긴 것 (되돌리지 않음 = 시험 데이터, 전체 `verify-20261125\s22\db-writes.txt`)
- 12579 garage(100001990) 셀 8~19: 기존 스택(12814 x7, 12070 x4, 20175 x2, 11561 x9, 11543 x7, 12068 x9, 14889 x9, 14890 x4, 11339 x9, 11670 x4, 20071, 20072)을 시험 아이템 1개씩으로 덮어썼다(백업 `s22\garage12579-cells8-19-backup.txt`). 대부분 사용해 소모됨. 남은 것: 셀 17 의 15526(내구도 5/5; 12585 셀 2 의 15526 도 5/5 로 올림), 셀 18 의 12488. 창고 100001991 셀 20 의 15526 한 개는 삭제하고 garage 셀 17 로 다시 만들었다. 12028: 12579 2 -> 1, 12585 2 -> 1.
- 12579: 소지금 96,458,477 -> 96,426,202(길드 주유 약 32,275). `RC627_CarFuelSkill`(12579,34079) 첨가제 20 x10. `SkillUsingInfo` 에 부적 행들(시간 지나면 만료). 미션 241 수락 상태로 두었다(완료 안 함). AP/Improve/Legend 1165/3/11(구매·취소 왕복으로 원복). `RC627_SkillPointSpend` 0행. `StartPos` 필드 32638.
- 12585: 유저 스킬 152 레벨 2(10,000,000 사용), 소지금 233,000(시작 10,233,000), AP 200(시작 0). `StartPos` 필드 32896.
- 길드 2: `CurrentGP` 1,000,040 -> 999,140, `RC627_GuildPointChange` 15행, `RC627_GuildDailyLog` 2행(12579, 12585), `GuildOilSkill.int3` 세금 증가.
- 전원 보유표 `RC_GetSkillListOwnerallUSER`: 502·503·206·207 을 임시 삭제했다가 모두 복구(136행 확인). 12669 불변.
- 프로시저·정의·스키마·EXE·DLL·ini 변경 없음.

## 정리 상태
- `rc627server.exe --stop` 완료(서버 7종·런처 종료), Raycity 클라 프로세스 없음. `server\GameServer\rc627.ini`(`[test] anticheat=0`), `server\Agent\Race\rc627.ini`, `server\CenterServer\event.xml` 는 시작 때 사본(`native-stage22-live-1\*.orig`)과 `cmp` 동일. GS `.dmp` 15 -> 15. 남은 프로세스: frida python 3108·21800, sqlservr(건드리지 않음).

## 실기 확인 / 추론 / 미확인
- 실기 확인: A 전부, 길드 NP·일일 접속·길드 창 탭, 길드 스킬 서버 경로(주입), 주유 첨가제 서버 경로·툴팁·재적재, 조건부 부적류, 152, 206, 환급 장부(12029·12028·12585 보존).
- 추론: 결함 1 의 원인(MA 가 길드 스킬 목록을 읽지 않음), 결함 2 의 세션 연료 0.
- 미확인: 길드 UI "사용" 경로(막힘), 주유소 NPC UI, 207 효과, 2200, 길드 스킬·첨가제 효과 수치, 강화·레전드 환급, 직위 4 거절, T17·T20, 150~160 구매 전후 수치.

## 스킬 146개 누적 표 (실기 95 / 실기(패킷 주입) 23 / 클라 사양 17 / 미구현 9 / 미검증 2)
| ID | 이름 | 결과 | 근거 |
| --- | --- | --- | --- |
| 1 | 급출발 | 실기 | 20차 결과 유지: 16차 T2(반환 1); 20차 D6 j09 정지 호출 반환 1 |
| 2 | 드립후 급출발 | 실기(조건부) | 20차 결과 유지: 20차 D6 `j09.out` 반환 2(이동 중 + 드리프트 시각 필드 기록), 실입력 드리프트 재현 실패, 6절 D |
| 3 | 공중 급출발 | 실기 | 20차 결과 유지: 18차 j27/j28 반환 3 |
| 4 | 드리프트 | 실기 | 20차 결과 유지: 16차 T3 |
| 5 | 공중 드리프트 | 실기 | 20차 결과 유지: 18차 j27 반환 5 |
| 6 | 급정지 | 실기 | 20차 결과 유지: 16차 T1 |
| 7 | 점프 | 실기 | 20차 결과 유지: 16차 T4 |
| 8 | 2단 점프 | 실기 | 20차 결과 유지: 16차 T4 |
| 9 | 칼치기 | 실기 | 20차 결과 유지: 16차 T5 |
| 10 | 부스터 | 실기 | 20차 결과 유지: 16차 T8(Ctrl 가속) |
| 11 | 유턴 | 사양 | 20차 결과 유지: 18차: 발동 코드·스킬창 목록에 없음 |
| 12 | 2단 칼치기 | 실기 | 20차 결과 유지: 16차 T5 |
| 13 | 3단 칼치기 | 실기 | 20차 결과 유지: 16차 T5 |
| 14 | 4단 칼치기 | 실기 | 20차 결과 유지: 16차 T5 |
| 15 | 3단 점프 | 실기 | 20차 결과 유지: 16차 T4 |
| 16 | 스텔스 | 사양 | 20차 결과 유지: 18차 |
| 17 | 공중 칼치기 | 실기 | 20차 결과 유지: 16차 T6 |
| 18 | 공중 2단 칼치기 | 실기 | 20차 결과 유지: 16차 T6 |
| 19 | 광속의 영역 | 실기 | 20차 결과 유지: 18차 `0xE7EA5F` 인자 105.56 |
| 22 | 초광속의 영역 | 실기 | 20차 결과 유지: 18차 108.33 |
| 101 | 세이버 | 미구현 | 세이버 다크시티 매치(RA 규칙 없음), 시험하지 않음 |
| 102 | SP 회복 | 미구현 | 세이버 다크시티 매치(RA 규칙 없음), 시험하지 않음 |
| 103 | 속도향상 | 미구현 | 세이버 다크시티 매치(RA 규칙 없음), 시험하지 않음 |
| 104 | 투명 | 미구현 | 세이버 다크시티 매치(RA 규칙 없음), 시험하지 않음 |
| 105 | 영혼 치료 | 미구현 | 세이버 다크시티 매치(RA 규칙 없음), 시험하지 않음 |
| 106 | 느려짐 | 미구현 | 세이버 다크시티 매치(RA 규칙 없음), 시험하지 않음 |
| 107 | 저주 | 미구현 | 세이버 다크시티 매치(RA 규칙 없음), 시험하지 않음 |
| 108 | 악취 | 미구현 | 세이버 다크시티 매치(RA 규칙 없음), 시험하지 않음 |
| 109 | 구조 | 미구현 | 세이버 다크시티 매치(RA 규칙 없음), 시험하지 않음 |
| 150 | 토크 | 실기 | 20차 결과 유지: 20차 B: UI 구매 레벨 14까지, 돈·DB 일치. 효과 수치 미기록 |
| 151 | RedRPM | 실기 | 20차 결과 유지: 20차 B 레벨 3 |
| 152 | MaxSP | 실기 | 22차 D1 j06: PqAcquireUserSkill{152,2} 주입 → PrAcquireUserSkill 0, 돈 10,233,000→233,000(-10,000,000), 개별 행 152 레벨 2. NPC UI는 못 씀 |
| 153 | SP회복량 | 실기 | 20차 결과 유지: 20차 B 레벨 2 |
| 154 | 부스터 SP | 실기 | 20차 결과 유지: 20차 B 레벨 3 |
| 155 | 브레이크 마찰계수 | 실기 | 20차 결과 유지: 20차 B 레벨 3 |
| 156 | 타이어 마찰계수 | 실기 | 20차 결과 유지: 20차 B 레벨 3 |
| 157 | 스티어링 파워 | 실기 | 20차 결과 유지: 20차 B 레벨 3 |
| 158 | RedRPM 2 | 실기 | 20차 결과 유지: 20차 B 레벨 10 |
| 159 | 스킬포인트 | 실기 | 20차 결과 유지: 20차 B 레벨 4 |
| 160 | MaxSP 2 | 실기 | 20차 결과 유지: 20차 B 레벨 1 |
| 201 | RedRPM(레이서) | 실기(조건부) | 20차 결과 유지: 20차 D: 보유 유무 수치 차이 +1(통제 불완전), 레이서 탭 표시 18차 |
| 202 | MaxRPM(레이서) | 실기(조건부) | 20차 결과 유지: 20차 D +1 |
| 203 | 토크(레이서) | 실기(조건부) | 20차 결과 유지: 20차 D +1 |
| 204 | 부스터오버드라이브 | 실기(조건부) | 20차 결과 유지: 20차 D +1.0 |
| 205 | 부스터지속효과 | 실기(조건부) | 20차 결과 유지: 20차 D +0.01 |
| 206 | SP(레이서) | 실기 | 22차 G1/G2: 12669 같은 세션 조건에서 전원 보유표 206 유무만 다름 → 최대 SP 106.0(+6.0) / 105.0(+5.0) (s22-g1-carinfo-all.png, s22-g2-carinfo-no206.png) |
| 207 | 스킬 강화 포인트 | 미검증 | 22차 G3: 전원 보유표 207 유무로 스킬 창 강화 포인트 표시 3=3(DB 3) 차이 없음, 효과 위치 미확인 |
| 501 | 평속의 축복 | 실기 | 20차 결과 유지: 20차 C: 시전자·파티원 수신, DB 양쪽 행; T18 습득·T19 강화(16차); 12029 개별 취소는 502 로 시험 |
| 502 | 최속의 축복 | 실기 | 20차 결과 유지: 20차 C·F; 12029 취소(`D3`) |
| 503 | 토크의 축복 | 실기 | 20차 결과 유지: 20차 C·F; 툴팁 "토크 30 상승" |
| 504 | 부오의 축복 | 실기 | 20차 결과 유지: 20차 C·F |
| 505 | 부지의 축복 | 실기 | 20차 결과 유지: 20차 C·F |
| 506 | 부파의 축복 | 실기 | 20차 결과 유지: 20차 C·F |
| 507 | 길들여진 부스터 | 실기 | 20차 결과 유지: 20차 C: 채팅 "공유받았습니다" |
| 508 | 고도의 집중력 | 실기 | 20차 결과 유지: 20차 C·F |
| 509 | SP의 축복 | 실기 | 20차 결과 유지: 20차 C·F |
| 510 | 맑은 정신 | 실기 | 20차 결과 유지: 20차 C·F |
| 601 | ICafe Gold | 클라 사양 | KR 미사용(서버 합성, 등급 원천 없음, 시험 스위치 없음) |
| 602 | ICafe Premium | 클라 사양 | KR 미사용(같음) |
| 603 | VIP Card(1Day) | 실기 | 20차 결과 유지: 18차 D |
| 604 | VIP Card(7Day) | 실기 | 20차 결과 유지: 18차 D |
| 605 | PC방 혜택 | 실기 | 20차 결과 유지: 16차 B/T28, 18차 F |
| 701 | 회전(Escarabajo) | 실기 | 20차 결과 유지: 16차 T12; 20차 F 습득 |
| 702 | 투명(VeloceR) | 실기 | 20차 결과 유지: 16차 T13; 20차 F 습득 |
| 703 | 공중 회전(Zettest) | 실기 | 20차 결과 유지: 18차 c2(공중 시전); 20차 F 습득 |
| 704 | 파티 부스터(Panzio) | 실기 | 20차 결과 유지: 16차 T15; 20차 F 습득 |
| 705 | SP 회복(Atomic) | 실기 | 20차 결과 유지: 18차(지상 시전); 20차 F 습득. 파티원 수신은 시험 안 함 |
| 706 | 회전(Valor) | 실기 | 20차 결과 유지: 18차; 20차 F 습득 |
| 707 | 투명(Angelo) | 실기 | 20차 결과 유지: 16차 T13; 20차 F 습득 |
| 708 | 공중 회전(Pegasus) | 실기 | 20차 결과 유지: 18차 d3; 20차 F 습득 |
| 801 | 평속의 축복(길드) | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{801,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 802 | 최속의 축복(길드) | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{802,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 803 | 토크의 축복(길드) | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{803,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 804 | 부오의 축복(길드) | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{804,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 805 | 부지의 축복(길드) | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{805,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 806 | 부파의 축복(길드) | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{806,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 808 | 고도의 집중력(길드) | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{808,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 809 | SP의 축복(길드) | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{809,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 810 | 맑은 정신(길드) | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{810,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 821 | 경험치의 축복 | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{821,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 822 | RP 축복 | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{822,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 823 | 보석의 축복 | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{823,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 824 | 행운의 기도 | 실기(패킷 주입) | 22차 B1 j02/j03: PqUseSkill 을 MA 로 주입(relay) → PrUseSkill{824,0}, 길드원 12585 PcAffectedSkill, GP 감소 DB·클라 NP 일치. 클라 UI 경로는 차단(결함 1) |
| 901 | 평속 첨가제 | 실기(패킷 주입) | 22차 B1 j09~j12: PqChargeGuildFuel 주입 → PrChargeGuildFuel 0, PcUpdateGuildFuelUsing, RC627_CarFuelSkill 행(전부 20), 버프 아이콘·툴팁(s22-b1-fuel-tooltip.png). NPC 주유 창 UI 미검증, 효과(907~910) 미확인 |
| 902 | 최속 첨가제 | 실기(패킷 주입) | 22차 B1 j09~j12: PqChargeGuildFuel 주입 → PrChargeGuildFuel 0, PcUpdateGuildFuelUsing, RC627_CarFuelSkill 행(전부 20), 버프 아이콘·툴팁(s22-b1-fuel-tooltip.png). NPC 주유 창 UI 미검증, 효과(907~910) 미확인 |
| 903 | 토크 첨가제 | 실기(패킷 주입) | 22차 B1 j09~j12: PqChargeGuildFuel 주입 → PrChargeGuildFuel 0, PcUpdateGuildFuelUsing, RC627_CarFuelSkill 행(전부 20), 버프 아이콘·툴팁(s22-b1-fuel-tooltip.png). NPC 주유 창 UI 미검증, 효과(907~910) 미확인 |
| 904 | 부오 첨가제 | 실기(패킷 주입) | 22차 B1 j09~j12: PqChargeGuildFuel 주입 → PrChargeGuildFuel 0, PcUpdateGuildFuelUsing, RC627_CarFuelSkill 행(전부 20), 버프 아이콘·툴팁(s22-b1-fuel-tooltip.png). NPC 주유 창 UI 미검증, 효과(907~910) 미확인 |
| 905 | 부지 첨가제 | 실기(패킷 주입) | 22차 B1 j09~j12: PqChargeGuildFuel 주입 → PrChargeGuildFuel 0, PcUpdateGuildFuelUsing, RC627_CarFuelSkill 행(전부 20), 버프 아이콘·툴팁(s22-b1-fuel-tooltip.png). NPC 주유 창 UI 미검증, 효과(907~910) 미확인 |
| 906 | 맑은 정신 첨가제 | 실기(패킷 주입) | 22차 B1 j09~j12: PqChargeGuildFuel 주입 → PrChargeGuildFuel 0, PcUpdateGuildFuelUsing, RC627_CarFuelSkill 행(전부 20), 버프 아이콘·툴팁(s22-b1-fuel-tooltip.png). NPC 주유 창 UI 미검증, 효과(907~910) 미확인 |
| 907 | 미션 경험치 증가 | 실기(패킷 주입) | 22차 B1 j09~j12: PqChargeGuildFuel 주입 → PrChargeGuildFuel 0, PcUpdateGuildFuelUsing, RC627_CarFuelSkill 행(전부 20), 버프 아이콘·툴팁(s22-b1-fuel-tooltip.png). NPC 주유 창 UI 미검증, 효과(907~910) 미확인 |
| 908 | RP 증가 첨가제 | 실기(패킷 주입) | 22차 B1 j09~j12: PqChargeGuildFuel 주입 → PrChargeGuildFuel 0, PcUpdateGuildFuelUsing, RC627_CarFuelSkill 행(전부 20), 버프 아이콘·툴팁(s22-b1-fuel-tooltip.png). NPC 주유 창 UI 미검증, 효과(907~910) 미확인 |
| 909 | 보석 드랍 증가 | 실기(패킷 주입) | 22차 B1 j09~j12: PqChargeGuildFuel 주입 → PrChargeGuildFuel 0, PcUpdateGuildFuelUsing, RC627_CarFuelSkill 행(전부 20), 버프 아이콘·툴팁(s22-b1-fuel-tooltip.png). NPC 주유 창 UI 미검증, 효과(907~910) 미확인 |
| 910 | 드랍율 증가 | 실기(패킷 주입) | 22차 B1 j09~j12: PqChargeGuildFuel 주입 → PrChargeGuildFuel 0, PcUpdateGuildFuelUsing, RC627_CarFuelSkill 행(전부 20), 버프 아이콘·툴팁(s22-b1-fuel-tooltip.png). NPC 주유 창 UI 미검증, 효과(907~910) 미확인 |
| 1001 | 보석부적 | 실기 | 20차 결과 유지: 18차 D |
| 1002 | 차경험치부적 | 실기 | 20차 결과 유지: 16차 C, 18차 D |
| 1003 | [구]PC방부적 | 실기 | 20차 결과 유지: 18차 D |
| 1004 | 레인 2배 부적 | 실기 | 20차 결과 유지: 16차 C |
| 1005 | 유저경험치부적 | 실기 | 20차 결과 유지: 16차 C; 20차 E 사용·오른클릭 취소·행 삭제 |
| 1006 | 뻥튀기 부적 | 실기 | 20차 결과 유지: 16차 C |
| 1101 | RP 맑은 정신 | 실기 | 22차 C1 j02: 아이템 12266/7/8 더블클릭 → PqUseCharmItem, PcUpdateSkillUsing, PcRemoveInvenItem, SkillUsingInfo 행(Param0 50.0) |
| 1102 | RP 고도의 집중력 | 실기 | 22차 C1 j02: 아이템 12266/7/8 더블클릭 → PqUseCharmItem, PcUpdateSkillUsing, PcRemoveInvenItem, SkillUsingInfo 행(Param0 50.0) |
| 1103 | 부스터 보호제 | 실기 | 22차 C1 j02: 아이템 12266/7/8 더블클릭 → PqUseCharmItem, PcUpdateSkillUsing, PcRemoveInvenItem, SkillUsingInfo 행(Param0 50.0) |
| 1201 | 불스Plus30 | 클라 사양 | 아이템 없음(RC_GetItemList.SkillID 0행) |
| 1202 | 불스파워 | 클라 사양 | 아이템 없음 |
| 1203 | 룩센왁스 | 실기 | 22차 C1 j03: 11567 더블클릭 → 응답·DB 행. 화면 s22-c1-batch1-after.png |
| 1204 | 필굿 | 클라 사양 | 아이템 없음 |
| 1205 | 타이어보호제 | 실기 | 22차 C1 j03: 11672 더블클릭 → 응답·DB 행. 화면 s22-c1-batch1-after.png |
| 1206 | Power Plus | 실기 | 22차 C1 j03: 12770 더블클릭 → 응답·DB 행. 화면 s22-c1-batch1-after.png |
| 1207 | Max Plus | 실기 | 22차 C1 j03: 12771 더블클릭 → 응답·DB 행. 화면 s22-c1-batch1-after.png |
| 1208 | Nano Wax | 실기 | 22차 C1 j03: 12772 더블클릭 → 응답·DB 행. 화면 s22-c1-batch1-after.png |
| 1209 | Mag Booster | 실기 | 22차 C1 j03: 12773 더블클릭 → 응답·DB 행. 화면 s22-c1-batch1-after.png |
| 1210 | 터빈 기폭제 | 실기 | 22차 C1 j03: 13071 더블클릭 → 응답·DB 행. 화면 s22-c1-batch1-after.png |
| 1211 | 제트 기폭제 | 실기 | 22차 C1 j03: 13079 더블클릭 → 응답·DB 행. 화면 s22-c1-batch1-after.png |
| 1212 | 부스터 프로텍터 | 실기 | 22차 C1 j03: 12813 더블클릭 → 응답·DB 행. 화면 s22-c1-batch1-after.png |
| 1301 | 농심부적 | 실기 | 22차 C2 j01: 11733 → 응답·DB 행 |
| 1302 | 육개장부적 | 실기 | 22차 C2 j01: 11858 → 응답·DB 행 |
| 1303 | 차변신 | 실기 | 20차 결과 유지: 20차 E: 사용·변신·오른클릭 취소·행 삭제·재로그인 후 복원 안 됨 |
| 2001 | E급 만족도 | 실기 | 22차 C3 j03(미션 241 수락 중): 12640 → PqUseCharmItem, PcUpdateSkillUsing, PcUpdateSkillExecuting, McEvent, DB 행. 미션 밖은 송신 없음(s22-c1-outside-mission-12640.png) |
| 2002 | D급 만족도 | 실기 | 22차 C3 j03(미션 241 수락 중): 12641 → PqUseCharmItem, PcUpdateSkillUsing, PcUpdateSkillExecuting, McEvent, DB 행. 미션 밖은 송신 없음(s22-c1-outside-mission-12640.png) |
| 2003 | C급 만족도 | 실기 | 22차 C3 j03(미션 241 수락 중): 12805 → PqUseCharmItem, PcUpdateSkillUsing, PcUpdateSkillExecuting, McEvent, DB 행. 미션 밖은 송신 없음(s22-c1-outside-mission-12640.png) |
| 2004 | B급 만족도 | 실기 | 22차 C3 j03(미션 241 수락 중): 12806 → PqUseCharmItem, PcUpdateSkillUsing, PcUpdateSkillExecuting, McEvent, DB 행. 미션 밖은 송신 없음(s22-c1-outside-mission-12640.png) |
| 2005 | A급 만족도 | 실기 | 22차 C3 j03(미션 241 수락 중): 12807 → PqUseCharmItem, PcUpdateSkillUsing, PcUpdateSkillExecuting, McEvent, DB 행. 미션 밖은 송신 없음(s22-c1-outside-mission-12640.png) |
| 2101 | 만족도 향수 | 실기 | 22차 C3 j03: 13800 → PcUpdateSkillUsing, DB 행(PcUpdateSkillExecuting 없음) |
| 2200 | 업다운 캡슐 | 미검증 | 방 모드 5 방 진입 경로를 못 만듦(시간) |
| 2300 | 니트로 | 실기 | 22차 C3 j04: 15522 정지 시 송신 없음, 주행 중 PqUseCharmItem → DB 행 2300(s22-c3-n2300-driving.png) |
| 2400 | 파티 부스터(게이지) | 실기 | 22차 D1 j02: 15526(내구도 5) 주행 중 사용 → PqUseCharmItem, PcUpdateSkillUsing, PcPartyBoost; 파티원 12585 PcPartyBoost 수신, DB 행 2400 |
| 10001 | 평속의 축복(부적) | 클라 사양 | 클라가 ID 0x2711~0x271A 송신 안 함. 22차: 12488 사용 시 송신 없음(C3 j05) |
| 10002 | 최속의 축복(부적) | 클라 사양 | 클라가 ID 0x2711~0x271A 송신 안 함. 22차: 12488 사용 시 송신 없음(C3 j05) |
| 10003 | 토크의 축복(부적) | 클라 사양 | 클라가 ID 0x2711~0x271A 송신 안 함. 22차: 12488 사용 시 송신 없음(C3 j05) |
| 10004 | 부오의 축복(부적) | 클라 사양 | 클라가 ID 0x2711~0x271A 송신 안 함. 22차: 12488 사용 시 송신 없음(C3 j05) |
| 10005 | 부지의 축복(부적) | 클라 사양 | 클라가 ID 0x2711~0x271A 송신 안 함. 22차: 12488 사용 시 송신 없음(C3 j05) |
| 10006 | 부파의 축복(부적) | 클라 사양 | 클라가 ID 0x2711~0x271A 송신 안 함. 22차: 12488 사용 시 송신 없음(C3 j05) |
| 10007 | 길들여진 부스터(부적) | 클라 사양 | 클라가 ID 0x2711~0x271A 송신 안 함. 22차: 12488 사용 시 송신 없음(C3 j05) |
| 10008 | 고도의 집중력(부적) | 클라 사양 | 클라가 ID 0x2711~0x271A 송신 안 함. 22차: 12488 사용 시 송신 없음(C3 j05) |
| 10009 | SP의 축복(부적) | 클라 사양 | 클라가 ID 0x2711~0x271A 송신 안 함. 22차: 12488 사용 시 송신 없음(C3 j05) |
| 10010 | 맑은 정신(부적) | 클라 사양 | 클라가 ID 0x2711~0x271A 송신 안 함. 22차: 12488 사용 시 송신 없음(C3 j05) |
| 20001 | 고도의 집중력(부적) | 실기 | 22차 C2 j01: 18974 → 응답·DB 행 20001 |
| 20002 | 맑은 정신(부적) | 실기 | 22차 C2 j01: 18975 → 응답·DB 행 20002 |
| 20003 | 길들여진 부스터(부적) | 실기 | 22차 C2 j01: 18976 → 응답·DB 행 20003 |
| 20004 | 평속의 축복(부적) | 실기 | 22차 C2 j01: 18977 → 응답·DB 행 20004 |
| 20005 | 최속의 축복(부적) | 실기 | 22차 C2 j01: 18978 → 응답·DB 행 20005 |
| 20006 | 부오의 축복(부적) | 실기 | 22차 C2 j01: 18979 → 응답·DB 행 20006 |
| 20007 | 부지의 축복(부적) | 실기 | 22차 C2 j01: 18980 → 응답·DB 행 20007 |
| 20008 | 부파의 축복(부적) | 실기 | 22차 C2 j01: 18981 → 응답·DB 행 20008 |
| 20009 | 토크의 축복(부적) | 실기 | 22차 C2 j01: 18982 → 응답·DB 행 20009 |
| 20010 | SP의 축복(부적) | 실기 | 22차 C2 j01: 18983 → 응답·DB 행 20010 |