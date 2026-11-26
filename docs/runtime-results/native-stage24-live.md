# native627 24차 실기 검증 (2026-11-26): GS 0.22.0-round19, MA 0.4.0-round20, RA 0.5.0, 19키

verifier가 보고서 파일을 만들지 못해, 메인 세션이 verifier의 최종 보고를 옮겨 적었다. 근거 파일은 `native-stage24-live-1\`(launcher1~3.out, 세션 `native-stage24-A1`, `C1`, `D1`), 캡처 `verify-20261125\shots\s24-*.png`, MA 로그 `server\Agent\Messenger\log\rc627_ma.log`(+ `.s24a`, `.s24b`).

판정: A·B는 UI로 통과. C와 딜러는 부분 통과. E·D·F는 미검증(시작 못 함).

| 항목 | UI | 주입 | 결과·근거 |
|---|---|---|---|
| A MA 로드 | - | - | 통과. `ready: 14 patches`, `guild_keys` 강제 줄. 콘텐츠 키 수신은 hello 때 0개, 0.59초 뒤 19개(기동 3회 모두). 빈 맵 경합이 실기로 확인됨 |
| A 성능 탭 9칸 | 통과 | 없음 | 기동 약 70초 뒤 로그인(`s24-a-early-carinfo-perf.png`)과 약 2분 뒤(`s24-a-late-carinfo-perf.png`) 모두 9칸. `PrFirstPacket` 키 수 19(6번째 워드 추정) |
| B 길드 스킬 | 통과 | 없음 | 로그인 `PcUpdateGuildSkill` 13개, 길드 버프 탭 "사용/강화". 801~806·808~810 9종 UI 사용, 전부 `PrUseSkill` 0. NP 999,140 → 998,240. 툴팁 `s24-b-buff-tooltip.png`. 패시브 821~824는 "강화"만 |
| B 길드원 수신 | 통과 | 없음 | 12585에 `PcAffectedSkill`·공유 채팅(`s24-b-client-b-recv.png`). 12585(매니저)가 직접 801 사용 0 |
| B 재사용 | 통과 | 없음 | 활성 중 재사용 `PrUseSkill` 2, NP 불변(코드 2 의미 정적 대조 안 함) |
| B 강화 | 통과(주의) | 없음 | 821 강화: NP −2000, `GetSkillImproveList 2`에 (821,3,2). 성공 응답 뒤 "스킬 배우기 실패/획득한 스킬입니다" 팝업(`s24-b-improve-after.png`), 원인 미규명 |
| B 획득 버튼·직위 없는 거절 | 미검증 | - | 13개 모두 보유라 "획득" 없음 |
| C 주유 창 | 통과 | 없음 | 마을 4097(0x10018080) 머슴이에게 Enter 2회 → `QqTalkNpc` → `PqGetGuildFuelList` 6회 → 10줄 창(`s24-c-fuel-window.png`) |
| C 길드 주유 | 통과 | 없음 | 1지역 "가득채우기": `PrChargeGuildFuel` 0, 연료 247, 돈 −27,039(창 표시와 같음) |
| C 일반 주유·첨가제 선택 | 미검증 | - | 탱크 가득이라 "주유할 필요가 없습니다". 첨가제 고르는 UI 못 찾음 |
| 딜러(12669) 대화·퀘스트·계약 | 통과 | 없음 | 전체 지도 옵션 "물류 상점 이펙트 지도에 표시"를 켜면 `ShowDealClientSplineEffect` = 1. 켜기 전 Enter 송신 0건, 켠 뒤 `PqTalkDealClient` → 상점 창(`s24-d-enter-after-opt.png`). 1748에서 `QqStart` 4009 UI 수락 → 2050에서 `QcComplete` → `QqReward` → `PcDealClientContract`, 돈 +440, 경험치 +25(`s24-d-2050-store.png`) |
| 딜러 구입(12669) | 막힘 | - | "트렁크가 가득 차서 더 이상 구입할 수 없습니다"(`s24-d-buy.png`). 원인 미확인 |
| E, D, F | 미검증 | - | 시작 못 함 |

옵션 기본값: 설정 파일이 없을 때 0이라는 것은 정적 확인(`CL 0x5B6C73`)뿐, 실기 미확인.

DB에 남긴 것: 12579 길드 NP·주유 소모, 시작 위치 복원(field 32640). 길드 2 강화 (821,3,2). 12669 퀘스트 4009 완료, `RC627_DealClient`(12669,2050), 돈 109,767. `12669_settings.xml`은 복원(백업 `s24\12669_settings.xml.orig`).

정리: 서버 7종·클라 종료, ini·event.xml 동일, GS .dmp 15, 0xC0000409 0회.
