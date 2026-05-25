#include <stdint.h>
#include "sleep.h"

/*
 * 0428_homework 단일 파일 정리본
 *
 * 기존 프로젝트에서 나뉘어 있던 GPIO, FND, Button, Counter 기능을
 * main.c 한 파일에 모아 전체 흐름을 확인할 수 있도록 구성하였다.
 *
 * 정리 범위
 * 1. GPIO 메모리맵 주소
 * 2. GPIO 레지스터 구조
 * 3. 핀 비트마스크
 * 4. GPIO 제어 함수
 * 5. FND 표시 함수
 * 6. 버튼 입력 함수
 * 7. UpCounter 상태머신
 * 8. main 반복 구조
 */

/*===========================================================================
 * 1. GPIO memory map
 *===========================================================================*/

/*
 * GPIO IP는 MicroBlaze 주소 공간에 레지스터 형태로 연결된다.
 * 각 GPIO 포트는 CR, IDR, ODR 레지스터를 가진 것으로 정의하였다.
 *
 * CR  : 핀 방향 설정 레지스터
 * IDR : 입력 데이터 레지스터
 * ODR : 출력 데이터 레지스터
 *
 * volatile은 컴파일러가 하드웨어 레지스터 접근을 임의로 최적화하지
 * 않도록 하기 위해 사용한다.
 */
typedef struct {
	volatile uint32_t CR;
	volatile uint32_t IDR;
	volatile uint32_t ODR;
} GPIO_TypeDef_t;

#define GPIOA_BASE_ADDR 0x44A00000
#define GPIOB_BASE_ADDR 0x44A10000

#define GPIOA ((GPIO_TypeDef_t *)GPIOA_BASE_ADDR)
#define GPIOB ((GPIO_TypeDef_t *)GPIOB_BASE_ADDR)

/*
 * 구조체 멤버가 uint32_t이므로 레지스터 주소는 4바이트 단위로 증가한다.
 *
 * GPIOA->CR  : 0x44A00000
 * GPIOA->IDR : 0x44A00004
 * GPIOA->ODR : 0x44A00008
 *
 * GPIOB->CR  : 0x44A10000
 * GPIOB->IDR : 0x44A10004
 * GPIOB->ODR : 0x44A10008
 */

/*===========================================================================
 * 2. Pin bit masks
 *===========================================================================*/

/*
 * PIN_0 ~ PIN_7은 주소가 아니라 레지스터 내부의 bit 위치를 나타내는
 * 비트마스크이다. 예를 들어 PIN_4는 bit4를 의미한다.
 *
 * GPIOA->ODR |= PIN_4
 * 위 코드는 GPIOA의 ODR 레지스터에서 bit4를 1로 만든다.
 */
#define PIN_0 0x01
#define PIN_1 0x02
#define PIN_2 0x04
#define PIN_3 0x08
#define PIN_4 0x10
#define PIN_5 0x20
#define PIN_6 0x40
#define PIN_7 0x80

#define INPUT  0
#define OUTPUT 1

#define RESET 0
#define SET   1

/*===========================================================================
 * 3. GPIO HAL
 *===========================================================================*/

/*
 * GPIO_SetMode
 * CR 레지스터의 해당 bit를 설정하여 핀 방향을 결정한다.
 * 현재 설계에서는 bit가 1이면 출력, 0이면 입력으로 사용한다.
 */
static void GPIO_SetMode(GPIO_TypeDef_t *GPIOx, uint32_t pinMask, int dir)
{
	if (dir == OUTPUT) {
		GPIOx->CR |= pinMask;
	}
	else {
		GPIOx->CR &= ~pinMask;
	}
}

/*
 * GPIO_WritePin
 * ODR 레지스터의 특정 bit만 변경한다.
 */
static void GPIO_WritePin(GPIO_TypeDef_t *GPIOx, uint32_t pinMask, int level)
{
	if (level == SET) {
		GPIOx->ODR |= pinMask;
	}
	else {
		GPIOx->ODR &= ~pinMask;
	}
}

