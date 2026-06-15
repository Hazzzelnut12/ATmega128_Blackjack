/*
 * Blackjack_Final_Deck.c
 * Description: ATmega128 Blackjack
 * 목표 : 52장의 카드 덱, 매 게임마다 shuffle
 * 게임 rule :
 * 1) 시작 시 플레이어 카드 2장, 딜러 1장 카드 받음
 * 2-1) 플레이어는 1번 버튼을 누르면 카드를 뽑음, 2번 버튼을 누르면 턴을 종료함
 * 2-2) 카드를 뽑을 때 21 초과 시 burst, 게임 종료
		스피커로 효과음 재생
 * 2-3) 딜러는 플레이어 턴이 종료되면 카드를 뽑음, Soft 17 규칙을 따름
		Soft17 : 17 미만이면 카드를 뽑음, Ace를 포함한 17이면 카드를 뽑음, 그 외엔 카드를 뽑지 않고 턴 종료
 * 2-4) 카드가 21과 더 가까운 사람이 승리, 수가 같다면 무승부
 * 2-5 Ace와 10으로 21을 만든 경우(블랙잭), 같은 21이어도 블랙잭인 쪽이 우승. 블랙잭끼리는 무승부
 * 3-1) Ace 규칙 : 플레이어와 딜러 모두 Ace를 보유하면 7segment의 dp가 blinking. 총 2개까지 표시 가능
 * 3-2) Ace는 우선 11로 간주되지만, 만약 Burst가 발생한다면 1로 간주할 수 있음.
 * 3-3) Ace가 11에서 1로 간주되면 dp blinking을 멈춤.
 * 4) 플레이어는 한번의 선택동안 10초의 제한시간이 존재. 부저가 10초부터 타임아웃까지 남은 시간을 알림 
 */ 
