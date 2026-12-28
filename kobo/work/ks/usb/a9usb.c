/* a9usb: lets the Kobo's USB-C port be a USB host, so USB headphones can be plugged in (a USB-C to 3.5 mm adapter with its own sound chip,
 * or USB-C earphones). Kobo's kernel already has all of it: the host controller, the USB sound driver and a 5 V output for the port.
 * Only the switch is missing, because Kobo's own software never uses it. This adds the switch, as /proc/a9usb:
 *   echo host > /proc/a9usb      the port becomes a host and puts out 5 V (refused while a charger or computer is plugged in)
 *   echo device > /proc/a9usb    back to normal: charging and the computer link work again
 *   echo vbus0 / vbus1           only the 5 V off / on again, while a host (to look whether a charger was plugged in)
 *   echo hostext > /proc/a9usb   a host WITHOUT our 5 V, only while someone else powers the port (a splitter with a charger on it): the Kobo's
 *                                own 5 V switch (GPIO 27) turned out to power nothing (25 mV measured on 2026-12-17), so headphones need outside power
 *   cat /proc/a9usb              e.g. "host vbus=1 power=0 cable=0 mv=5010"   power: charger type the charger chip saw last (0 = none),
 *                                cable: "computer connected" for the port driver, mv: the port's voltage now, measured by the charger chip
 * The work is done the way the port driver itself does it (mtu3_dr.c: ssusb_set_mode), through its own cable events, so its bookkeeping stays right.
 * Built with work/ks/usb/build.sh. Kernel 4.9.77 of the Kobo Clara Colour; field positions checked against that kernel's code on 2026-12-16. */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#include <linux/mutex.h>
#include <linux/kallsyms.h>
#include <linux/platform_device.h>
#include <linux/regulator/consumer.h>
#include <linux/power_supply.h>
#include <linux/extcon.h>
#include "mtu3.h"
MODULE_LICENSE("GPL");

extern void mt_usb_host_connect(void), mt_usb_host_disconnect(void);
enum { ID_FLOAT = 1, ID_GROUND, VBUS_OFF, VBUS_VALID };     /* the port driver's mailbox states (ssusb_id_notifier, ssusb_vbus_notifier) */
static void (*mailbox)(struct otg_switch_mtk *, int);
static DEFINE_MUTEX(lock);
static struct device *port;
static int vbus_off_here;        /* the 5 V was switched off by "vbus0" and is owed a switch-on */
static int ext_host;             /* a host on someone else's 5 V ("hostext"): ours stays off */

static struct ssusb_mtk *ss(void) { return port ? dev_get_drvdata(port) : NULL; }
static int charger(enum power_supply_property what)
{
	struct power_supply *p = power_supply_get_by_name("bd71827_ac");
	union power_supply_propval v = { .intval = -1 };
	if (!p) return -1;
	if (power_supply_get_property(p, what, &v)) v.intval = -1;
	power_supply_put(p);
	return v.intval;
}
static int ext_power(void) { return charger(POWER_SUPPLY_PROP_ONLINE); }
static int port_mv(void) { int uv = charger(POWER_SUPPLY_PROP_VOLTAGE_NOW); return uv < 0 ? -1 : uv / 1000; }
#define SOMEONE_ELSES_5V(mv) ((mv) < 0 || (mv) > 3000)     /* measured while our own 5 V is off */
static int cable(struct ssusb_mtk *s) { return s->otg_switch.edev ? extcon_get_state(s->otg_switch.edev, EXTCON_USB) : -1; }

static void to_device(struct ssusb_mtk *s)
{
	mt_usb_host_disconnect();       /* driver: not a host, 5 V off, host controller stopped */
	vbus_off_here = 0;              /* the driver found the 5 V off and left it so: nothing owed */
	ext_host = 0;
	msleep(1500);                   /* lets the charger chip see the 5 V gone and send its own events */
	/* while a host, the driver ignores "computer connected"; if the charger chip says so now, start the computer side, or its next
	 * "disconnected" would switch off what was never switched on */
	if (cable(s) == 1 && mailbox) mailbox(&s->otg_switch, VBUS_VALID);
}

