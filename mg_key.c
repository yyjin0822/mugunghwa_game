#include "mg.h"

int irq_start, irq_rescue;
int pressed_key;

DEFINE_SEMAPHORE(key_sem, 0);

/* ===== Key ===== */
void start_key_interrupt_init(void)
{
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(KEY_START_GPIO))) & ~(0x3 << 2)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(KEY_START_GPIO)));
}
void rescue_key_interrupt_init(void)
{
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(KEY_RESCUE_GPIO))) & ~(0x3 << 2)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(KEY_RESCUE_GPIO)));
}

irqreturn_t key_isr(int irq, void *dev_id)
{
	return IRQ_WAKE_THREAD;
}

irqreturn_t key_thread_fn(int irq, void *dev_id)
{
    if (irq == irq_start) {
		pressed_key = MG_KEY_START;
	}
    else {
		pressed_key = MG_KEY_RESCUE;
	}

	printk("devtest: key %d\n", pressed_key);
    up(&key_sem);

    return IRQ_HANDLED;
}