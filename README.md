# AXI GPIO Register Map Single File SoC C App

## 프로젝트 개요

AXI GPIO register map, FND 출력, Button 입력, Counter 동작을 하나의 C 파일에 정리한 학습형 SoC 프로젝트입니다.

## 목표 동작

- GPIO register 구조체를 이용해 CR/IDR/ODR에 직접 접근합니다.
- 버튼 입력을 읽어 counter 동작 상태를 제어합니다.
- Counter 값을 FND segment/select 데이터로 변환합니다.
- AXI GPIO output register에 값을 기록해 FND를 표시합니다.

## 기술 스택

| 구분 | 내용 |
| --- | --- |
| 핵심 개념 | AXI4-Lite, register map, volatile, GPIO CR/IDR/ODR, FND scan, bare-metal C |
| 사용 장비 | MicroBlaze SoC, Custom GPIO8 AXI IP, Button, FND |
| 사용 언어 | C, Verilog |
| 개발 도구 | Vivado, Vitis/SDK |

## 시스템 구조

```text
app/main.c
├─ GPIO_TypeDef_t
├─ GPIO_SetMode / GPIO_ReadPin / GPIO_WritePin / GPIO_WritePort
├─ FND display functions
├─ Button input functions
├─ UpCounter state machine
└─ main loop

ip_hdl
└─ GPIO8_v1_0 / GPIO8_v1_0_S00_AXI
```

- `GPIO_TypeDef_t`: GPIO register map을 C struct로 표현합니다.
- `GPIO_SetMode`: CR register를 통해 입출력 방향을 설정합니다.
- `GPIO_ReadPin`: IDR register에서 버튼 입력을 읽습니다.
- `GPIO_WritePort`: ODR register에 FND 출력 값을 기록합니다.
- `main.c`: register 정의부터 응용 로직까지 한 파일에서 전체 흐름을 보여줍니다.

## 데이터 흐름

```text
GPIO register map 정의
→ Button IDR read
→ Counter state update
→ FND digit split / segment encode
→ GPIO ODR write
→ FND 출력
```

## 비고

이 프로젝트는 코드 계층화를 보여주기보다는, AXI peripheral을 C에서 어떤 주소와 register 구조로 제어하는지 명확히 보여주는 용도입니다.
