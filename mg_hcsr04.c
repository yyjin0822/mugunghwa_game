#include "mg.h"

DECLARE_WAIT_QUEUE_HEAD(my_waitqueue);
int echo_done;
int echo_edge_count;
int dist_us;
int dist_cm;

/* ===== 초음파센서 ===== */
void hcsr04_init(void)
{
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_SET_OE));
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(TRIG_GPIO))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(TRIG_GPIO)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(TRIG_GPIO))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(TRIG_GPIO)));
}

void hcsr04_trig_high(void)
{
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_SET_OUT));
}

void hcsr04_trig_low(void)
{
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_CLR_OUT));
}

void hcsr04_interrupt_init(void)
{
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_ECHO))) & ~(0x3 << 2)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(GPIO_ECHO)));
}

static ktime_t start_time, end_time;
irqreturn_t hcsr04_isr(int irq, void *dev_id)
{
	echo_edge_count ++;

	if(echo_edge_count == 1) {
		start_time = ktime_get() / 1000;
		printk("devtest: %lld\n", start_time );
		printk("devtest: %s: echo_edge_count = %d\n", __FUNCTION__, echo_edge_count );
	}
	else {
		printk("devtest: %s: echo_edge_count = %d\n", __FUNCTION__, echo_edge_count );
		end_time = ktime_get() / 1000;
		dist_us = end_time - start_time;
		printk("devtest: %s: distance = %d\n", __FUNCTION__, dist_us );

		echo_done = 1;
		wake_up_interruptible(&my_waitqueue);
	}
	return IRQ_HANDLED;
}