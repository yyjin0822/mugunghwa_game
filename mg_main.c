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

#include "my_ioctl.h"

#define MAX_BUF 26

static unsigned int device_major = 120;
static unsigned int device_minor_start = 4;
static unsigned int device_minor_count = 1;
static dev_t devt;
static struct cdev *my_cdev;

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

#define CONF_REQUEST_MEM_REGION_EN 0

static volatile unsigned long io_base;
static volatile unsigned long rio_base;
static volatile unsigned long pads_base;
#if CONF_REQUEST_MEM_REGION_EN
static struct resource *io_mem;
static struct resource *rio_mem;
static struct resource *pads_mem;
#endif

#define GPIO_BASE 569
#define GPIO_ECHO 20 
int irq_echo;

#include <linux/platform_device.h>
#define DEVICE_NAME "mugunghwa"

#include <linux/version.h>
#include <linux/mod_devicetable.h>
#include <linux/property.h>

static resource_size_t io_phy_base;
static resource_size_t io_phy_size;
static resource_size_t rio_phy_base;
static resource_size_t rio_phy_size;
static resource_size_t pads_phy_base;
static resource_size_t pads_phy_size;
static int irq;

#include <linux/sched.h>
#include <linux/wait.h>
static DECLARE_WAIT_QUEUE_HEAD(my_waitqueue);
static int echo_done;
static int echo_edge_count;
static int dist_us;
static int dist_cm;

static int irq_start, irq_rescue;
static int pressed_key;

static struct pwm_device *buzzer_pwm;

DEFINE_SEMAPHORE(key_sem, 0);

/* ===== 초음파센서 ===== */
static void hcsr04_init(void)
{
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_SET_OE));
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(TRIG_GPIO))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(TRIG_GPIO)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(TRIG_GPIO))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(TRIG_GPIO)));
}

static void hcsr04_trig_high(void)
{
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_SET_OUT));
}

static void hcsr04_trig_low(void)
{
	iowrite32((0x1 << TRIG_GPIO), (void *)(rio_base + RIO_CLR_OUT));
}

static void hcsr04_interrupt_init(void)
{
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(GPIO_ECHO))) & ~(0x3 << 2)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(GPIO_ECHO)));
}

/* ===== led ===== */
static const int led_gpio[3] = { LED_WATCH_GPIO, LED_LIFE1_GPIO, LED_LIFE2_GPIO };

static void led_init(int gpio)
{
	iowrite32((0x1 << gpio), (void *)(rio_base + RIO_CLR_OUT));
	iowrite32((0x1 << gpio), (void *)(rio_base + RIO_SET_OE));
	iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(gpio))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(gpio)));
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(gpio))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(gpio)));
}

static void led_on(int gpio)
{
	iowrite32((0x1 << gpio), (void *)(rio_base + RIO_SET_OUT));
}

static void led_off(int gpio)
{
	iowrite32((0x1 << gpio), (void *)(rio_base + RIO_CLR_OUT));
}

/* ===== Key ===== */
static void start_key_interrupt_init(void)
{
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(KEY_START_GPIO))) & ~(0x3 << 2)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(KEY_START_GPIO)));
}
static void rescue_key_interrupt_init(void)
{
	iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(KEY_RESCUE_GPIO))) & ~(0x3 << 2)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(KEY_RESCUE_GPIO)));
}

/* ===== 부저 ===== */
static int buzzer_on(int freq)
{
	struct pwm_state state;

	if(freq <= 0) {
		return -EINVAL;
	}

	pwm_init_state(buzzer_pwm, &state);
	state.period = NSEC_PER_SEC / freq;
	state.duty_cycle = state.period / 2;
	state.enabled = true;

	return pwm_apply_might_sleep(buzzer_pwm, &state);
}

static void buzzer_off(void)
{
	struct pwm_state state;

	pwm_init_state(buzzer_pwm, &state);
	state.duty_cycle = 0;
	state.enabled = false;
	pwm_apply_might_sleep(buzzer_pwm, &state);
}