#define F_CPU 16000000
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
// ==========================================
// 1. 음계, 상수 정의
// ==========================================
#define NOTE_C4 261   // 4옥타브 도
#define NOTE_E4 329   // 4옥타브 미
#define NOTE_G4 392   // 4옥타브 솔
#define NOTE_C5 523   // 5옥타브 도
#define NOTE_E5 659   // 5옥타브 미
#define NOTE_G5 784   // 5옥타브 솔
#define NOTE_C6 1046  // 6옥타브 도
// 게임 상태
#define ST_READY  0  // 대기 화면
#define ST_PLAYER 1  // 플레이어 턴
#define ST_DEALER 2  // 딜러 턴
#define ST_RESULT 3  // 결과 대기
// 7-Segment 패턴 (0~9)
const unsigned char SEG_DATA[] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
// ==========================================
// 2. 전역 변수
// ==========================================
volatile unsigned long g_ms_tick = 0;   // 절대 시간 (1ms 단위)
volatile int game_state = ST_READY;
// 버튼 플래그
volatile int btn0_flag = 0; // Hit & Start
volatile int btn1_flag = 0; // Stand
// 카드 덱
volatile int deck[52];      // 52장 덱 생성
volatile int deck_index = 0;// 현재 뽑을 위치
// 게임 데이터
volatile int p_score = 0;
volatile int p_aces = 0;    // Player Soft Ace count
volatile int d_score = 0;
volatile int d_aces = 0;    // Dealer Soft Ace count
volatile int p_is_bj = 0;	// player black jack 여부 flag
volatile int d_is_bj = 0;	// dealer black jack 여부 flag
// 디스플레이 버퍼
volatile unsigned char disp_digit[4] = {0, 0, 0, 0};
volatile int blink_toggle = 0; // Ace 깜빡임 토글 변수
// ==========================================
// 3. 함수 원형 선언
// ==========================================
void shuffle_deck(void);
int get_next_card(void);
void add_card_player(void);
void add_card_dealer(void);
void update_display(void);
void dealer_logic_run(void);
void determine_winner(void);
void reset_and_start(void);
void sound_effect(int type);
void tone(int freq, int ms);
// ==========================================
// 4. ISR
// ==========================================
// [Timer0] 1ms 주기: 디스플레이 제어 및 시간 카운트
ISR(TIMER0_OVF_vect) {
	TCNT0 = 6;		// 1ms 간격 재설정
	g_ms_tick++;	// 1ms 증가
	// 0.5초마다 깜빡임 상태 반전
	if (g_ms_tick % 500 == 0) blink_toggle = !blink_toggle;
	// --- 디스플레이 멀티플렉싱 ---
	// PC7(스피커)상태 유지, PC0~PC3만 제어
	static int idx = 0;
	unsigned char current_portc = PORTC & 0x80; // 현재 스피커 상태 저장
	// 자릿수 선택 (Segment Enable : Active Low)
	unsigned char digit_mask = ~(0x01 << idx) & 0x0F; // index 만 0으로 만들고, 마지막에 하위 4비트만 남김
	PORTC = current_portc | digit_mask; // 스피커 상태 + 자릿수 선택 적용
	// 숫자 데이터 가져오기
	unsigned char seg_val = SEG_DATA[disp_digit[idx]];
	// Ace 보유 시 DP 점멸 효과
	if (blink_toggle) {
		if (idx <= 1 && p_aces > 0) seg_val |= 0x80; // Player DP On
		if (idx >= 2 && d_aces > 0) seg_val |= 0x80; // Dealer DP On
	}
	PORTA = seg_val;
	idx++;
	if (idx > 3) idx = 0;
}
// [INT0] Hit & Start
ISR(INT0_vect) {
	btn0_flag = 1;
}
// [INT1] Stand
ISR(INT1_vect) {
	btn1_flag = 1;
}
// ==========================================
// 5. Main
// ==========================================
int main(void) {
	// 포트 설정
	DDRA = 0xFF; // Seg output mode
	DDRC = 0xFF; // PC0~3: Digit, PC7: Speaker
	DDRD = 0x00; // INT(버튼) input mode
	DDRG = 0x03; // LED (PG0, PG1) output mode
	// 인터럽트 설정 (Rising Edge)
	EICRA = 0x0F;	// INT0, INT1 Rising Edge detection
	EIMSK = 0x03;	// INT0, INT1 인터럽트 enable
	// 타이머 설정 (Prescaler 64)
	TCCR0 = 0x04;	// 64분주 (16MHz / 64 = 250kHz)
	TCNT0 = 6;		// 256 - 250 = 6 (250번 세면 오버플로우 -> 1ms)
	TIMSK = 0x01;	// 타이머0 오버플로우 인터럽트 허용
	SREG |= 0x80; // Global Interrupt Enable
	// 게임 상태 초기화
	game_state = ST_READY;
	update_display();
	// 타이머 관련 변수
	unsigned long turn_timer_start = 0;
	int last_tick_sec = 0; // 초 단위 틱 소리 체크용

	while (1) {
		// Ready
		if (game_state == ST_READY) {
			PORTG = 0x00; // LED Off
			if (btn0_flag) { // Start
				btn0_flag = 0; 
				reset_and_start();
				// 타이머 초기화
				turn_timer_start = g_ms_tick;
				last_tick_sec = 0;
			}
			btn1_flag = 0; // 대기 중 무시
		}
		// Player turn
		else if (game_state == ST_PLAYER) {
			// 1. 시간 계산 (현재 시간 - 턴 시작 시간)
			unsigned long elapsed_ms = g_ms_tick - turn_timer_start;
			int current_sec = elapsed_ms / 1000; // sec 단위 변환
			// 2. 1초마다 틱 소리 발생
			if (current_sec > last_tick_sec && current_sec < 10) {
				tone(NOTE_G5, 30); // 30ms
				last_tick_sec = current_sec; // 소리 냈음을 기록
			}
			// 3. 10초 타임아웃
			if (elapsed_ms > 10000) {
				PORTG = 0x02;    // 패배 LED
				sound_effect(2); // 패배음
				game_state = ST_RESULT;
			}
			// 4. Hit 버튼
			if (btn0_flag) {
				btn0_flag = 0; 
				p_is_bj = 0; // 블랙잭 자격 박탈
				// 타이머 & 틱 카운터 리셋
				turn_timer_start = g_ms_tick;
				last_tick_sec = 0;
				// 카드 뽑기
				add_card_player();
				sound_effect(4);   
				// 버스트 체크
				if (p_score >= 22) {
					update_display();
					PORTG = 0x02;    // 패배 LED
					sound_effect(2); // 패배음
					game_state = ST_RESULT;
				}
			}
			// 5. Stand 버튼
			if (btn1_flag) {
				btn1_flag = 0;
				sound_effect(4); // 드로우 소리 (턴 넘김)
				game_state = ST_DEALER;
				dealer_logic_run(); // 딜러 턴 진행
			}
		}
		// 결과
		else if (game_state == ST_RESULT) {
			btn0_flag = 0; btn1_flag = 0;
			_delay_ms(2000); // 2초간 결과 유지
			// 자동 초기화 -> 대기 상태로 복귀
			p_score = 0; d_score = 0;
			update_display();
			game_state = ST_READY;
		}
	}
}
// ==========================================
// 6. Helper Function
// ==========================================
// 덱 초기화 및 셔플 (Fisher-Yates 알고리즘 변형)
void shuffle_deck(void) {
	int i, j, k = 0;
	// 1. 덱 생성 (1~13 숫자, 4세트)
	for (i = 0; i < 4; i++) {
		for (j = 1; j <= 13; j++) {
			deck[k++] = j;
		}
	}
	// 2. 섞기 (난수 : g_ms_tick 이용)
	for (i = 0; i < 52; i++) {
		int r = (g_ms_tick + (i * 3)) % 52; // 랜덤 인덱스
		// Swap
		int temp = deck[i];
		deck[i] = deck[r];
		deck[r] = temp;
	}
	deck_index = 0; // 맨 위 카드부터 뽑기
}

