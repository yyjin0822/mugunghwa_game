# 무궁화 꽃이 피었습니다 상위설계서

| 항목 | 내용 |
|---|---|
| 프로젝트명 | 무궁화 꽃이 피었습니다 (초음파 센서 기반 움직임 감지 게임) |
| 대상 보드 | Raspberry Pi 5 (커널 6.6.62+rpt-rpi-2712) |
| 구성 | 커널 모듈 1개 (`mugunghwa.ko`, 소스 5개) + 게임 프로그램 1개 (`game`) |
| 문서 버전 | v1.5 (최종 구현 반영) |
| 저장소 | https://github.com/yyjin0822/mugunghwa_game |

## 1. 개요와 게임 규칙

무궁화 꽃이 피었습니다.
술래(초음파 센서)의 눈을 피해 다가가 친구를 구출하는 게임이다. Raspberry Pi에서 직접 작성한 디바이스 드라이버로 동작하며, 화면 출력은 터미널 텍스트만 사용한다. 목숨은 2개이고 게임은 최대 5라운드로 진행한다.

### 상태

| 상태 | 동작 | 다음 상태 |
|---|---|---|
| READY | 목숨 LED 2개 켜기, 시작 키 대기. 시작 키를 누르면 3초 카운트다운 | 시작 키 → SINGING |
| SINGING | 랜덤한 빠르기로 노래 연주, 이동 가능. 30% 확률로 페이크 | 노래 끝 → TURNING (마지막 라운드는 LOSE) |
| TURNING | 감시 LED 켜고 0.3초 유예 | 기준 거리 저장 → WATCHING |
| WATCHING | 3초 동안 감시 | 통과 또는 걸림 → SINGING (목숨 0 또는 5라운드 종료 시 LOSE) |
| WIN | 승리음, LED 3개 연속 점멸 | READY |
| LOSE | 실패음 | READY |

```
READY ──시작 키──▶ SINGING ──노래 끝──▶ TURNING ──0.3초──▶ WATCHING
  ▲                  │  ▲                                     │
  │             구출 │  └──── 통과/걸림(라운드+1) ────────────┘
  │                  ▼          (목숨 0 또는 5라운드 종료)         │
  ├───── WIN ◀───────┘                                          ▼
  └───── LOSE ◀─────────────────────────────────────────────────┘
```

- 노래 빠르기: 매 라운드 기본 음 길이의 40~99% 중 랜덤.
- 페이크: 30% 확률로 노래 앞 두 음("무궁")만 연주하고 감시 LED를 1.0~1.6초(랜덤) 켰다 끈 뒤, 0.3초 쉬고 노래를 처음부터 다시 연주한다. 페이크 중 움직여도 벌칙은 없다. 말그대로 페이크이다.
- 걸림: 감시 중 거리가 기준에서 3cm 넘게 변하면 목숨이 1개 줄고 걸림음이 난다. 그 감시는 바로 끝나고 라운드가 하나 지난다.
- 승리: SINGING 중에 센서 5cm 이내에서 구출 키를 누른다.
- 패배: 목숨이 0이 되거나, 5라운드 안에 구출하지 못한다. 마지막(5번째) 라운드는 감시 없이, 노래가 끝나는 즉시 패배한다.
- 4~5라운드 노래 중에는 빨간 감시 LED가 음마다 깜빡여 긴장감을 준다.
- 승리 또는 패배 후에는 READY로 돌아가 다시 시작할 수 있다. 종료는 Ctrl+C.

이동 판정 3cm와 구출 거리 5cm는 센서 시험 후 정한 값이다.

### 상태별 출력

| 상태 | 감시 LED | 목숨 LED | 부저 | 터미널 출력 |
|---|---|---|---|---|
| READY | 꺼짐 | 2개 켜짐 | 무음 | "시작 키를 누르세요", 카운트다운 |
| SINGING | 꺼짐 (4~5라운드는 음마다 깜빡임) | 남은 수만큼 | 노래 | 라운드 정보 |
| TURNING | 켜짐 | 남은 수만큼 | 무음 | "멈춰!" |
| WATCHING | 켜짐 | 남은 수만큼 | 무음 | 기준 거리, 현재 거리 |
| 걸림 | 켜짐 | 1개 꺼짐 | 걸림음 (자식 프로세스) | 남은 목숨 |
| WIN | 3개 연속 점멸 (약 9초) | 3개 연속 점멸 | 승리음 (자식 프로세스) | "승리!" |
| LOSE | 꺼짐 | 꺼짐 | 낮은 실패음 | "패배ㅜ.ㅜ" |