/* ===== ioctl ===== */
static long device_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int ret = 0, data;

	printk("devtest: device_ioctl (minor = %d)\n", iminor(filp->f_path.dentry->d_inode));
	switch(cmd) {

		case MY_IOCTL_CMD_LED_ON:
		case MY_IOCTL_CMD_LED_OFF:
			if(copy_from_user(&data, (int *)arg, sizeof(int))){
				return -EFAULT;
			}
			if((unsigned int)data > 2) { return -EINVAL; }
			if(cmd == MY_IOCTL_CMD_LED_ON) {
				printk("devtest: MY_IOCTL_CMD_LED_ON\n");
				led_on(led_gpio[data]);
			}
			else {
				printk("devtest: MY_IOCTL_CMD_LED_OFF\n");
				led_off(led_gpio[data]);
			}
			break;
		
		case MY_IOCTL_CMD_BUZZER_ON:
			if(copy_from_user(&data, (int *)arg, sizeof(int))) {
				return -EFAULT;
			}
			printk("devtest: MY_IOCTL_CMD_BUZZER_ON(%d Hz)\n", data);
			ret = buzzer_on(data);
			break;
		case MY_IOCTL_CMD_BUZZER_OFF:
			printk("devtest: MY_IOCTL_CMD_BUZZER_OFF\n");
			buzzer_off();
			break;

		case MY_IOCTL_CMD_GET_DIST:
			printk("devtest: MY_IOCTL_CMD_GET_DIST\n");
			// echo_done를 0으로 초기화 및 기타 변수 초기화 (구현 필요)
			echo_done = 0;
			echo_edge_count = 0;

			// 10us 이상 트리거 신호를 high로 유지한 후 low로 전환 (구현 필요)
			hcsr04_trig_high();
			usleep_range(10,20);
			hcsr04_trig_low();

			// Interruptible sleep 상태에서 echo_done가 0이 아닌 경우까지 대기
			printk("devtest: waiting event\n");

			long wait_result = wait_event_interruptible_timeout(my_waitqueue, echo_done != 0, msecs_to_jiffies(100));
			if(wait_result < 0) { return -ERESTARTSYS; }
			if(wait_result == 0) { return -ETIMEDOUT; }

			// 인터럽트 핸들러에서 echo_done를 1로 설정하고 wake_up_interruptible(&my_waitqueue);를 호출하면 깨어남
			printk("devtest: awoken!\n");

			// 측정된 값을 사용자 공간으로 복사 (구현 필요)
			dist_cm = dist_us / 58;
			if(copy_to_user((int *)arg, &dist_cm, sizeof(int))) {
				return -EFAULT;
			}

			break;
		
		case MY_IOCTL_CMD_WAIT_KEY:
			for(;;) { if(down_trylock(&key_sem) != 0) break; }
			
    		if (down_interruptible(&key_sem))  {
				return -ERESTARTSYS;
			}
        		
    		if (copy_to_user((int *)arg, &pressed_key, sizeof(int))) {
				return -EFAULT;
			}
			break;

		default:
			printk("devtest: unknown command\n");
			ret = -EINVAL;
			break;
	}

	return ret;
}

static ssize_t device_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos)
{
	printk("devtest: device_read (minor = %d)\n", iminor(filp->f_path.dentry->d_inode));
	return 0;
}

static ssize_t device_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos)
{
	printk("devtest: device_write (minor = %d)\n", iminor(filp->f_path.dentry->d_inode));
	return 0;
}

static int device_open(struct inode *inode, struct file *filp)
{
	printk("devtest: device_open (minor = %d)\n", iminor(inode));
	return 0;
}

static int device_release(struct inode *inode, struct file *filp)
{
	printk("devtest: device_release\n");
	return 0;
}