int get_next_card(void) {
	if (deck_index >= 52) shuffle_deck(); // 안전장치
	int raw = deck[deck_index++];
	if (raw > 10) return 10; // J,Q,K = 10
	if (raw == 1) return 11; // Ace = 11 (11 가정)
	return raw;
}

void reset_and_start(void) {
	shuffle_deck(); // 매 게임마다 덱 셔플
	p_score = 0; p_aces = 0;
	d_score = 0; d_aces = 0;
	p_is_bj = 0; d_is_bj = 0;
	// 플레이어 2장
	add_card_player();
	add_card_player();
	// 플레이어 블랙잭 여부 확인
	if (p_score == 21) {
		p_is_bj = 1;
	}
	// 딜러 1장
	add_card_dealer();
	sound_effect(0);
	update_display();
	game_state = ST_PLAYER;
}

void add_card_player(void) {
	int card = get_next_card();
	p_score += card;
	if (card == 11) p_aces++; // Soft Ace 추가
	// Ace 강등 로직 (Soft -> Hard)
	while (p_score > 21 && p_aces > 0) {
		p_score -= 10;
		p_aces--;
	}
	update_display();
}

void add_card_dealer(void) {
	int card = get_next_card();
	d_score += card;
	if (card == 11) d_aces++;
	// Ace 강등 로직 (Soft -> Hard)
	while (d_score > 21 && d_aces > 0) {
		d_score -= 10;
		d_aces--;
	}
	update_display();
}

void update_display(void) {
	// Player
	disp_digit[0] = (p_score / 10) % 10;
	disp_digit[1] = (p_score % 10);
	// Dealer
	disp_digit[2] = (d_score / 10) % 10;
	disp_digit[3] = (d_score % 10);
}

void dealer_logic_run(void) {
	// 1. 딜러 두 번째 카드 드로우
    _delay_ms(1000);
    add_card_dealer(); 
    sound_effect(4); // 툭
    update_display();
    // 2. 딜러 블랙잭(Natural 21) 체크
    if (d_score == 21) d_is_bj = 1;
    // 3. 딜러 드로우 루프
    while (1) {
        int is_soft17 = (d_score == 17 && d_aces > 0); // Soft 17 flag
        if (d_score < 17 || is_soft17) {
            _delay_ms(1000);
            add_card_dealer();
            sound_effect(4); 
        } else {
            break; 
        }
    }
    _delay_ms(1000);
    determine_winner();
}

void determine_winner(void) {
	if (d_score > 21) {
		PORTG = 0x01; sound_effect(1); // 딜러 버스트 -> 승리
	}
	// 블랙잭 우선 판정
	else if (p_is_bj && d_is_bj) {
		PORTG = 0x03; sound_effect(3); // 둘다 BJ -> 무승부
	}
	else if (p_is_bj) {
		PORTG = 0x01; sound_effect(1); // 나만 BJ -> 승리
	}
	else if (d_is_bj) {
		PORTG = 0x02; sound_effect(2); // 딜러만 BJ -> 패배
	}
	// 일반 점수 판정
	else if (p_score > d_score) {
		PORTG = 0x01; sound_effect(1);
		} else if (p_score == d_score) {
		PORTG = 0x03; sound_effect(3);
		} else {
		PORTG = 0x02; sound_effect(2);
	}
	game_state = ST_RESULT;
}

void tone(int freq, int ms) {
	long cycles = (long)freq * ms / 1000;
	long half_us = 1000000 / (2 * freq);
	for (long i=0; i<cycles; i++) {
		PORTC |= 0x80; // PC7 High
		for(int t=0; t<half_us; t+=10) _delay_us(10);
		PORTC &= ~0x80; // PC7 Low
		for(int t=0; t<half_us; t+=10) _delay_us(10);
	}
}

void sound_effect(int type) {
	switch (type) {
		case 0: // Start
		tone(NOTE_C5, 100); tone(NOTE_E5, 100);
		break;
		case 1: // Win
		tone(NOTE_C5, 100); tone(NOTE_E5, 100);
		tone(NOTE_G5, 100); tone(NOTE_C6, 400);
		break;
		case 2: // Lose & Burst
		tone(NOTE_G4, 200); tone(NOTE_E4, 200); tone(NOTE_C4, 400);
		break;
		case 3: // Draw
		tone(NOTE_G5, 80); _delay_ms(50);
		tone(NOTE_G5, 80); _delay_ms(50);
		tone(NOTE_G5, 80);
		break;
		case 4: // Hit (카드 놓는 소리)
		tone(NOTE_G4, 50);
		break;
	}
}