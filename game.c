#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <sys/ioctl.h>
#include <pthread.h>
#include <signal.h>
#include "my_ioctl.h"
#include <sys/wait.h>
#include <time.h>

/* ===== 설정 ===== */
#define DEV_NAME "/dev/mugunghwa"
#define START_DIST_CM       150
#define RESCUE_DIST_CM      5
#define MOVE_LIMIT_CM       3
#define TURN_DELAY_MS       300
#define WATCH_MS            3000
#define MAX_ROUND           5           
#define MEASURE_MS          60
#define MS                  1000
#define FAKE_PERCENT        30

/* ===== 상태 ===== */
#define READY    0
#define SINGING  1
#define TURNING  2
#define WATCHING 3
#define WIN      4
#define LOSE     5

#define SIGNAL_MOVE     SIGUSR1 
#define SIGNAL_WIN      SIGUSR2

#define LED_ON  1
#define LED_OFF 0

#define LED_WATCH       0
#define LED_LIFE1       1
#define LED_LIFE2       2

static int g_state = READY;
static int g_life = 2;
static int g_dist_cm = -1;
static int g_base_cm = 0;
static int g_key = -1;
static int g_round = 0;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile sig_atomic_t g_quit;
static pid_t child_pid;

static pthread_t sensor_thread;
static pthread_t key_thread;

static void sigint_handler(int signo) { g_quit = 1; }

/* ===== 부저로 내는 소리들 ===== */
struct note { int freq; int ms; };
static const struct note song[] = {
    {330,250}, {440,250}, {440,250}, {440,250}, {392,250},
    {440,250}, {440,250}, {330,250}, {330,250}, {392,500},
};
#define SONG_LEN  (sizeof(song) / sizeof(song[0]))

static const struct note win_tune[] = {
    {523,120}, {659,120}, {784,120}, {1047,300},
    {0,80},
    {784,120}, {1047,500},
};
#define WIN_LEN   (sizeof(win_tune) / sizeof(win_tune[0]))

static const struct note move_tune[] = {
    {200,150}, {0,60}, {200,150}, {0,60}, {150,400},
};
#define MOVE_LEN  (sizeof(move_tune) / sizeof(move_tune[0]))

static const struct note lose_tune[] = {
    {392,200}, {330,200}, {262,200}, {196,600},
};
#define LOSE_LEN  (sizeof(lose_tune) / sizeof(lose_tune[0]))

static void play_note(int fd, int freq, int ms)
{
    ioctl(fd, MY_IOCTL_CMD_BUZZER_ON, &freq);
    usleep(ms * MS);
    ioctl(fd, MY_IOCTL_CMD_BUZZER_OFF);
}

static void play_song(int fd, const struct note *n, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        if (n[i].freq > 0) { play_note(fd, n[i].freq, n[i].ms); }
        else { usleep(n[i].ms * MS); }
        usleep(20 * MS);
    }
}

static void set_led(int fd, int n, int state)
{
    if(state == LED_ON) {
        ioctl(fd, MY_IOCTL_CMD_LED_ON, &n);
    }
    else {
        ioctl(fd, MY_IOCTL_CMD_LED_OFF, &n);
    }
}

static void *sensor_task(void *arg)
{
    int sfd = open(DEV_NAME, O_RDWR);
    if(sfd == -1) {
		printf("game: %s (%d)\n", strerror(errno), __LINE__);
		return NULL;
	}

    while (!g_quit) { 
        int dist = -1;
        if (ioctl(sfd, MY_IOCTL_CMD_GET_DIST, &dist) != 0) { dist = -1; }
        pthread_mutex_lock(&g_lock);
        g_dist_cm = dist;
        pthread_mutex_unlock(&g_lock);
        usleep(MEASURE_MS * MS);
    }
    close(sfd);
    return NULL;
}

static int get_dist() {
    int dist=0;
    pthread_mutex_lock(&g_lock);
    dist = g_dist_cm;
    pthread_mutex_unlock(&g_lock);
    return dist;
}

static void *key_task(void *arg)
{
    int kfd = open(DEV_NAME, O_RDWR);
    if(kfd == -1) {
		printf("game: %s (%d)\n", strerror(errno), __LINE__);
		return NULL;
	}

    while (!g_quit) { 
        int key=-1;
        ioctl(kfd, MY_IOCTL_CMD_WAIT_KEY, &key);
        pthread_mutex_lock(&g_lock);
        g_key = key;
        pthread_mutex_unlock(&g_lock);
    }
    g_key = -1;
    close(kfd);
    return NULL;
}

static int take_key() {
    int key;
    pthread_mutex_lock(&g_lock);
    key = g_key;
    g_key = -1;
    pthread_mutex_unlock(&g_lock);
    return key;
}

static void child_process(sigset_t *set)
{
    int got_sig;
    int cfd = open(DEV_NAME, O_RDWR);
    if (cfd == -1) {
		printf("child_process: %s (%d)\n", strerror(errno), __LINE__);
		_exit(1);
	}

    signal(SIGINT, SIG_IGN);

    for (;;) {
        sigwait(set, &got_sig);
        if (got_sig == SIGNAL_MOVE) { play_song(cfd, move_tune, MOVE_LEN); }
        else if (got_sig == SIGNAL_WIN) { play_song(cfd, win_tune, WIN_LEN); }
        else if (got_sig == SIGTERM) { break; }
    }
    close(cfd);
    _exit(0);
}

