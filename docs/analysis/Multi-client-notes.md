# Raycity627KR-multi.exe — 멀티클라이언트(다중 세션) 패치

## 결과 (실측)

같은 실행 파일로 **3개 인스턴스 동시 실행 성공**.

| 인스턴스 | PID | 창 | 메모리 |
| --- | --- | --- | --- |
| A | 2484 | Raycity (응답 정상) | 312 MB |
| B | 13548 | Raycity (응답 정상) | 314 MB |
| C | 10616 | Raycity (응답 정상) | 303 MB |

GameGuard/GameMon 프로세스 **0개**, 세 인스턴스 모두 서버/채널(로그인) 화면 유지.

## 단일 인스턴스 강제의 정체 (Frida 실측)

새 인스턴스(B)가 시작할 때 기존 인스턴스(A)를 **죽이고** 있었습니다.

```
OpenProcess(0x1(PROCESS_TERMINATE), 0, 0x1A10)   ← 0x1A10 = A의 PID
  복귀 0x4D975A
TerminateProcess(hProcess=0x4A0, uExitCode=0)     ← 0x4D9771
  stack: 0x4D9777 → 0xD6B417 → 0xD6D094 → 0x4D822E → 0xD5C02D → BaseThreadInitThunk
```

그리고 뮤텍스(`xSharedMemOnceMutex`)가 이미 존재할 때 **5초 대기 후 스스로 종료**하는 분기도 있었습니다.

```
0x4D98CA call GetLastError
0x4D98D0 cmp eax, 0B7h          ; ERROR_ALREADY_EXISTS
0x4D98D5 jnz 0x4D991B
0x4D98D7 push 0x1388            ; 5000 ms
0x4D98E2 call WaitForSingleObject
0x4D98E8 cmp eax, 102h          ; WAIT_TIMEOUT
0x4D98ED jnz 0x4D991B           ; ← 타임아웃이면 계속 (원래: return 0 = 종료)
```

## 패치 (총 2곳, 8바이트)

| # | 파일 오프셋 | VA | 변경 | 의미 |
| --- | --- | --- | --- | --- |
| 1 | `0xD8B71` | `0x4D9771` | `FF 15 C4 20 06 01` → `90×6` | 기존 인스턴스 **TerminateProcess 호출 제거** |
| 2 | `0xD8CED` | `0x4D98ED` | `75 2C` → `EB 2C` | 뮤텍스 5초 타임아웃 시 **종료 대신 계속 진행** |

기반은 GameGuard 제거 검증본(`Raycity627KR-noguard.exe`, `1FD03E9B…`)이며,
그 두 패치만 추가한 것이 최종 멀티 빌드입니다.

## 파일

| 파일 | SHA-256 |
| --- | --- |
| `Raycity627KR-multi.exe` (14,256,128 bytes) | `E828F99A3404272946766D80938115A1805EB962E02B9FF76BB378E506060C1F` |

## 사용법

1. 클라이언트 폴더의 `Raycity.exe` 백업
2. `Raycity627KR-multi.exe` → `Raycity.exe`로 이름 변경해 배치
3. 인수 2개로 실행, 원하는 수만큼 반복
   ```
   Raycity.exe "testuser|0|0|0|0|0|0|00112233445566778899aabbccddeeff" "0"
   ```
4. 각각 별도 창/세션으로 실행됨

## 주의

- 공유메모리(`xSharedMemShare`, `xSharedMemOnceMutex`, `xSharedMemCommEvent0/1`,
  `xSharedMemAttachEvent0/1`)는 여전히 인스턴스끼리 공유됩니다. 클라이언트는 각자 독립 실행되지만,
  이 IPC는 원래 런처/웹 연동용이라 개인 서버 환경에서는 영향이 없습니다.
- **서버 측**에서 동일 계정/동일 IP의 중복 세션을 거부하면 서버 정책도 함께 풀어야 합니다.
- GameGuard는 사용하지 않습니다(온라인 서비스에서는 사용 불가).
