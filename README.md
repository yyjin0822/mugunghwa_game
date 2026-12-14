# mugunghwa_game

Dec 10, 2026 · @윤유진

| 항목 | 내용 |
| --- | --- |
| 프로젝트명 | 무궁화 꽃이 피었습니다 (초음파 센서 기반 움직임 감지 게임) |
| 대상 보드 | Raspberry Pi 5 |
| 구성 | 커널 모듈 1개 + 게임 프로그램 1개 |
| 문서 버전 | v1.2 |

## 1. 개요와 게임 규칙

술래(초음파 센서)의 눈을 피해 다가가 친구를 구출하는 게임이다. Raspberry Pi에서 직접 작성한 디바이스 드라이버로 동작하며, 화면 출력은 터미널 텍스트만 사용한다.

플레이어는 센서 정면 약 150cm에서 시작하고 목숨은 2개다.

| 상태 | 동작 | 다음 상태 |
| --- | --- | --- |
| READY | 목숨 LED 2개 켜기, 시작 키 대기 | 시작 키 → SINGING |
| SINGING | 랜덤한 빠르기로 노래 연주, 이동 가능 | 노래 끝 → TURNING |
| TURNING | 0.3초 유예 | 기준 거리 저장 → WATCHING |
| WATCHING | 빨간 LED 켜고 2\~4초 감시 | 통과 또는 걸림 → SINGING |
| WIN | 구출 성공음 | 종료 |
| LOSE | 실패음 | 종료 |

- **걸림:** 감시 중 거리가 기준에서 5cm 넘게 변하면 목숨이 1개 줄고 그 감시는 바로 끝난다.
- **승리:** SINGING 중에 10cm 이내에서 구출 키를 누른다.
- **패배:** 목숨이 0이 되거나 시작 후 90초가 지난다.

5cm, 10cm 기준값은 센서 시험 후 조정한다.

### 상태별 출력

| 상태 | 감시 LED | 목숨 LED | 부저 | 터미널 출력 |
| --- | --- | --- | --- | --- |
| READY | 꺼짐 | 2개 켜짐 | 무음 | 시작 안내 |
| SINGING | 꺼짐 | 남은 수만큼 | 노래 | 현재 거리 |
| TURNING | 꺼짐 | 남은 수만큼 | 무음 | "멈춰!" |
| WATCHING | 켜짐 | 남은 수만큼 | 무음 | 기준 거리, 현재 거리 |
| 걸림 | 켜짐 | 1개 꺼짐 (깜빡임) | 경고음 | 남은 목숨 |
| WIN | 깜빡임 | 깜빡임 | 성공음 | 승리, 걸린 시간 |
| LOSE | 꺼짐 | 모두 꺼짐 | 낮은 실패음 | 패배 이유 |

### 게임 설정값

| 이름 | 값 | 의미 |
| --- | --- | --- |
| `START_DIST_CM` | 150 | 시작 위치 |
| `RESCUE_DIST_CM` | 10 | 구출 가능 거리 |
| `MOVE_LIMIT_CM` | 5 | 움직임으로 판정하는 변화량 |
| `TURN_DELAY_MS` | 300 | 멈출 시간 |
| `WATCH_MS` | 2000\~4000 (랜덤) | 감시 시간 |
| `LIMIT_SEC` | 90 | 제한 시간 |
| `MEASURE_MS` | 60 | 초음파 측정 주기 |
| `DEBOUNCE_MS` | 20 | 키 디바운싱 시간 |

## 2. 하드웨어 구성

| 항목 | 사양 |
| --- | --- |
| 보드 | Raspberry Pi 5 (GPIO는 RP1 칩이 담당) |
| 거리 센서 | HC-SR04, Trig 10us 펄스, Echo 폭으로 거리 계산 (cm = us / 58) |
| 출력 | 부저 1개, LED 3개 |
| 입력 | 키 2개, 10kΩ 풀업 + 0.1µF |
| 화면 | 터미널 텍스트 |

| 부품 | 역할 | 핀 번호 (GPIO) | 구분 |
| --- | --- | --- | --- |
| HC-SR04 trig / echo | 거리와 움직임 감지 | 13 (27) / 38 (20) | 기존 |
| 부저 | 노래와 효과음 | 12 (18) | 기존 |
| 감시 LED (빨강) | 술래가 감시 중 | 11 (17) | 기존 |
| 목숨 LED 1, 2 | 남은 목숨 | 15 (22), 29 (5) | 추가 |
| 스위치 1 | 시작 키 | 36 (16) | 기존 |
| 스위치 2 | 구출 키 | 40 (21) | 추가 |