### 게임 설정값

| 이름 | 값 | 의미 |
|---|---|---|
| `RESCUE_DIST_CM` | 5 | 구출 가능 거리 |
| `MOVE_LIMIT_CM` | 3 | 움직임으로 판정하는 변화량 |
| `TURN_DELAY_MS` | 300 | 멈출 시간 |
| `WATCH_MS` | 3000 (고정) | 감시 시간 |
| `MAX_ROUND` | 5 | 최대 라운드 수 |
| `MEASURE_MS` | 60 | 초음파 측정 주기 |
| `FAKE_PERCENT` | 50 | 페이크 확률 |

## 2. 하드웨어 구성

| 항목 | 사양 |
|---|---|
| 보드 | Raspberry Pi 5 (GPIO는 RP1 칩이 담당) |
| 거리 센서 | HC-SR04, Trig 10us 펄스, Echo 폭으로 거리 계산 (cm = us / 58) |
| 출력 | 부저 1개 (PWM), LED 3개 |
| 입력 | 키 2개, 10kΩ 풀업 + 0.1µF |
| 화면 | 터미널 텍스트 |

| 부품 | 역할 | 핀 번호 (GPIO) | 구분 |
|---|---|---|---|
| HC-SR04 trig / echo | 거리와 움직임 감지 | 13 (27) / 38 (20) | 기존 |
| 부저 | 노래와 효과음 (PWM0) | 12 (18) | 기존 |
| 감시 LED (빨강) | 술래가 감시 중 | 11 (17) | 기존 |
| 목숨 LED 1, 2 | 남은 목숨 | 15 (22), 29 (5) | 추가 |
| 스위치 1 | 시작 키 | 36 (16) | 기존 |
| 스위치 2 | 구출 키 | 40 (21) | 추가 |

- echo 출력(5V)은 1kΩ + 2kΩ 전압 분배로 약 3.3V로 낮춘다.
- 키는 10kΩ 풀업 방식이라 누르면 Low가 된다. 0.1µF가 채터링을 줄인다.
- LED는 트랜지스터를 거치며 GPIO가 High일 때 켜진다.
- 회로 구성도는 Claude Doc 원본(v1.4)의 그림을 참고한다.

## 3. 소프트웨어 구조

게임 프로세스 안에서 센서 스레드와 키 스레드가 입력을 맡고, main 스레드가 상태 머신으로 판정과 출력(LED, 노래)을 처리한다. 효과음은 fork()한 자식 프로세스가 맡는다.

```
        game (부모 프로세스)                       자식 프로세스
 ┌──────────────────────────────┐          ┌────────────────────┐
 │ main: 상태 머신, LED, 노래     │ kill()   │ sigwait 대기       │
 │ sensor_task: GET_DIST 60ms   │ ───────▶ │ SIGUSR1 → 걸림음   │
 │ key_task: WAIT_KEY (블로킹)   │ SIGUSR1  │ SIGUSR2 → 승리음   │
 └──────────────┬───────────────┘ SIGUSR2  │ SIGTERM → 종료     │
                │ ioctl            SIGTERM  └─────────┬──────────┘
                ▼                                     │ ioctl (부저)
        /dev/mugunghwa (mugunghwa.ko) ◀───────────────┘
                │
   초음파 · 부저(PWM) · LED 3개 · 키 2개
```

### 계층 구성

| 계층 | 주요 구성 요소 | 역할 |
|---|---|---|
| 응용 (`game.c`) | 상태 머신, 스레드, 시그널, 자식 프로세스 | 게임 규칙과 판정, 텍스트 출력 |
| 인터페이스 (`my_ioctl.h`) | ioctl 명령 번호 | 응용과 드라이버의 약속 |
| 드라이버 (`mg_*.c`) | ioctl, 인터럽트, 대기열, 세마포어, PWM | 장치 입출력. |
| 하드웨어 | 초음파, 부저, LED, 키 | RP1 GPIO에 연결 |