static int show(struct seq_file *f, void *x)
{
	struct ssusb_mtk *s = ss();
	struct regulator *v;
	if (!s) { seq_printf(f, "no port\n"); return 0; }
	v = s->otg_switch.vbus;
	seq_printf(f, "%s%s vbus=%d power=%d cable=%d mv=%d\n", s->is_host ? "host" : "device", s->is_host && ext_host ? "ext" : "", v ? regulator_is_enabled(v) : -1, ext_power(), cable(s), port_mv());
	return 0;
}
static int opn(struct inode *i, struct file *f) { return single_open(f, show, NULL); }
static ssize_t wr(struct file *f, const char __user *u, size_t n, loff_t *o)
{
	char b[16];
	struct ssusb_mtk *s = ss();
	struct regulator *v;
	ssize_t r = n;
	if (!s) return -ENODEV;
	memset(b, 0, sizeof b);
	if (copy_from_user(b, u, min(n, sizeof b - 1))) return -EFAULT;
	v = s->otg_switch.vbus;
	mutex_lock(&lock);
	if (!strncmp(b, "host", 4) && strncmp(b, "hostext", 7)) {
		if (s->is_host) ;
		else if (ext_power() != 0 || cable(s) == 1 || SOMEONE_ELSES_5V(port_mv())) r = -EBUSY;   /* a charger or computer is there: never put 5 V against it */
		else { mt_usb_host_connect(); vbus_off_here = 0; }           /* driver: clocks, host controller, 5 V on */
	} else if (!strncmp(b, "hostext", 7)) {
		if (s->is_host) ;
		else if (cable(s) == 1) r = -EBUSY;                                   /* a computer: it is the host, and the dev link runs on it */
		else if (ext_power() == 0 && !SOMEONE_ELSES_5V(port_mv())) r = -ENXIO;  /* nobody powers the port: headphones would get nothing */
		else { int t; mt_usb_host_connect(); msleep(1000);   /* the driver switches our 5 V on from its own work queue, maybe more than once */
			for (t = 0; v && t < 4 && regulator_is_enabled(v); t++) { regulator_disable(v); msleep(20); } ext_host = 1; vbus_off_here = 0; }
	} else if (!strncmp(b, "device", 6)) {
		if (s->is_host) to_device(s);
	} else if (!strncmp(b, "vbus0", 5)) {
		if (!s->is_host || !v) r = -EINVAL;
		else if (!vbus_off_here && regulator_is_enabled(v)) { regulator_disable(v); vbus_off_here = 1; }
	} else if (!strncmp(b, "vbus1", 5)) {
		if (!s->is_host || !v || ext_host) r = -EINVAL;
		else if (vbus_off_here) { if (SOMEONE_ELSES_5V(port_mv())) r = -EBUSY; else if (!regulator_enable(v)) vbus_off_here = 0; else r = -EIO; }
	} else r = -EINVAL;
	mutex_unlock(&lock);
	return r;
}
static const struct file_operations fops = { .owner = THIS_MODULE, .open = opn, .read = seq_read, .write = wr, .llseek = seq_lseek, .release = single_release };

static int __init a9usb_init(void)
{
	port = bus_find_device_by_name(&platform_bus_type, NULL, "11211000.usb");
	if (!port || !dev_get_drvdata(port)) { pr_err("a9usb: no USB port driver\n"); if (port) put_device(port); return -ENODEV; }
	mailbox = (void *)kallsyms_lookup_name("ssusb_set_mailbox");
	if (!proc_create_data("a9usb", 0600, NULL, &fops, NULL)) { put_device(port); return -ENOMEM; }
	pr_info("a9usb: ready%s\n", mailbox ? "" : " (no mailbox)");
	return 0;
}
static void __exit a9usb_exit(void)
{
	struct ssusb_mtk *s = ss();
	remove_proc_entry("a9usb", NULL);
	mutex_lock(&lock);
	if (s && s->is_host) to_device(s);
	mutex_unlock(&lock);
	put_device(port);
}
module_init(a9usb_init);
module_exit(a9usb_exit);