static const struct file_operations my_fops = {
	.owner = THIS_MODULE,
	.open = device_open,
	.release = device_release,
	.read = device_read,
	.write = device_write,
	.unlocked_ioctl = device_ioctl,
};

static ktime_t start_time, end_time;
irqreturn_t hcsr04_isr(int irq, void *dev_id)
{
	// 인터럽트 발생 시 echo_edge_count를 1 증가시킴
	echo_edge_count ++; 

	// echo_edge_count를 보고 rising edge인지 falling edge인지 판단하고, 측정 시작/종료 및 거리 계산 수행 (구현 필요)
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
	// 참고: ktime_get() 함수를 사용하여 현재 시간을 가져올 수 있음
	// 참고: echo_done를 1로 설정하고 wake_up_interruptible(&my_waitqueue);를 호출하여 대기 중인 프로세스를 깨움
	return IRQ_HANDLED;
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



static const struct of_device_id my_hcsr04_of_match[] = {
	{ .compatible = "my-hcsr04", },
	{ },
};
MODULE_DEVICE_TABLE(of, my_hcsr04_of_match);

static int driver_probe(struct platform_device *pdev)
{
	int ret;
	struct resource *res;

	printk("devtest: device_init\n");

	devt = MKDEV(device_major, device_minor_start);
	ret = register_chrdev_region(devt, device_minor_count, "my_device");
	if(ret < 0) {
		printk("devtest: can't get major %d\n", device_major);
		goto err0;
	}

	my_cdev = cdev_alloc();
	my_cdev->ops = &my_fops;
	my_cdev->owner = THIS_MODULE;
	ret = cdev_add(my_cdev, devt, device_minor_count);
	if(ret) {
		printk("devtest: can't add device %d\n", devt);
		goto err1;
	}

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		printk("devtest: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	io_phy_base = res->start;
	io_phy_size = res->end - res->start;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 1);
	if (!res) {
		printk("devtest: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	rio_phy_base = res->start;
	rio_phy_size = res->end - res->start;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 2);
	if (!res) {
		printk("devtest: can't allocate resource\n");
		ret = -ENODEV;
		goto err9;
	}
	pads_phy_base = res->start;
	pads_phy_size = res->end - res->start;

	irq = platform_get_irq(pdev, 0);
	if (irq <= 0) {
		printk("devtest: can't find IRQ\n");
		ret = -ENODEV;
		goto err9;
	}

#if CONF_REQUEST_MEM_REGION_EN
	io_mem = request_mem_region(io_phy_base, io_phy_size, "io");
	if (io_mem == NULL) {
		printk("devtest: failed to get memory region\n");
		ret = -EIO;
		goto err2;
	}

	rio_mem = request_mem_region(rio_phy_base, rio_phy_size, "rio");
	if (rio_mem == NULL) {
		printk("devtest: failed to get memory region\n");
		ret = -EIO;
		goto err3;
	}

	pads_mem = request_mem_region(pads_phy_base, pads_phy_size, "pads");
	if (pads_mem == NULL) {
		printk("devtest: failed to get memory region\n");
		ret = -EIO;
		goto err4;
	}
#endif

	io_base = (unsigned long)ioremap(io_phy_base, io_phy_size);
	if (io_base == 0) {
		printk("devtest: ioremap error\n");
		ret = -EIO;
		goto err5;
	}

	rio_base = (unsigned long)ioremap(rio_phy_base, rio_phy_size);
	if (rio_base == 0) {
		printk("devtest: ioremap error\n");
		ret = -EIO;
		goto err6;
	}

	pads_base = (unsigned long)ioremap(pads_phy_base, pads_phy_size);
	if (pads_base == 0) {
		printk("devtest: ioremap error\n");
		ret = -EIO;
		goto err7;
	}

	hcsr04_init();
	hcsr04_interrupt_init();
	int i;
	for(i=0; i<3; i++) {
		led_init(led_gpio[i]);
	}
	start_key_interrupt_init();
	rescue_key_interrupt_init();

	irq_echo = irq;
	if(request_irq(irq_echo, hcsr04_isr, 0, "hcsr04_int", NULL)) {
		printk("devtest: IRQ %d is not free\n", irq_echo);
		ret = -EIO;
		goto err8;
	}
	printk("devtest: IRQ %d is enabled\n", irq_echo);

	irq_start = gpio_to_irq(GPIO_BASE + KEY_START_GPIO);
	irq_rescue = gpio_to_irq(GPIO_BASE + KEY_RESCUE_GPIO);

	if(request_threaded_irq(irq_start, key_isr, key_thread_fn, IRQF_TRIGGER_FALLING, "key_start", NULL)) {
    	ret = -EIO;
    	goto err_start;
	}
	if(request_threaded_irq(irq_rescue, key_isr, key_thread_fn, IRQF_TRIGGER_FALLING, "key_rescue", NULL)) {
    	ret = -EIO;
    	goto err_rescue;
	}

	{ 
		struct device *dev = &pdev->dev;

		buzzer_pwm = pwm_get(dev, NULL);
		if (IS_ERR(buzzer_pwm)) {
			printk("devtest: can't get PWM\n");
			ret = PTR_ERR(buzzer_pwm);
			goto err_pwm;
		}
	}
	buzzer_off();

	return 0;
err_pwm:
    free_irq(irq_rescue, NULL);
err_rescue:
    free_irq(irq_start, NULL);
err_start:
    free_irq(irq_echo, NULL);
err8:
	iounmap((void *)pads_base);
err7:
	iounmap((void *)rio_base);
err6:
	iounmap((void *)io_base);
err5:

#if CONF_REQUEST_MEM_REGION_EN
	release_mem_region(pads_phy_base, pads_phy_size);
err4:
	release_mem_region(rio_phy_base, rio_phy_size);
err3:
	release_mem_region(io_phy_base, io_phy_size);
err2:
#endif

err9:
	cdev_del(my_cdev);
err1:
	unregister_chrdev_region(devt, device_minor_count);
err0:
	return ret;
}

static int driver_remove(struct platform_device *pdev)
{
	printk("devtest: device_exit\n");

	free_irq(irq_echo, NULL);
	free_irq(irq_start, NULL);
	free_irq(irq_rescue, NULL);

	iounmap((void *)pads_base);
	iounmap((void *)rio_base);
	iounmap((void *)io_base);

#if CONF_REQUEST_MEM_REGION_EN
	release_mem_region(pads_phy_base, pads_phy_size);
	release_mem_region(rio_phy_base, rio_phy_size);
	release_mem_region(io_phy_base, io_phy_size);
#endif

	cdev_del(my_cdev);
	buzzer_off();
	pwm_put(buzzer_pwm);

	unregister_chrdev_region(devt, device_minor_count);

	return 0;
}

static int driver_suspend(struct platform_device *pdev, pm_message_t pm)
{
	return 0;
}

static int driver_resume(struct platform_device *pdev)
{
	return 0;
}

static struct platform_driver my_platform_driver = {
	.probe          = driver_probe,
	.remove         = driver_remove,
	.suspend        = driver_suspend,
	.resume         = driver_resume,
	.driver         = {
		.name   = DEVICE_NAME,
		.owner  = THIS_MODULE,
		.of_match_table = my_hcsr04_of_match,
	},
};

static int __init platform_device_init(void)
{
	int ret;

	printk("devtest: platform_device_init\n");

	ret = platform_driver_register(&my_platform_driver);
	if(ret) {
		printk("platform_driver_register failed (ret=%d)\n", ret);
	}

	return ret;
}

static void __exit platform_device_exit(void)
{
	printk("devtest: platform_device_exit\n");

	platform_driver_unregister(&my_platform_driver);
}

module_init(platform_device_init);
module_exit(platform_device_exit);

MODULE_LICENSE("GPL");
