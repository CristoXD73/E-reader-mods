/* Simulator only: ties the disk, touch, shell and screen parts into one add-on driver. */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/err.h>
#include <asm/termios.h>
struct hvc_struct; struct hv_ops;
/* this kernel has no hypervisor console, so plain serial ports are used instead */
int hvc_instantiate(uint32_t a,int b,const struct hv_ops *c){ return -19; }
struct hvc_struct *hvc_alloc(uint32_t a,int b,const struct hv_ops *c,int d){ return ERR_PTR(-19); }
int hvc_remove(struct hvc_struct *h){ return 0; }
int hvc_poll(struct hvc_struct *h){ return 0; }
void hvc_kick(void){}
void __hvc_resize(struct hvc_struct *h,struct winsize w){}
int simi_virtio(void),simi_virtio_mmio(void),simi_virtio_input(void),simi_virtio_blk(void),simi_virtio_console(void),simi_fb(void),simi_virtio_net(void);
#define GO(x) do{ int r=x(); printk(KERN_INFO "SIMDRV: " #x " = %d\n",r); }while(0)
static int __init sim_init(void){ GO(simi_virtio); GO(simi_virtio_blk); GO(simi_virtio_input); GO(simi_virtio_console); GO(simi_fb); GO(simi_virtio_net); GO(simi_virtio_mmio); return 0; }
module_init(sim_init);
MODULE_LICENSE("GPL");