int main(int argc, char *argv[])
{
    /* ===== 준비 ===== */
    srand(time(NULL));
	int fd,i;
	fd = open(DEV_NAME, O_RDWR);
	if(fd == -1) {
		printf("game: %s (%d)\n", strerror(errno), __LINE__);
		return EXIT_FAILURE;
	}
    printf("game: %s opened\n", DEV_NAME);

    sigset_t child_sigs;
    sigemptyset(&child_sigs);
    sigaddset(&child_sigs, SIGNAL_MOVE);
    sigaddset(&child_sigs, SIGNAL_WIN);
    sigaddset(&child_sigs, SIGTERM);
    sigprocmask(SIG_BLOCK, &child_sigs, NULL);

    signal(SIGINT, sigint_handler);

    child_pid = fork();
    if (child_pid == -1) {
        return EXIT_FAILURE;
    }
    else if (child_pid == 0) {
        child_process(&child_sigs);
        _exit(0);
    }

    pthread_create(&sensor_thread,NULL,sensor_task,NULL);
    pthread_create(&key_thread,NULL,key_task,NULL);

    /* ===== 게임 ===== */
    while (!g_quit) {
        /* ===== READY ===== */
        if (g_state == READY) {
            static int print_m = 0;
            int key;

            if (!print_m) {
                take_key();
                g_life = 2;
                g_round = 0;
                set_led(fd, LED_WATCH , LED_OFF);
                set_led(fd, LED_LIFE1 , LED_ON);
                set_led(fd, LED_LIFE2 , LED_ON);
                printf("시작 키를 누르세요\n");
                print_m = 1;
            }

            key = take_key();
            if (key == MG_KEY_START) {
                print_m = 0;
                for(i=1; i<=3; i++) {
                    printf("시작합니다.. %d \n", i);
                    sleep(1);
                }
                take_key();
                g_state = SINGING;
            }
            else {
                usleep(10 * MS);
            }
        }

        /* ===== SINGING ===== */
        else if (g_state == SINGING) {
            int dist, i;
            int speed = rand() % 60 + 40;

            if (rand() % 100 < FAKE_PERCENT) {
                play_note(fd, song[0].freq, song[0].ms * speed / 100);
                usleep(20 * MS);
                play_note(fd, song[1].freq, song[1].ms * speed / 100);
                set_led(fd, LED_WATCH, LED_ON);
                usleep((rand() % 601 + 1000) * MS);
                set_led(fd, LED_WATCH, LED_OFF);
                usleep(300 * MS);
            }

            for (i = 0; i < SONG_LEN; i++) {
                if (g_round >= MAX_ROUND - 2) {
                    set_led(fd, LED_WATCH, (i % 2 == 0) ? LED_ON : LED_OFF);
                }
                play_note(fd, song[i].freq, song[i].ms * speed / 100);
                usleep(20 * MS);
                if (take_key() == MG_KEY_RESCUE) {
                    dist = get_dist();
                    if (dist > 0 && dist <= RESCUE_DIST_CM) {
                        g_state = WIN;
                        break;
                    }
                }
            }
            set_led(fd, LED_WATCH, LED_OFF);
            if (g_state != WIN) { 
                if (g_round >= MAX_ROUND - 1) { 
                    sleep(1);
                    for (i = 0; i < 3; i++) {
                        set_led(fd, i, LED_OFF);
                    }
                    g_state = LOSE; 
                }
                else { g_state = TURNING; }
            }
        }

        /* ===== TURNING ===== */
        else if (g_state == TURNING) {
            set_led(fd, LED_WATCH , LED_ON);
            usleep(TURN_DELAY_MS * MS);
            g_base_cm = get_dist();
            g_state = WATCHING;
        }

        /* ===== WATCHING ===== */
        else if (g_state == WATCHING) {
            int total = WATCH_MS;
            int moved=0, spend=0, dist;

            for(;;) {
                if(g_quit || moved == 1) { break; }
                if(total < spend) { break; }
                usleep(MEASURE_MS * MS);
                spend += MEASURE_MS;
                dist = get_dist();
                if(dist >= 0 && abs(dist-g_base_cm) > MOVE_LIMIT_CM) { 
                    moved = 1; 
                }
            }
                if(moved == 1) {
                    g_life--;
                    set_led(fd,g_life+1,LED_OFF);
                    kill(child_pid, SIGNAL_MOVE);
                    usleep(1000 * MS);
                }
                g_round++;
                take_key();
                set_led(fd, LED_WATCH , LED_OFF);
                if(g_life <= 0 || g_round >= MAX_ROUND){
                    g_state = LOSE;
                }
                else { g_state = SINGING; }
        }

        /* ===== WIN ===== */
        else if (g_state == WIN) {
            int i,j;
            printf("승리!\n");
            kill(child_pid, SIGNAL_WIN);
            for (j = 0; j < 15 && !g_quit; j++) {
                for (i = 0; i < 3; i++) {
                    set_led(fd, i, LED_ON);
                    usleep(100 * MS);
                }
                for (i = 0; i < 3; i++) {
                    set_led(fd, i, LED_OFF);
                    usleep(100 * MS);
                }
            }
            g_state = READY;
        }

        /* ===== LOSE ===== */
        else if (g_state == LOSE) {
            printf("패배ㅜ.ㅜ\n");
            play_song(fd, lose_tune, LOSE_LEN);
            sleep(3);
            g_state = READY;
        }

    }

    for (i = 0; i < 3; i++) {
        set_led(fd, i, LED_OFF);
    }
    ioctl(fd, MY_IOCTL_CMD_BUZZER_OFF);
    kill(child_pid, SIGTERM);
    waitpid(child_pid, NULL, 0);

    close(fd);
	return EXIT_SUCCESS;
}