/*
 * GPIO_ReadPin
 * IDR 레지스터에서 특정 bit의 입력 상태를 읽는다.
 */
static uint32_t GPIO_ReadPin(GPIO_TypeDef_t *GPIOx, uint32_t pinMask)
{
	return (GPIOx->IDR & pinMask) ? 1 : 0;
}

/*
 * GPIO_WritePort
 * ODR 레지스터 전체에 값을 쓴다.
 * FND segment 출력처럼 여러 bit를 한 번에 바꿀 때 사용한다.
 */
static void GPIO_WritePort(GPIO_TypeDef_t *GPIOx, uint32_t data)
{
	GPIOx->ODR = data;
}

/*===========================================================================
 * 4. Simple time functions
 *===========================================================================*/

/*
 * millisTick은 소프트웨어에서 증가시키는 시간 기준값이다.
 * main loop에서 1ms마다 millis_inc를 호출하는 구조로 사용한다.
 */
static uint32_t millisTick = 0;

static uint32_t millis(void)
{
	return millisTick;
}

static void millis_inc(void)
{
	millisTick++;
}

static void delay_ms(uint32_t msec)
{
	usleep(msec * 1000);
}

/*===========================================================================
 * 5. FND driver
 *===========================================================================*/

/*
 * GPIOA는 FND 자리 선택 COM 핀으로 사용한다.
 * GPIOB는 7-segment font 출력 핀으로 사용한다.
 */
#define FND_COM_PORT  GPIOA
#define FND_FONT_PORT GPIOB

#define FND_COM_1 PIN_0
#define FND_COM_2 PIN_1
#define FND_COM_3 PIN_2
#define FND_COM_4 PIN_3

#define SEG_A  PIN_0
#define SEG_B  PIN_1
#define SEG_C  PIN_2
#define SEG_D  PIN_3
#define SEG_E  PIN_4
#define SEG_F  PIN_5
#define SEG_G  PIN_6
#define SEG_DP PIN_7

/*
 * 현재 FND COM 핀은 active-low 기준으로 사용한다.
 * 따라서 RESET이 켜짐, SET이 꺼짐이다.
 */
#define FND_ON  RESET
#define FND_OFF SET

static uint16_t fndNumData = 0;
/*
 * FND 표시 제어를 숫자 데이터, 자리 표시 여부, DP 표시 여부로 분리하였다.
 * 선택 자리 점멸과 중앙 DP 점멸을 구현하려면 자리별 제어 정보가 필요하기 때문이다.
 *
 * fndDigitData   : 각 자리에 표시할 숫자
 * fndDigitEnable : 0이면 해당 자리의 segment 출력을 끈다.
 * fndDpEnable    : 1이면 해당 자리의 DP를 켠다.
 *
 * 배열 인덱스는 FND 스캔 순서를 기준으로 한다.
 * [0] = 오른쪽 1의 자리, [1] = 오른쪽 10의 자리,
 * [2] = 왼쪽 1의 자리, [3] = 왼쪽 10의 자리
 */
static uint8_t fndDigitData[4] = {0, 0, 0, 0};
static uint8_t fndDigitEnable[4] = {1, 1, 1, 1};
static uint8_t fndDpEnable[4] = {0, 0, 0, 0};

/*
 * common-anode 방식의 7-segment font 값이다.
 * 값이 0인 segment가 켜지는 구조로 사용한다.
 */
static const uint8_t fndFont[10] = {
	0xC0,
	0xF9,
	0xA4,
	0xB0,
	0x99,
	0x92,
	0x82,
	0xF8,
	0x80,
	0x90
};

static void FND_Init(void)
{
	GPIO_SetMode(FND_COM_PORT, FND_COM_1 | FND_COM_2 | FND_COM_3 | FND_COM_4, OUTPUT);
	GPIO_SetMode(FND_FONT_PORT, SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G | SEG_DP, OUTPUT);
}