<img width="1344" height="1336" alt="image1" src="https://github.com/user-attachments/assets/df4c0f90-2a02-4694-80f5-4c65934727e9" />

하드웨어 회로 구성도

- 보드는 Raspberry Pi 5다. 커널 버전은 확인이 필요하다.
- echo 출력(5V)은 1kΩ + 2kΩ 전압 분배로 약 3.3V로 낮춘다.
- 키는 10kΩ 풀업 방식이라 누르면 Low가 된다. 0.1µF가 채터링을 줄인다.
- 부저는 3.3V에 연결되어 있어 GPIO가 Low일 때 전류가 흐른다. 쉴 때는 High로 둔다.
- LED는 트랜지스터를 거치며 GPIO가 High일 때 켜진다.

## 3. 소프트웨어 구조

게임 프로세스 안에서 장치별 스레드 4개가 입출력을 맡고, main 스레드가 판정한다.

<img width="1344" height="854" alt="image2" src="https://github.com/user-attachments/assets/e30567b5-c87a-44d9-b7c2-e5f4d62bf428" />

소프트웨어 구조

### 계층 구성

| 계층 | 주요 구성 요소 | 역할 |
| --- | --- | --- |
| 응용 (`game.c`) | 상태 머신, 스레드, 시그널, 자식 프로세스 | 게임 규칙과 판정, 텍스트 출력 |
| 인터페이스 (`my_ioctl.h`) | ioctl 명령 번호 | 응용과 드라이버의 약속 |
| 드라이버 (`mg_*.c`) | ioctl, 인터럽트, 지연된 작업, 동기화 | 장치 입출력. 게임 규칙은 모름 |
| 하드웨어 | 초음파, 부저, LED, 키 | RP1 GPIO에 연결 |

### 스레드 간 통신

- 센서, 키, 부저 스레드는 새 거리, 키 입력, 노래 끝을 이벤트로 main에 알린다.
- main은 LED 상태와 재생할 소리를 LED, 부저 스레드에 전달한다.
- 공유 데이터는 `pthread_mutex`와 조건 변수로 보호한다.

### 시그널

| 시그널 | 방향 | 용도 |
| --- | --- | --- |
| `SIGUSR2` | 부모 → 자식 | 90초 측정 시작 |
| `SIGALRM` | 자식 내부 | 90초 경과 |
| `SIGUSR1` | 자식 → 부모 | 제한 시간 초과 |
| `SIGINT` | 터미널 → 부모 | 장치를 끄고 종료 (자식은 무시) |
| `SIGTERM` | 부모 → 자식 | 자식 종료 |

시그널을 모두 막은 뒤 `fork()`하고 스레드를 만든다. 부모는 main 스레드만 다시 풀어서 받고, 자식은 `sigwait()`로 기다린다.

## 4. 디바이스 드라이버 설계

플랫폼 드라이버 1개가 모든 장치를 관리한다. 디바이스 트리에서 레지스터 주소 3개(IO, RIO, PADS)와 인터럽트 3개(echo, 키 2개)를 받는다. `probe()`가 `ioremap()` 후 핀을 설정한다. 장치 번호는 주번호 120이며 `mknod`로 `/dev/mugunghwa`를 만든다.

| 기능 | 구현 방식 |
| --- | --- |
| 초음파 트리거 | `delayed_work`, 60ms 주기로 10us 펄스 |
| 거리 측정 | echo 양쪽 에지 인터럽트, `ktime_get()`으로 펄스 폭 측정 |
| 키 입력 | `request_threaded_irq`, falling edge, 스레드 핸들러에서 20ms 디바운싱 |
| 부저 | `hrtimer`로 GPIO 토글 |
| 공유 데이터 보호 | 스핀락 (거리, 키 값) |
| 읽기 대기 | 세마포어 2개 (거리, 키) |
| 해제 | `release()`에서 부저와 LED 끄기 |

| 파일 | 내용 |
| --- | --- |
| `mg_main.c` | `probe`, `remove`, `file_operations`, ioctl 분기 |
| `mg_sonar.c` | 트리거, echo 인터럽트, `delayed_work` |
| `mg_led.c` | LED 설정 |
| `mg_key.c` | 키 설정, 인터럽트 핸들러 |
| `mg_buzzer.c` | 부저 설정, `hrtimer` |
| `mg.h`, `my_ioctl.h` | 공용 선언, ioctl 번호 |
| `mugunghwa-overlay.dts` | 주소와 인터럽트 정의 |

