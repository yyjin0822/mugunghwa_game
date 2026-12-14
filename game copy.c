#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <sys/ioctl.h>
#include "my_ioctl.h"

#define DEV_NAME "/dev/mugunghwa"
#define RBUF_MAX 100

#define CONF_HCSR04 1

int main(int argc, char *argv[])
{
	int fd;

	fd = open(DEV_NAME, O_RDWR);
	if(fd == -1) {
		printf("game: %s (%d)\n", strerror(errno), __LINE__);
		return EXIT_FAILURE;
	}
	printf("game: %s opened\n", DEV_NAME);

	if(argc == 3) {
		if(strcmp(argv[1], "D") == 0) {
			int ret;
			int dist;
			
			printf("game: call ioctl() with MY_IOCTL_CMD_GET_DIST\n");
			ret = ioctl(fd, MY_IOCTL_CMD_GET_DIST, &dist);
			printf("game: return value is %d\n", ret);
			printf("game: distence is %d us (%f cm)\n", dist, dist / 58.0);
		}
	}

	close(fd);
	printf("game: %s closed\n", DEV_NAME);

	return EXIT_SUCCESS;
}

/* ===== 게임 ===== */
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "my_ioctl.h"

int main(void)
{
    int fd, i, value, freq = 440;

    fd = open("/dev/mugunghwa", O_RDWR);
    if (fd < 0) { perror("open"); return 1; }

    for (i = 0; i < 3; i++) {
        printf("LED %d\n", i);
        ioctl(fd, MY_IOCTL_CMD_LED_ON, &i);
        sleep(1);
        ioctl(fd, MY_IOCTL_CMD_LED_OFF, &i);
    }

    printf("buzzer\n");
    ioctl(fd, MY_IOCTL_CMD_BUZZER_ON, &freq);
    sleep(1);
    ioctl(fd, MY_IOCTL_CMD_BUZZER_OFF);

    for (i = 0; i < 5; i++) {
        if (ioctl(fd, MY_IOCTL_CMD_GET_DIST, &value) == 0)
            printf("%d cm\n", value);
        sleep(1);
    }

    printf("press a key\n");
    if (ioctl(fd, MY_IOCTL_CMD_WAIT_KEY, &value) == 0)
        printf("key %d\n", value);

    close(fd);
    return 0;
}