static void FND_AllOff(void)
{
	GPIO_WritePin(FND_COM_PORT, FND_COM_1 | FND_COM_2 | FND_COM_3 | FND_COM_4, FND_OFF);
}

/*
 * 표시할 숫자를 저장한다.
 * 실제 출력은 FND_DispDigit에서 한 자리씩 처리한다.
 */
static void FND_SetNum(uint16_t num)
{
	fndNumData = num % 10000;

	/*
	 * 일반 숫자 표시 함수도 자리별 표시 버퍼를 갱신하도록 구성하였다.
	 * 시계 기능은 주로 FND_SetMmSs()를 사용하지만, 초기 표시값 설정에 이 함수가 사용된다.
	 */
	fndDigitData[0] = fndNumData % 10;
	fndDigitData[1] = (fndNumData / 10) % 10;
	fndDigitData[2] = (fndNumData / 100) % 10;
	fndDigitData[3] = (fndNumData / 1000) % 10;
	fndDigitEnable[0] = 1;
	fndDigitEnable[1] = 1;
	fndDigitEnable[2] = 1;
	fndDigitEnable[3] = 1;
	fndDpEnable[0] = 0;
	fndDpEnable[1] = 0;
	fndDpEnable[2] = 0;
	fndDpEnable[3] = 0;
}

static void FND_SetMmSs(uint8_t minute, uint8_t second)
{
	/*
	 * FND 스캔은 오른쪽 자리부터 진행되므로 표시 버퍼도 오른쪽 자리부터 저장한다.
	 * 화면 기준으로는 [3][2] : [1][0] 형태가 되어 MM:SS 형식으로 표시된다.
	 */
	fndDigitData[0] = second % 10;
	fndDigitData[1] = second / 10;
	fndDigitData[2] = minute % 10;
	fndDigitData[3] = minute / 10;
}

static void FND_SetDigitEnable(uint8_t digitIndex, uint8_t enable)
{
	if (digitIndex < 4) {
		fndDigitEnable[digitIndex] = enable;
	}
}

static void FND_SetDpEnable(uint8_t digitIndex, uint8_t enable)
{
	if (digitIndex < 4) {
		fndDpEnable[digitIndex] = enable;
	}
}

/*
 * digitIndex에 해당하는 COM 핀 하나만 켜고 segment 값을 출력한다.
 */
static void FND_DisplayOneDigit(uint8_t digitIndex, uint8_t number)
{
	uint32_t comPin;
	uint8_t fontData;

	switch (digitIndex)
	{
	case 0:
		comPin = FND_COM_1;
		break;
	case 1:
		comPin = FND_COM_2;
		break;
	case 2:
		comPin = FND_COM_3;
		break;
	default:
		comPin = FND_COM_4;
		break;
	}

	FND_AllOff();
	if (!fndDigitEnable[digitIndex]) {
		/*
		 * 선택 자리 점멸은 숫자 값을 변경하지 않고,
		 * 해당 자리 스캔 시점에 segment 출력을 모두 끄는 방식으로 구현한다.
		 */
		GPIO_WritePort(FND_FONT_PORT, 0xFF);
	}
	else {
		fontData = fndFont[number];
		if (fndDpEnable[digitIndex]) {
			/*
			 * 현재 FND는 segment bit가 0일 때 켜지는 active-low 방식이다.
			 * 따라서 DP를 켜기 위해 SEG_DP bit를 0으로 설정한다.
			 */
			fontData &= ~SEG_DP;
		}
		GPIO_WritePort(FND_FONT_PORT, fontData);
	}
	GPIO_WritePin(FND_COM_PORT, comPin, FND_ON);
}

/*
 * FND는 4자리를 동시에 출력하지 않고 한 자리씩 빠르게 갱신한다.
 * 이 함수가 반복적으로 호출되면 사람 눈에는 4자리가 동시에 표시되는
 * 것처럼 보인다.
 */
