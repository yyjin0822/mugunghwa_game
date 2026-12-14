#include "mg.h"

/* ===== led ===== */
const int led_gpio[3] = { LED_WATCH_GPIO, LED_LIFE1_GPIO, LED_LIFE2_GPIO };

void led_init(int gpio)
{
	iowrite32((0x1 << gpio), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << gpio), (void *)(rio_base + RIO_SET_OE));
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(gpio))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(gpio)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(gpio))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(gpio)));
}

void led_on(int gpio)
{
	iowrite32((0x1 << gpio), (void *)(rio_base + RIO_SET_OUT));
}

void led_off(int gpio)
{
	iowrite32((0x1 << gpio), (void *)(rio_base + RIO_CLR_OUT));
}