### 스레드 간 통신

- 센서 스레드는 60ms마다 `GET_DIST`로 거리(cm)를 읽어 `g_dist_cm`에 저장한다. 실패하면 -1을 저장한다.
- 키 스레드는 `WAIT_KEY`에서 블로킹하다가 키가 눌리면 `g_key`에 저장한다.
- main은 `get_dist()`와 `take_key()`로 값을 읽는다. `take_key()`는 읽으면서 `g_key`를 -1로 비운다.
- 공유 데이터(`g_dist_cm`, `g_key`)는 `pthread_mutex`(`g_lock`)로 보호한다.

### 시그널

| 시그널 | 방향 | 용도 |
|---|---|---|
| `SIGUSR1` | 부모 → 자식 | 걸림음 재생 |
| `SIGUSR2` | 부모 → 자식 | 승리음 재생 |
| `SIGTERM` | 부모 → 자식 | 자식 종료 |
| `SIGINT` | 터미널 → 부모 | 종료 플래그(`g_quit`) 설정 후 장치를 끄고 종료 (자식은 무시) |

`sigprocmask()`로 `SIGUSR1`, `SIGUSR2`, `SIGTERM`을 막은 뒤 `fork()`한다. 자식은 `sigwait()`로 기다리며, 부모는 `SIGINT`만 `signal()` 핸들러로 받는다.

## 4. 디바이스 드라이버 설계

플랫폼 드라이버 1개가 모든 장치를 관리한다. 디바이스 트리 오버레이에서 레지스터 주소 3개(IO, RIO, PADS), Echo 인터럽트, 부저 PWM(`rp1_pwm0`)을 받는다. `probe()`가 `ioremap()` 후 핀을 설정한다. 문자 장치 주번호 120, 부번호 4이며 `mknod /dev/mugunghwa c 120 4`로 만든다.

| 기능 | 구현 방식 |
|---|---|
| 초음파 트리거 | ioctl(`GET_DIST`) 호출 시 Trig 핀에 10us 펄스 |
| 거리 측정 | `request_irq`로 Echo 양쪽 에지 인터럽트, `ktime_get()`으로 펄스 폭(us) 측정 후 cm = us / 58 |
| 거리 대기 | `wait_event_interruptible_timeout`, 100ms 안에 측정이 없으면 `-ETIMEDOUT` |
| 키 입력 | `request_threaded_irq`, 상위 핸들러는 `IRQ_WAKE_THREAD`만 반환, 스레드 핸들러가 눌린 키 기록 |
| 키 대기 | 세마포어 `key_sem`: 스레드 핸들러가 `up`, ioctl(`WAIT_KEY`)이 `down_interruptible` |
| 부저 | PWM 서브시스템 (`pwm_get`, `pwm_apply_might_sleep`), 주기 = 1초 / 주파수, 듀티 50% |
| LED, 초음파 핀 | RP1 레지스터를 `ioremap()`해 `iowrite32`/`ioread32`로 직접 제어 |
| 해제 | `remove()`에서 부저와 LED 끄고 자원 해제 |

| 파일 | 내용 |
|---|---|
| `mg_main.c` | `probe`, `remove`, `file_operations`, ioctl 분기, 모듈 등록 |
| `mg_hcsr04.c` | 트리거, Echo 인터럽트 핸들러, 대기열, 거리 계산 |
| `mg_led.c` | LED 설정과 켜기/끄기 |
| `mg_key.c` | 키 설정, 인터럽트 핸들러, 세마포어 |
| `mg_buzzer.c` | PWM 부저 켜기/끄기 |
| `mg.h`, `my_ioctl.h` | 공용 선언, ioctl 번호 |
| `mugunghwa-overlay.dts` | 주소, 인터럽트, PWM 정의 |
| `Makefile` | `mugunghwa.ko`와 `game` 빌드 |