static void FND_DispDigit(void)
{
	static uint8_t scanIndex = 0;

	FND_DisplayOneDigit(scanIndex, fndDigitData[scanIndex]);
	scanIndex = (scanIndex + 1) % 4;
}

/*===========================================================================
 * 6. Button driver
 *===========================================================================*/

typedef enum {
	BUTTON_RELEASED = 0,
	BUTTON_PUSHED
} button_state_t;

typedef enum {
	BUTTON_NO_ACT = 0,
	BUTTON_ACT_RELEASED,
	BUTTON_ACT_PUSHED
} button_act_t;

typedef struct {
	GPIO_TypeDef_t *GPIOx;
	uint32_t pinMask;
	button_state_t prevState;
} Button_t;

static void Button_Init(Button_t *button, GPIO_TypeDef_t *GPIOx, uint32_t pinMask)
{
	GPIO_SetMode(GPIOx, pinMask, INPUT);

	button->GPIOx = GPIOx;
	button->pinMask = pinMask;
	button->prevState = BUTTON_RELEASED;
}

/*
 * 버튼 입력은 현재 상태와 이전 상태를 비교하여 event로 변환한다.
 * 버튼 값이 1이면 눌림으로 판단하는 active-high 구조이다.
 *
 * BUTTON_ACT_PUSHED   : RELEASED에서 PUSHED로 바뀐 순간
 * BUTTON_ACT_RELEASED : PUSHED에서 RELEASED로 바뀐 순간
 * BUTTON_NO_ACT       : 상태 변화 없음
 */
static button_act_t Button_GetState(Button_t *button)
{
	button_state_t curState = GPIO_ReadPin(button->GPIOx, button->pinMask) ? BUTTON_PUSHED : BUTTON_RELEASED;

	if (button->prevState == BUTTON_RELEASED && curState == BUTTON_PUSHED)
	{
		delay_ms(5);
		if (GPIO_ReadPin(button->GPIOx, button->pinMask)) {
			button->prevState = BUTTON_PUSHED;
			return BUTTON_ACT_PUSHED;
		}
	}
	else if (button->prevState == BUTTON_PUSHED && curState == BUTTON_RELEASED)
	{
		delay_ms(5);
		if (!GPIO_ReadPin(button->GPIOx, button->pinMask)) {
			button->prevState = BUTTON_RELEASED;
			return BUTTON_ACT_RELEASED;
		}
	}

	return BUTTON_NO_ACT;
}

/*===========================================================================
 * 7. Clock app
 *===========================================================================*/

static uint8_t clockMinute = 0;
static uint8_t clockSecond = 0;

typedef enum {
	APP_MODE_TIME_SET = 0,
	APP_MODE_TIMER
} app_mode_t;

/*
 * clockRun은 타이머의 동작 상태를 나타낸다.
 * 0이면 일시정지 및 시간 설정 상태이고, 1이면 재생 상태이다.
 *
 * clockSelect는 일시정지 상태에서 수정할 자리를 의미한다.
 * 사용자가 보는 왼쪽부터 0, 1, 2, 3으로 번호를 부여하였다.
 * 0 = 분 10의 자리, 1 = 분 1의 자리, 2 = 초 10의 자리, 3 = 초 1의 자리
 */
static uint8_t clockRun = 0;
static uint8_t clockSelect = 0;
static app_mode_t appMode = APP_MODE_TIME_SET;

