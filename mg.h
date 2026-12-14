#ifndef MG_H
#define MG_H

#include <linux/init.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/errno.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#include <linux/ioport.h>
#include <asm/io.h>
#include <linux/interrupt.h>
#include <linux/gpio.h>
#include <linux/pwm.h>
#include <linux/semaphore.h>
#include <linux/platform_device.h>
#include <linux/version.h>
#include <linux/mod_devicetable.h>
#include <linux/property.h>
#include <linux/sched.h>
#include <linux/wait.h>

#include "my_ioctl.h"

#define RP1_PERI_BASE		0x1f00000000UL
#define TRIG_GPIO			27
#define BUZZER_GPIO			18
#define LED_WATCH_GPIO		17
#define LED_LIFE1_GPIO		22
#define LED_LIFE2_GPIO		5
#define KEY_START_GPIO		16
#define KEY_RESCUE_GPIO		21


/* IO_BANK0 */
#define IO_PHY_BASE		(RP1_PERI_BASE + 0xd0000)
#define IO_PHY_SIZE		0x100
#define IO_GPIOn_CTRL(n)	(0x004 + (n) * 8)

/* SYS_RIO0 */
#define RIO_PHY_BASE		(RP1_PERI_BASE + 0xe0000)
#define RIO_PHY_SIZE		0x4000
#define RIO_SET_OUT		0x2000
#define RIO_SET_OE		0x2004
#define RIO_CLR_OUT		0x3000
#define RIO_CLR_OE		0x3004

/* PADS_BANK0 */
#define PADS_PHY_BASE		(RP1_PERI_BASE + 0xf0000)
#define PADS_PHY_SIZE		0x100
#define PADS_GPIOn(n)		(0x04 + (n) * 4)

#define GPIO_BASE 569
#define GPIO_ECHO 20

extern volatile unsigned long io_base;
extern volatile unsigned long rio_base;
extern volatile unsigned long pads_base;

extern wait_queue_head_t my_waitqueue;
extern int echo_done;
extern int echo_edge_count;
extern int dist_us;
extern int dist_cm;

extern const int led_gpio[3];

extern int irq_start, irq_rescue;
extern int pressed_key;
extern struct semaphore key_sem;

extern struct pwm_device *buzzer_pwm;

void hcsr04_init(void);
void hcsr04_trig_high(void);
void hcsr04_trig_low(void);
void hcsr04_interrupt_init(void);
irqreturn_t hcsr04_isr(int irq, void *dev_id);

void led_init(int gpio);
void led_on(int gpio);
void led_off(int gpio);

void start_key_interrupt_init(void);
void rescue_key_interrupt_init(void);
irqreturn_t key_isr(int irq, void *dev_id);
irqreturn_t key_thread_fn(int irq, void *dev_id);

int buzzer_on(int freq);
void buzzer_off(void);

#endif