| ioctl 명령 | 방향 | 값 | 내용 | 사용 스레드 |
|---|---|---|---|---|
| `MY_IOCTL_CMD_GET_DIST` | `_IOR` | `int` (cm) | 측정 후 반환, 실패는 `-ETIMEDOUT` | 센서 |
| `MY_IOCTL_CMD_WAIT_KEY` | `_IOR` | `int` | 0: 시작 키, 1: 구출 키 | 키 |
| `MY_IOCTL_CMD_LED_ON` | `_IOW` | `int` (LED 번호) | 0: 감시, 1: 목숨 1, 2: 목숨 2 켜기 | main |
| `MY_IOCTL_CMD_LED_OFF` | `_IOW` | `int` (LED 번호) | 해당 LED 끄기 | main |
| `MY_IOCTL_CMD_BUZZER_ON` | `_IOW` | `int` (Hz) | 해당 주파수 출력 | main, 자식 |
| `MY_IOCTL_CMD_BUZZER_OFF` | `_IO` | 없음 | 정지 | main, 자식 |

### probe 순서

1. 디바이스 트리에서 주소와 IRQ 읽기, `ioremap()`
2. LED, 초음파 핀 설정
3. Echo 인터럽트 등록 (`request_irq`)
4. 키 인터럽트 등록 (`request_threaded_irq`), 세마포어 초기화
5. 부저 PWM 획득 (`pwm_get`)
6. 문자 장치 등록

`remove()`는 역순으로 해제한다.

## 5. 주요 전역 변수

### 드라이버

| 변수명 | 자료형 | 초기값 | 역할 |
|---|---|---|---|
| `dist_us` | `int` | -1 | 최근 Echo 폭(us) |
| `dist_cm` | `int` | -1 | 변환한 거리(cm) |
| `echo_edge_count` | `int` | 0 | Echo 에지 순서 (상승 → 하강) |
| `echo_done` | `int` | 0 | 측정 완료 표시 (대기열 조건) |
| `my_waitqueue` | `wait_queue_head_t` | - | 거리 측정 대기 |
| `pressed_key` | `int` | -1 | 0: 시작, 1: 구출 |
| `key_sem` | `struct semaphore` | 0 | 키 입력 대기와 깨우기 |
| `irq_start`, `irq_rescue` | `int` | `gpio_to_irq` 값 | 키 인터럽트 번호 |
| `buzzer_pwm` | `struct pwm_device *` | - | 부저 PWM |
| `led_gpio[3]` | `int[3]` | 17, 22, 5 | LED 번호 → GPIO 변환 |

### 게임 프로그램

| 변수명 | 자료형 | 초기값 | 역할 |
|---|---|---|---|
| `g_state` | `int` | `READY` | `READY`, `SINGING`, `TURNING`, `WATCHING`, `WIN`, `LOSE` |
| `g_life` | `int` | 2 | 남은 목숨 |
| `g_round` | `int` | 0 | 진행한 라운드 수 |
| `g_dist_cm` | `int` | -1 | 센서 스레드가 저장한 현재 거리 |
| `g_base_cm` | `int` | 0 | 감시 시작 때의 거리 |
| `g_key` | `int` | -1 | 처리 전 키 입력 |
| `g_lock` | `pthread_mutex_t` | - | `g_dist_cm`, `g_key` 보호 |
| `g_quit` | `volatile sig_atomic_t` | 0 | `SIGINT` 핸들러가 설정 |
| `child_pid` | `pid_t` | - | 효과음 자식 프로세스 ID |

## 6. 모듈별 설계

### 초음파 (`mg_hcsr04.c`)

- `hcsr04_init`, `hcsr04_trig_high`, `hcsr04_trig_low`: Trig 핀 설정과 펄스 출력.
- `hcsr04_interrupt_init`: Echo 인터럽트 등록.
- `hcsr04_isr`: 상승 에지에서 시각을 저장하고, 하강 에지에서 폭을 계산해 `dist_us`, `dist_cm`을 갱신한 뒤 대기열을 깨운다.

### 키 (`mg_key.c`)

- `start_key_interrupt_init`, `rescue_key_interrupt_init`: 키 인터럽트 등록 (`request_threaded_irq`).
- `key_isr`: `IRQ_WAKE_THREAD`만 반환한다.
- `key_thread_fn`: 눌린 키를 `pressed_key`에 기록하고 `up(&key_sem)`한다.