| ioctl 명령 | 방향 | 값 | 내용 | 사용 스레드 |
| --- | --- | --- | --- | --- |
| `MY_IOCTL_CMD_GET_DIST` | `_IOR` | `int` (us) | 새 측정값을 기다린 후 반환, 실패는 -1 | 센서 |
| `MY_IOCTL_CMD_WAIT_KEY` | `_IOR` | `int` | 0: 시작 키, 1: 구출 키 | 키 |
| `MY_IOCTL_CMD_LED_SET` | `_IOW` | `int` | bit0\~1 목숨, bit2 감시 | LED |
| `MY_IOCTL_CMD_BUZZER_ON` | `_IOW` | `int` (Hz) | 해당 주파수 출력 | 부저 |
| `MY_IOCTL_CMD_BUZZER_OFF` | `_IO` | 없음 | 정지 | 부저 |

### probe 순서

1. 디바이스 트리에서 주소와 IRQ 읽기
2. `ioremap()`
3. 세마포어, 스핀락, `delayed_work`, `hrtimer` 초기화
4. LED, 부저, 초음파, 키 핀 설정
5. 인터럽트 등록
6. `delayed_work` 시작
7. 문자 장치 등록

`remove()`는 역순으로 해제하고, `cancel_delayed_work_sync()`와 `hrtimer_cancel()`을 호출한다.

## 5. 주요 전역 변수

### 드라이버

| 변수명 | 자료형 | 초기값 | 역할 |
| --- | --- | --- | --- |
| `dist_us` | `int` | -1 | 최근 echo 폭. -1은 측정 실패 |
| `echo_start` | `ktime_t` | 0 | echo 상승 시각 |
| `isr_count` | `int` | 0 | 0: 대기, 1: 상승 감지, 2: 완료 |
| `last_key` | `int` | -1 | 0: 시작, 1: 구출 |
| `mg_lock` | `spinlock_t` | 해제 | `dist_us`, `last_key` 보호 |
| `dist_sem`, `key_sem` | `struct semaphore` | 0 | 새 값 대기와 깨우기 |
| `echo_work` | `struct delayed_work` | - | 주기 측정 |
| `buzzer_timer` | `struct hrtimer` | - | 음 생성 |
| `tone_half_ns` | `u64` | 0 | 반주기. 0은 정지 |
| `irq_echo`, `irq_key[2]` | `int` | DT 값 | 인터럽트 번호 |

### 게임 프로그램

| 변수명 | 자료형 | 초기값 | 역할 |
| --- | --- | --- | --- |
| `g_state` | `enum state` | `READY` | `READY`, `SINGING`, `TURNING`, `WATCHING`, `WIN`, `LOSE` |
| `g_life` | `int` | 2 | 남은 목숨 |
| `g_dist_cm` | `int` | -1 | 필터를 거친 현재 거리 |
| `g_base_cm` | `int` | 0 | 감시 시작 때의 거리 |
| `g_key` | `int` | -1 | 처리 전 키 입력 |
| `g_song_done` | `int` | 0 | 노래 끝 표시 |
| `g_lock`, `g_cond` | `pthread_mutex_t`, `pthread_cond_t` | - | 스레드 간 보호와 알림 |
| `g_timeout`, `g_quit` | `volatile sig_atomic_t` | 0 | 시그널 핸들러가 설정 |
| `child_pid` | `pid_t` | - | 시계 프로세스 ID |

## 6. 모듈별 설계

### 초음파 (`mg_sonar.c`)

- `static void echo_work_fn(struct work_struct *work)`
  - 이전 측정이 끝나지 않았으면 `dist_us = -1`로 하고 대기 중인 쪽을 깨운다.
  - `isr_count = 0` 후 Trig를 10us 동안 High로 둔다.
  - 60ms 뒤 자신을 다시 예약한다.
- `static irqreturn_t echo_isr(int irq, void *dev_id)`
  - 첫 번째 에지: `echo_start` 저장.
  - 두 번째 에지: 폭을 us로 계산해 `dist_us`에 저장하고 `up(&dist_sem)`.

### 키 (`mg_key.c`)

- `static irqreturn_t key_isr(int irq, void *dev_id)`: `IRQ_WAKE_THREAD`만 반환한다.
- `static irqreturn_t key_thread_fn(int irq, void *dev_id)`
  - `msleep(20)` 후 핀이 여전히 Low인지 확인한다.
  - `dev_id`로 키를 구분해 `last_key`에 저장하고 `up(&key_sem)`.

### 부저와 LED (`mg_buzzer.c`, `mg_led.c`)

- `void buzzer_start(int hz)`: `tone_half_ns = 500000000 / hz`로 타이머를 시작한다. 0 이하 값은 정지다.
- `static enum hrtimer_restart buzzer_timer_fn(struct hrtimer *t)`: 핀을 반전하고 반주기 뒤로 다시 설정한다.
- `void buzzer_stop(void)`: 타이머를 취소하고 핀을 High로 둔다.
- `void led_set(int mask)`: 비트별로 GPIO 22, 5, 17을 켜고 끈다.

