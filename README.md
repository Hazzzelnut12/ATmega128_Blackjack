# ATmega128 Blackjack

ATmega128 MCU로 카지노 규칙을 따르는 블랙잭 게임 구현.  
추가 소자 없이 **인터럽트 기반 FSM + 소프트웨어 PWM**으로 실시간 반응성 확보.

---

## Hardware

| 핀 | 방향 | 역할 |
|-----|------|------|
| PORTA | 출력 | 7-Segment 세그먼트 데이터 (a~g + DP) |
| PC0~3 | 출력 | 4자리 7-Segment 자릿수 선택 (Active Low) |
| PC7 | 출력 | 부저 — Software PWM |
| PD0 (INT0) | 입력 | Hit / Game Start 버튼 |
| PD1 (INT1) | 입력 | Stand 버튼 |
| PG0 | 출력 | 승리 LED |
| PG1 | 출력 | 패배 LED |

7-Segment 2자리(좌) = 플레이어 점수, 2자리(우) = 딜러 점수.  
Ace 보유 시 해당 자리 DP가 0.5초 주기로 점멸.

---

## Game Rules

- 시작 시 플레이어 2장, 딜러 1장
- **Hit** (INT0): 카드 추가 / **Stand** (INT1): 턴 종료
- Ace = 11, 버스트 시 자동으로 1로 강등
- **SOFT17**: 딜러가 Ace 포함 17이면 추가 드로우
- **Natural Blackjack** 우선 판정 (일반 21보다 우선)
- 10초 턴 타이머 — 1초마다 틱 소리, 타임아웃 시 패배

---

## Implementation

### FSM (Finite State Machine)

```
ST_READY → ST_PLAYER → ST_DEALER → ST_RESULT → ST_READY
```

### Timer0 ISR (1ms)

- Prescaler 64 → `TCNT0 = 6` → 1ms overflow
- ISR 내에서: 절대 시간(`g_ms_tick`) 누적 + 4자리 멀티플렉싱 + Ace DP 점멸
- `_delay_ms()` 블로킹 중에도 인터럽트 발생 → 소리 재생 중 화면 정상 유지

### PORTC 충돌 해결 (자릿수 선택 vs 부저)

PC0~3(자릿수)과 PC7(부저)이 같은 포트 공유 → ISR에서 비트 마스킹으로 보존:

```c
unsigned char current_portc = PORTC & 0x80;       // PC7 상태 저장
unsigned char digit_mask = ~(0x01 << idx) & 0x0F; // 자릿수 선택
PORTC = current_portc | digit_mask;                // PC7 유지 + 자릿수 변경
```

### Software PWM (부저)

하드웨어 PWM 없이 반주기 수동 토글로 음계 생성:

```c
void tone(int freq, int ms) {
    long cycles  = (long)freq * ms / 1000;
    long half_us = 1000000 / (2 * freq);
    for (long i = 0; i < cycles; i++) {
        PORTC |= 0x80;
        for (int t = 0; t < half_us; t += 10) _delay_us(10);
        PORTC &= ~0x80;
        for (int t = 0; t < half_us; t += 10) _delay_us(10);
    }
}
```

### Shuffle (Fisher-Yates)

ATmega128은 하드웨어 RNG 미탑재 → 플레이어가 버튼을 누르는 시점의 `g_ms_tick` (1ms 누적) 을 시드로 사용:

```c
int r = (g_ms_tick + (i * 3)) % 52;
```

---

## Build

- **Tool**: Microchip Studio (Atmel Studio)
- **Target**: ATmega128, 16MHz
- **Entry**: `Sourcecode/main.c`

---

## Limitations

- 버튼 디바운싱 미구현
- 셔플 시드가 통계적 품질이 낮은 의사난수