### 부저와 LED (`mg_buzzer.c`, `mg_led.c`)

- `buzzer_on(freq)`: 주기 = 1초 / 주파수, 듀티 50%로 PWM을 켠다.
- `buzzer_off()`: PWM을 끈다.
- `led_init`, `led_on(idx)`, `led_off(idx)`: LED 번호(0~2)를 GPIO 17, 22, 5로 바꿔 켜고 끈다.

### ioctl (`mg_main.c`)

- `device_ioctl`: `GET_DIST`는 트리거 후 대기열에서 최대 100ms 기다려 cm를 반환한다. `WAIT_KEY`는 쌓인 세마포어를 `down_trylock`으로 비운 뒤 `down_interruptible`로 기다려 키 번호를 반환한다.

### 게임 프로그램 (`game.c`)

- `main`: 시그널 차단, `fork()`, 장치 열기, 스레드 생성, 상태 머신 실행, 종료 시 정리(LED/부저 끄기, 자식에게 `SIGTERM`, `waitpid()`).
- `child_process`: 자식. `sigwait()`로 `SIGUSR1`(걸림음), `SIGUSR2`(승리음), `SIGTERM`(종료)을 처리하고 `SIGINT`는 무시한다.
- `sensor_task`: 60ms마다 거리를 읽어 `g_dist_cm`에 저장 (실패는 -1).
- `key_task`: 키를 기다려 `g_key`에 저장.
- `get_dist`, `take_key`: 뮤텍스로 보호하며 값을 읽는다.
- `play_song`, `play_note`: 음 배열(주파수, 길이)을 부저로 연주한다. 노래는 "무궁화 꽃이 피었습니다."
- 상태별 처리: READY(키 대기, 카운트다운), SINGING(노래, 페이크, 구출 판정, 마지막 라운드 규칙), TURNING(기준 거리 저장), WATCHING(3초 동안 60ms 간격으로 이동 판정), WIN, LOSE.

측정 실패값(-1)은 이동 판정과 구출 판정에서 제외한다.

## 7. 플로우차트

### 게임 전체 흐름

1. 시작 → 장치 열기, 시그널 차단, `fork()`, 센서·키 스레드 생성
2. READY: 목숨 LED 켜기, 시작 키 대기 → 3초 카운트다운
3. SINGING: 노래 연주 (페이크 확률 적용), 매 음마다 구출 조건(구출 키 + 5cm 이내) 확인
   - 구출 성공 → WIN
   - 노래 끝, 마지막 라운드 → LOSE
   - 노래 끝, 그 외 → TURNING
4. TURNING: 감시 LED 켜기, 0.3초 후 기준 거리 저장
5. WATCHING: 3초 동안 거리 변화 확인
   - 3cm 초과 → 목숨 -1, 걸림음(`SIGUSR1`)
   - 라운드 +1, 목숨 0 또는 5라운드 종료 → LOSE, 아니면 SINGING
6. WIN/LOSE 처리 후 READY로 복귀. `g_quit`이 설정되면 정리 후 종료

### 드라이버 처리 흐름

- `GET_DIST`: Trig 10us 펄스 → Echo 상승/하강 인터럽트로 폭 측정 → 대기열 깨움 → cm 반환 (100ms 초과 시 `-ETIMEDOUT`)
- `WAIT_KEY`: 키 눌림 → `key_isr` → `IRQ_WAKE_THREAD` → `key_thread_fn`이 `pressed_key` 기록, `up(&key_sem)` → ioctl이 깨어나 키 번호 반환
- `BUZZER_ON/OFF`, `LED_ON/OFF`: 인자 확인 후 PWM 또는 RP1 레지스터 제어


## 8. 실행 방법

```
make
dtc -@ -I dts -O dtb -o mugunghwa.dtbo mugunghwa-overlay.dts
sudo dtoverlay -d . mugunghwa
sudo insmod mugunghwa.ko
sudo mknod /dev/mugunghwa c 120 4
sudo chmod 666 /dev/mugunghwa
./game
```

`dtoverlay`가 이미 적용돼 있으면(`dtoverlay -l`) 생략한다. 정리는 `sudo rmmod mugunghwa`, `sudo dtoverlay -r mugunghwa`.