static void Clock_UpdateDisplay(void)
{
	uint8_t i;
	uint8_t blinkOn = ((millis() / 500) % 2) ? 1 : 0;

	/*
	 * 매 루프마다 현재 minute/second 값을 기준으로 표시 버퍼를 다시 구성한다.
	 * 이 방식은 버튼 조작이나 시간 증가가 발생했을 때 표시값을 즉시 반영할 수 있다.
	 */
	FND_SetMmSs(clockMinute, clockSecond);

	/* 모든 자리와 DP 상태를 기본값으로 초기화한 뒤 필요한 효과만 다시 적용한다. */
	for (i = 0; i < 4; i++) {
		FND_SetDigitEnable(i, 1);
		FND_SetDpEnable(i, 0);
	}

	if (clockRun) {
		/*
		 * 재생 상태에서는 중앙 구분점 역할을 하는 DP를 0.5초 주기로 점멸시킨다.
		 * MM:SS 형태를 표현하기 위해 왼쪽 1의 자리([2]) DP를 중앙 점으로 사용하였다.
		 */
		FND_SetDpEnable(2, blinkOn);
	}
	else if (appMode == APP_MODE_TIME_SET) {
		/*
		 * 일시정지 상태에서는 중앙 DP를 계속 켜고, 선택된 숫자 자리만 점멸시킨다.
		 * 이를 통해 현재 수정 대상인 자리를 사용자가 확인할 수 있다.
		 * clockSelect는 왼쪽 기준이고 표시 버퍼는 오른쪽 기준이므로 3 - clockSelect로 변환한다.
		 */
		FND_SetDpEnable(2, 1);
		FND_SetDigitEnable(3 - clockSelect, blinkOn);
	}
	else {
		/* 타이머 모드의 일시정지 상태에서는 선택 자리 점멸 없이 현재 시간만 표시한다. */
		FND_SetDpEnable(2, 1);
	}
}

static void Clock_Init(void)
{
	clockMinute = 0;
	clockSecond = 0;
	clockRun = 0;
	clockSelect = 0;
	appMode = APP_MODE_TIME_SET;
	FND_SetNum(0);
}

static void Clock_Update(void)
{
	static uint32_t prevClockTime = 0;

	/* 1초가 경과하기 전에는 시간값을 갱신하지 않는다. */
	if (millis() - prevClockTime < 1000) {
		return;
	}

	prevClockTime = millis();

	/* 일시정지 상태에서는 표시만 유지하고 시간 증가는 수행하지 않는다. */
	if (!clockRun) {
		return;
	}

	/* 재생 상태에서 1초마다 second를 증가시키고, 60초가 되면 minute로 자리올림한다. */
	clockSecond++;
	if (clockSecond >= 60) {
		clockSecond = 0;
		clockMinute++;
	}

	if (clockMinute >= 60) {
		clockMinute = 0;
	}
}

static void Clock_MoveSelect(int8_t dir)
{
	/*
	 * 선택 버튼 입력에 따라 수정 대상 자리를 이동한다.
	 * 선택 범위는 4자리이므로 modulo 연산을 사용해 양끝에서 순환하도록 처리한다.
	 */
	if (dir > 0) {
		clockSelect = (clockSelect + 1) % 4;
	}
	else {
		clockSelect = (clockSelect + 3) % 4;
	}
}

static void Clock_Reset(void)
{
	clockMinute = 0;
	clockSecond = 0;
	clockRun = 0;
}

static void Clock_ChangeSelectedDigit(int8_t dir)
{
	/*
	 * 선택된 한 자리만 수정하기 위해 MM:SS 값을 네 개의 십진수 자리로 분리한다.
	 * 수정이 끝난 뒤에는 다시 minute, second 값으로 조합한다.
	 */
	uint8_t minute10 = clockMinute / 10;
	uint8_t minute1 = clockMinute % 10;
	uint8_t second10 = clockSecond / 10;
	uint8_t second1 = clockSecond % 10;

	switch (clockSelect)
	{
	case 0:
		/* 분 10의 자리는 0~5 범위로 제한한다. */
		minute10 = (minute10 + 6 + dir) % 6;
		break;

	case 1:
		/* 분 1의 자리는 0~9 범위로 순환한다. */
		minute1 = (minute1 + 10 + dir) % 10;
		break;

	case 2:
		/* 초 10의 자리는 0~5 범위로 제한한다. */
		second10 = (second10 + 6 + dir) % 6;
		break;

	default:
		/* 초 1의 자리는 0~9 범위로 순환한다. */
		second1 = (second1 + 10 + dir) % 10;
		break;
	}

	clockMinute = (minute10 * 10) + minute1;
	clockSecond = (second10 * 10) + second1;
}