### ioctl (`mg_main.c`)

- `static long device_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)`
  - 거리와 키 요청은 쌓인 세마포어 카운트를 비운 뒤 `down_interruptible()`로 기다린다.
  - 값은 스핀락 안에서 지역 변수로 복사하고, 락을 푼 뒤 `copy_to_user()` 한다.

### 게임 프로그램 (`game.c`)

- `int main(void)`: 시그널 차단, `fork()`, 장치 열기, 스레드 생성, 상태 머신 실행.
- `static void timer_process(void)`: 자식. `SIGUSR2`를 받으면 `alarm(90)`, `SIGALRM`이 오면 부모에게 `SIGUSR1`.
- `static void *sensor_task(void *arg)`: 거리를 읽고 최근 5개 중앙값을 `g_dist_cm`에 저장.
- `static void *key_task(void *arg)`: 키를 기다려 `g_key`에 저장.
- `static void *led_task(void *arg)`: 상태와 목숨에 맞춰 LED 설정, 깜빡임 처리.
- `static void *buzzer_task(void *arg)`: 랜덤 빠르기로 노래 연주, 끝나면 `g_song_done = 1`. 중단 요청은 음 사이마다 확인.
- `static void run_singing(void)`: 구출 키와 `g_dist_cm <= 10`이면 `WIN`, 노래가 끝나면 `TURNING`.
- `static void run_turning(void)`: 300ms 후 `g_base_cm` 저장, `WATCHING`.
- `static void run_watching(void)`: `abs(g_dist_cm - g_base_cm) > 5`이면 `g_life--`. 0이면 `LOSE`, 아니면 `SINGING`.
- `static void cleanup(void)`: 부저와 LED를 끄고 자식에게 `SIGTERM`, `waitpid()`.

측정 실패값(-1)은 필터와 판정에서 제외한다.

## 7. 플로우차트

### 게임 전체 흐름

<img width="1344" height="1266" alt="image3" src="https://github.com/user-attachments/assets/0fb1f816-57bc-4799-b0ca-7515f6865f58" />

게임 전체 흐름

### 드라이버 처리 흐름

<img width="1344" height="792" alt="image4" src="https://github.com/user-attachments/assets/c73caedb-2d81-472c-aa5d-d44283f18885" />

드라이버 처리 흐름

## 8. 필수·추가 기술 대응과 개발 순서

| 구분 | 기술 | 적용 위치 |
| --- | --- | --- |
| 필수 | 프로세스 생성 | `fork()`로 시계 담당 자식 프로세스 생성 |
| 필수 | 시그널 | 시작, 제한 시간 초과, 종료 알림 |
| 필수 | 스레드 | main, 센서, 키, LED, 부저 |
| 추가 | `request_threaded_irq` | 키 2개 |
| 추가 | 지연된 작업 | `delayed_work` (초음파), `hrtimer` (부저) |
| 추가 | 커널 동기화 | 스핀락, 세마포어 |
| 추가 | 장치 드라이버 | 플랫폼 드라이버, 디바이스 트리 |

1. 디바이스 트리와 `probe()`, LED 점등 확인
2. 부저 음 출력
3. 키 인터럽트와 디바운싱
4. 초음파 거리 측정
5. 사용자 프로그램: 스레드, 자식 프로세스, 시그널
6. 통합 시험: 거리 필터(최근 5개 중앙값), 기준값 조정

## 9. 시험 항목

| 항목 | 방법 | 통과 기준 |
| --- | --- | --- |
| 배선 | `hw_test` 실행 | LED, 부저, 키, 거리 모두 반응 |
| 거리 | 30, 100, 150cm에 판자 놓기 | 오차를 기록하고 5cm 판정이 가능함 |
| 센서 실패 | Echo 선 분리 | 프로그램이 멈추지 않고 -1 처리 |
| 키 | 10번 누르기 | 10번 인식 |
| 판정 | 감시 중 정지, 이동 | 정지는 통과, 이동은 목숨 -1 |
| 제한 시간 | 90초 대기 | 패배 처리 |
| 종료 | Ctrl+C, `rmmod` | 장치가 꺼지고 오류 없음 |

## 10. 개정 이력

| 버전 | 날짜 | 내용 |
| --- | --- | --- |
| v1.0 | 2026-12-10 | 최초 작성 |
| v1.1 | 2026-12-10 | Raspberry Pi 5 회로 구성도 반영 |
| v1.2 | 2026-12-11 | 변수, 모듈, 시험 항목 추가. 키 처리를 `request_threaded_irq`로 변경 |
