# Raycity627KR-noguard.exe — 파일 패치본 (GameGuard 제거)

원본: `Raycity627KR-unpacked.exe` (SHA-256 `733D274CEB6207B1B577A28F161848A3DEA45119A912E8041D302C7610501B09`, 14,256,128 bytes)
결과: `Raycity627KR-noguard.exe` (SHA-256 `1FD03E9BA0DAAACFE22ED7C86A4CEF9D2EA22F5BC52694FEF99F7413FD7B54A2`, 동일 크기)

패치 2곳, 총 3바이트. 언패킹본은 유효한 PE(EP `0x95C19D`, IAT·TLS·reloc 디렉터리 존재)이며 코드 엔트로피 5.99로 복호화 상태다.

## 패치 내역

| # | 파일 오프셋 | VA | 이전 | 이후 | 의미 |
| --- | --- | --- | --- | --- | --- |
| 1 | `0x13F9B2` | `0x5405B2` | `74 6D` (`jz`) | `EB 6D` (`jmp`) | `CNProtect::Initialize`에서 `nprotect` 설정 존재 여부와 무관하게 **GameGuard 미사용 분기로 고정** |
| 2 | `0x13FA6B` | `0x54066B` | `74 07` (`jz`) | `90 90` (`nop`) | 그 분기에서 **NProtect 성공 플래그(`byte_118AEB9 = 1`) 기록을 항상 실행** |

결과 흐름:

```
CNProtect::Initialize()
  ├ (패치1) nprotect 설정이 있어도 else 경로로 점프 → GameGuard 시작 안 함
  └ (패치2) mov byte [0x118AEB9], 1 항상 실행
              ↓
0x4DA719  movzx eax,[0x118AEB9]; test; jnz 0x4DA8C0   → 정상(성공) 경로
```

## 검증

- 설정 `Raycity.0m`에 `nprotect="RayCityKR"`가 **남아 있는 상태**로 실행
- `GameMon`/`GameGuard` 프로세스 **0개**
- `Raycity` 창 1030×797, 300MB대, 40~60 스레드, 응답 정상 → 서버/채널(로그인) 화면 진입

## 사용법

1. 클라이언트 폴더의 `Raycity.exe`를 백업
2. `Raycity627KR-noguard.exe`를 `Raycity.exe`로 이름을 바꿔 배치
3. 인수 2개와 함께 실행 (예: `rc627-run.cmd` 참고)
   - `Raycity.exe "testuser|0|0|0|0|0|0|00112233445566778899aabbccddeeff" "0"`
4. 채널 주소는 `Raycity.0m`의 `channel ip/port`로 결정된다(로컬 서버에 맞게 수정)

## 주의

- 이 패치본은 **언패킹/재빌드된 이미지**를 기반으로 한다. 원본 패킹 exe와 동일 동작을 보이지만, 재빌드 특성상 `.data` 초기 상태가 스냅샷 기반이라 장시간 플레이/특정 기능에서 원본과 다를 수 있다.
- GameGuard를 완전히 우회하므로 온라인 서비스에서는 사용할 수 없다(현재는 서비스 종료).
- 원본 `Raycity.exe`(패킹)는 그대로 보존되어 있다.