static void Clock_Execute(button_act_t leftButton,
						  button_act_t centerButton,
						  button_act_t upButton,
						  button_act_t downButton)
{
	/*
	 * 아래 버튼은 시간 설정 모드와 타이머 모드를 전환하는 모드 버튼으로 사용한다.
	 * 모드를 전환할 때는 실행 중이던 타이머를 정지시켜 조작 상태를 명확히 한다.
	 */
	if (downButton == BUTTON_ACT_PUSHED) {
		appMode = (appMode == APP_MODE_TIME_SET) ? APP_MODE_TIMER : APP_MODE_TIME_SET;
		clockRun = 0;
	}

	/*
	 * 가운데 버튼은 시작/일시정지 버튼이다.
	 * 시간 설정 모드에서 시작하면 타이머 모드로 전환한 뒤 실행 상태로 변경한다.
	 */
	if (centerButton == BUTTON_ACT_PUSHED) {
		if (appMode == APP_MODE_TIME_SET) {
			appMode = APP_MODE_TIMER;
		}
		clockRun = clockRun ? 0 : 1;
	}

	if (appMode == APP_MODE_TIME_SET) {
		/*
		 * 시간 설정 모드에서는 선택 버튼으로 수정할 자리를 순환 선택한다.
		 * 위 버튼은 선택된 자리의 값을 증가시키는 순환 다이얼처럼 동작한다.
		 */
		clockRun = 0;

		if (leftButton == BUTTON_ACT_PUSHED) {
			Clock_MoveSelect(1);
		}

		if (upButton == BUTTON_ACT_PUSHED) {
			Clock_ChangeSelectedDigit(1);
		}
	}
	else {
		/*
		 * 타이머 모드에서는 위 버튼을 초기화 버튼으로 사용한다.
		 * 시작/일시정지는 위에서 처리한 가운데 버튼 입력으로 제어한다.
		 */
		if (upButton == BUTTON_ACT_PUSHED) {
			Clock_Reset();
		}
	}

	Clock_Update();
	Clock_UpdateDisplay();
}

/*===========================================================================
 * 9. App
 *===========================================================================*/

static Button_t btnLeft;
static Button_t btnCenter;
static Button_t btnUp;
static Button_t btnDown;

static void App_Init(void)
{
	FND_Init();

	/*
	 * 버튼 핀은 기능 기준으로 매핑한다.
	 * PIN_4 = Select, PIN_5 = Center, PIN_6 = Up, PIN_7 = Down
	 */
	Button_Init(&btnLeft, GPIOA, PIN_4);
	Button_Init(&btnCenter, GPIOA, PIN_5);
	Button_Init(&btnUp, GPIOA, PIN_6);
	Button_Init(&btnDown, GPIOA, PIN_7);

	Clock_Init();
}

static void App_Execute(void)
{
	/*
	 * 버튼 입력은 App 계층에서 한 번만 읽고, 생성된 이벤트를 Clock 계층으로 전달한다.
	 * 입력 처리 위치를 통일하면 이후 기능이 추가되어도 버튼 처리 흐름을 유지하기 쉽다.
	 */
	button_act_t leftButton = Button_GetState(&btnLeft);
	button_act_t centerButton = Button_GetState(&btnCenter);
	button_act_t upButton = Button_GetState(&btnUp);
	button_act_t downButton = Button_GetState(&btnDown);

	FND_DispDigit();

	Clock_Execute(leftButton, centerButton, upButton, downButton);
}

/*===========================================================================
 * 10. main
 *===========================================================================*/

/*
 * main은 초기화 후 1ms 주기로 Clock 애플리케이션을 반복 실행한다.
 */
int main(void)
{
	App_Init();

	while (1)
	{
		App_Execute();

		millis_inc();
		delay_ms(1);
	}

	return 0;
}
