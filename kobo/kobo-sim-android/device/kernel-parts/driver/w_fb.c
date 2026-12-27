/* Simulator only: a screen that looks like Kobo's "hwtcon" e-paper screen to programs. The reader draws into
 * one picture; only the area it asks to update is copied to the visible one, as on e-paper. */
#include <linux/module.h>
#include <linux/fb.h>
#include <linux/io.h>
#include <linux/delay.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <asm/cacheflush.h>
#include <linux/hwtcon_ioctl_cmd.h>
#define W 1072
#define H 1448
#define STRIDE (W*4)
#define LEN PAGE_ALIGN(STRIDE*H)
#define DRAW 0x56000000UL   /* inside memory this board sets aside for the sound chip */
#define SHOW 0x56800000UL
#define CTL  0x56f00000UL
static void __iomem *draw,*show,*cfg; static u8 *ctl; static u32 pal[16]; static int paused,delay_ms,cfa,temp=25;
static void dma(u32 c,u32 phys,u32 len){ volatile __be32 *a=(void*)ctl; a[0]=cpu_to_be32(c); a[1]=cpu_to_be32(len); a[2]=0; a[3]=cpu_to_be32(phys); wmb(); iowrite32be(0,cfg+16); iowrite32be(CTL,cfg+20); while(be32_to_cpu(a[0])&~1u) cpu_relax(); }
static void paint(u32 x,u32 y,u32 w,u32 h){ u32 i; if(x>=W||y>=H) return; if(w>W-x) w=W-x; if(h>H-y) h=H-y; for(i=y;i<y+h;i++) memcpy((void __force*)show+i*STRIDE+x*4,(void __force*)draw+i*STRIDE+x*4,w*4); wmb(); }
static int ioctl(struct fb_info *f,unsigned int cmd,unsigned long arg){
	void __user *p=(void __user*)arg; struct hwtcon_update_data u; static struct hwtcon_panel_info pi; int v;
	switch(cmd){
	case HWTCON_SEND_UPDATE: if(copy_from_user(&u,p,sizeof u)) return -EFAULT; if(!paused) paint(u.update_region.left,u.update_region.top,u.update_region.width,u.update_region.height); return 0;
	case HWTCON_GET_TEMPERATURE: return put_user(temp,(int __user*)p)?-EFAULT:0;
	case HWTCON_GET_PWRDOWN_DELAY: return put_user(delay_ms,(int __user*)p)?-EFAULT:0;
	case HWTCON_SET_PWRDOWN_DELAY: if(get_user(v,(int __user*)p)) return -EFAULT; delay_ms=v; return 0;
	case HWTCON_WAIT_FOR_UPDATE_COMPLETE: return put_user(0,(u32 __user*)p+1)?-EFAULT:0;
	case HWTCON_SET_PAUSE: paused=1; return 0;
	case HWTCON_SET_RESUME: paused=0; return 0;
	case HWTCON_GET_PAUSE: return put_user(paused,(int __user*)p)?-EFAULT:0;
	case HWTCON_GET_CFA_MODE: return put_user(cfa,(int __user*)p)?-EFAULT:0;
	case HWTCON_GET_PANEL_INFO: pi.temp=temp; return copy_to_user(p,&pi,sizeof pi)?-EFAULT:0;
	case HWTCON_SET_WAVEFORM_MODES: case HWTCON_SET_TEMPERATURE: case HWTCON_WAIT_FOR_UPDATE_SUBMISSION:
	case HWTCON_SET_AUTO_UPDATE_MODE: case HWTCON_SET_NIGHTMODE: case HWTCON_SET_CFA_MODE: return 0;
	}
	printk(KERN_INFO "SIMDRV: unknown screen command %x\n",cmd); return -EINVAL;
}
static int setcol(unsigned r,unsigned a,unsigned b,unsigned c,unsigned d,struct fb_info *i){ return 0; }
static void nofill(struct fb_info *i,const struct fb_fillrect *r){} static void nocopy(struct fb_info *i,const struct fb_copyarea *r){} static void noimg(struct fb_info *i,const struct fb_image *r){}
static int check(struct fb_var_screeninfo *v,struct fb_info *i){ u32 rot=v->rotate,act=v->activate; *v=i->var; v->rotate=rot&3; v->activate=act; return 0; }
static struct fb_ops ops={ .owner=THIS_MODULE,.fb_ioctl=ioctl,.fb_setcolreg=setcol,.fb_check_var=check,.fb_fillrect=nofill,.fb_copyarea=nocopy,.fb_imageblit=noimg };
int simi_fb(void){
	struct fb_info *f; u32 i,n,key=0; u8 *d; int r;
	cfg=ioremap(0x09020000,0x18); ctl=(u8 __force*)ioremap(CTL,PAGE_SIZE*4); draw=ioremap_wc(DRAW,LEN); show=ioremap_wc(SHOW,LEN);
	if(!cfg||!ctl||!draw||!show) return -ENOMEM;
	memset((void __force*)draw,0xff,LEN); memset((void __force*)show,0xff,LEN);
	d=ctl+4096; dma(0x19u<<16|8|2,CTL+4096,4096); n=be32_to_cpup((void*)d);
	for(i=0;i<n&&i<60;i++){ u8 *e=d+4+i*64; if(!memcmp(e+8,"etc/ramfb",10)){ key=(e[4]<<8)|e[5]; } }
	if(!key) return -ENODEV;
	{ __be32 *c=(void*)(ctl+16); c[0]=0; c[1]=cpu_to_be32(SHOW); c[2]=cpu_to_be32(0x34324258); c[3]=0; c[4]=cpu_to_be32(W); c[5]=cpu_to_be32(H); c[6]=cpu_to_be32(STRIDE); wmb(); dma(key<<16|8|16,CTL+16,28); }
	f=framebuffer_alloc(8192,NULL); if(!f) return -ENOMEM;
	strcpy(f->fix.id,"hwtcon"); f->fix.smem_start=DRAW; f->fix.smem_len=LEN; f->fix.type=FB_TYPE_PACKED_PIXELS; f->fix.visual=FB_VISUAL_TRUECOLOR; f->fix.line_length=STRIDE; f->fix.accel=FB_ACCEL_NONE;
	f->var.xres=f->var.xres_virtual=W; f->var.yres=f->var.yres_virtual=H; f->var.bits_per_pixel=32; f->var.rotate=3;
	f->var.red=(struct fb_bitfield){0,8,0}; f->var.green=(struct fb_bitfield){8,8,0}; f->var.blue=(struct fb_bitfield){16,8,0}; f->var.transp=(struct fb_bitfield){24,8,0};
	f->screen_base=draw; f->screen_size=LEN; f->fbops=&ops; f->flags=FBINFO_FLAG_DEFAULT; f->pseudo_palette=pal; r=register_framebuffer(f);
	/* Kobo's input code notes the time of every touch in its screen driver's private data
	 * (hwtcon_fb_set_last_event_sync). That driver has no chip here, so lend it ours. Exact kernel only. */
	{ const u32 *t=(const u32*)0xc04da37cUL; BUILD_BUG_ON(offsetof(struct fb_info,par)!=0x25c);
	  if(t[0]==0xe3093eb0&&t[1]==0xe34c30f3&&t[4]==0xe593425c){ struct fb_info **g=(struct fb_info**)0xc0f39eb0UL; if(!*g) *g=f; printk(KERN_INFO "SIMDRV: touch notes ready\n"); }
	  else printk(KERN_ERR "SIMDRV: not the expected kernel\n"); }
	return r;
}
