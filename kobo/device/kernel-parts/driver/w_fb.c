/* Simulator only: a screen that looks like Kobo's "hwtcon" e-paper screen to programs. The reader draws into
 * one picture; only the area it asks to update is copied to the visible one, as on e-paper.
 * E-paper speed: an update shows only after the time the real panel needs for its kind (A2, DU, grays, color,
 * full clean), taken from the picture when the update starts, as the panel does. Updates to the same area wait
 * for each other; a waiting one takes in later ones for that area. "Wait for update complete" really waits.
 * Times in ms, changeable at /sys/module/simdrv/parameters/; eink_speed=0 shows every update at once. */
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/fb.h>
#include <linux/io.h>
#include <linux/delay.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <linux/kthread.h>
#include <linux/wait.h>
#include <linux/spinlock.h>
#include <linux/jiffies.h>
#include <asm/cacheflush.h>
#include <linux/hwtcon_ioctl_cmd.h>
/* Published E Ink figures for this kind of panel until measured on the Kobo (bin/kobo einktime). */
static int eink_speed=1, ms_a2=120, ms_du=260, ms_gray=450, ms_color=450, ms_init=2000;
module_param(eink_speed,int,0644); module_param(ms_a2,int,0644); module_param(ms_du,int,0644);
module_param(ms_gray,int,0644); module_param(ms_color,int,0644); module_param(ms_init,int,0644);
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

/* ---- e-paper speed ---- */
#define NU 32
enum { FREE, WAITING, STARTING, RUNNING, ENDING };
struct upd { int st,ms,nmk; u32 x,y,w,h,seq; unsigned long end; u32 *buf; u32 mk[8]; };
static struct upd uq[NU]; static u32 useq; static int ukick; static DEFINE_SPINLOCK(ul);
static DECLARE_WAIT_QUEUE_HEAD(uwork); static DECLARE_WAIT_QUEUE_HEAD(udone);
static int over(const struct upd *a,u32 x,u32 y,u32 w,u32 h){ return a->x<x+w && x<a->x+a->w && a->y<y+h && y<a->y+a->h; }
/* how long the panel takes for this update */
static int kind_ms(const struct hwtcon_update_data *u,u32 x,u32 y,u32 w,u32 h){
	u32 i,j;
	if(u->flags&(HWTCON_FLAG_FORCE_A2_OUTPUT|HWTCON_FLAG_FORCE_A2_OUTPUT_WHITE|HWTCON_FLAG_FORCE_A2_OUTPUT_BLACK)) return ms_a2;
	switch(u->waveform_mode){
	case WAVEFORM_MODE_A2: return ms_a2;
	case WAVEFORM_MODE_DU: return ms_du;
	case WAVEFORM_MODE_INIT: return ms_init;
	case WAVEFORM_MODE_GCC16: case WAVEFORM_MODE_GLRC16: return ms_color;
	case WAVEFORM_MODE_AUTO: break;
	default: return ms_gray; }
	/* AUTO: black-and-white (DU) when the area holds only black and white, otherwise grays or color */
	for(i=y;i<y+h;i++){ const u32 *r=(const u32*)((u8 __force*)draw+i*STRIDE)+x;
		for(j=0;j<w;j++){ u32 c=r[j]&0xffffff; int R,G,B,mx,mn; if(!c||c==0xffffff) continue;
			R=c&255; G=c>>8&255; B=c>>16&255; mx=max(R,max(G,B)); mn=min(R,min(G,B)); return mx-mn>24?ms_color:ms_gray; } }
	return ms_du;
}
static void addmk(u32 *mk,int *n,u32 m){ if(*n==8){ memmove(mk,mk+1,7*sizeof *mk); *n=7; } mk[(*n)++]=m; }
static void submit(const struct hwtcon_update_data *u){
	u32 x=u->update_region.left,y=u->update_region.top,w=u->update_region.width,h=u->update_region.height,mk[8]; int ms,i,k,n=0,again; unsigned long f; struct upd *e=NULL;
	if(x>=W||y>=H||!w||!h) return; if(w>W-x) w=W-x; if(h>H-y) h=H-y;
	ms=kind_ms(u,x,y,w,h);
	spin_lock_irqsave(&ul,f);
	do{ again=0; for(i=0;i<NU;i++){ struct upd *q=&uq[i]; u32 x1,y1; if(q->st!=WAITING||!over(q,x,y,w,h)) continue;
		/* an update still waiting for this area takes this one in, as the panel merges them */
		x1=max(x+w,q->x+q->w); y1=max(y+h,q->y+q->h); x=min(x,q->x); y=min(y,q->y); w=x1-x; h=y1-y; ms=max(ms,q->ms);
		for(k=0;k<q->nmk;k++) addmk(mk,&n,q->mk[k]); q->st=FREE; again=1; } }while(again);
	addmk(mk,&n,u->update_marker);
	for(i=0;i<NU&&!e;i++) if(uq[i].st==FREE) e=&uq[i];
	if(!e){ spin_unlock_irqrestore(&ul,f); paint(x,y,w,h); return; }   /* 32 areas busy at once: never happens in practice */
	e->x=x; e->y=y; e->w=w; e->h=h; e->ms=ms; e->seq=++useq; e->buf=NULL; e->nmk=n; memcpy(e->mk,mk,n*sizeof *mk); e->st=WAITING; ukick=1;
	spin_unlock_irqrestore(&ul,f); wake_up(&uwork);
}
static int mkdone(u32 m){ int i,k,busy=0; unsigned long f; spin_lock_irqsave(&ul,f);
	for(i=0;i<NU&&!busy;i++) if(uq[i].st!=FREE) for(k=0;k<uq[i].nmk;k++) if(uq[i].mk[k]==m){ busy=1; break; }
	spin_unlock_irqrestore(&ul,f); return !busy; }
static int uthread(void *a){
	while(!kthread_should_stop()){
		unsigned long f; long tmo=MAX_SCHEDULE_TIMEOUT; int i,j; struct upd *e=NULL; u32 r;
		spin_lock_irqsave(&ul,f); ukick=0;
		for(i=0;i<NU&&!e;i++) if(uq[i].st==RUNNING&&time_after_eq(jiffies,uq[i].end)) e=&uq[i];
		if(e){ e->st=ENDING; spin_unlock_irqrestore(&ul,f);   /* done: the new picture is on the panel */
			if(e->buf){ for(r=0;r<e->h;r++) memcpy((u8 __force*)show+(e->y+r)*STRIDE+e->x*4,e->buf+r*e->w,e->w*4); wmb(); vfree(e->buf); e->buf=NULL; }
			else paint(e->x,e->y,e->w,e->h);
			spin_lock_irqsave(&ul,f); e->st=FREE; spin_unlock_irqrestore(&ul,f); wake_up_all(&udone); continue; }
		for(i=0;i<NU;i++){ struct upd *p=&uq[i]; if(p->st!=WAITING) continue;
			for(j=0;j<NU;j++){ const struct upd *q=&uq[j]; if((q->st==STARTING||q->st==RUNNING||q->st==ENDING)&&over(q,p->x,p->y,p->w,p->h)) break; }
			if(j==NU&&(!e||p->seq<e->seq)) e=p; }
		if(e){ e->st=STARTING; spin_unlock_irqrestore(&ul,f);   /* start: the panel takes the picture as it is now */
			e->buf=vmalloc(e->w*e->h*4);
			if(e->buf) for(r=0;r<e->h;r++) memcpy(e->buf+r*e->w,(u8 __force*)draw+(e->y+r)*STRIDE+e->x*4,e->w*4);
			spin_lock_irqsave(&ul,f); e->end=jiffies+msecs_to_jiffies(e->ms); e->st=RUNNING; spin_unlock_irqrestore(&ul,f); continue; }
		for(i=0;i<NU;i++) if(uq[i].st==RUNNING){ long t=(long)(uq[i].end-jiffies); if(t<1) t=1; if(t<tmo) tmo=t; }
		spin_unlock_irqrestore(&ul,f);
		wait_event_interruptible_timeout(uwork,ukick||kthread_should_stop(),tmo);
	}
	return 0;
}
static int ioctl(struct fb_info *f,unsigned int cmd,unsigned long arg){
	void __user *p=(void __user*)arg; struct hwtcon_update_data u; static struct hwtcon_panel_info pi; int v;
	switch(cmd){
	case HWTCON_SEND_UPDATE: if(copy_from_user(&u,p,sizeof u)) return -EFAULT; if(paused) return 0;
		if(eink_speed) submit(&u); else paint(u.update_region.left,u.update_region.top,u.update_region.width,u.update_region.height); return 0;
	case HWTCON_GET_TEMPERATURE: return put_user(temp,(int __user*)p)?-EFAULT:0;
	case HWTCON_GET_PWRDOWN_DELAY: return put_user(delay_ms,(int __user*)p)?-EFAULT:0;
	case HWTCON_SET_PWRDOWN_DELAY: if(get_user(v,(int __user*)p)) return -EFAULT; delay_ms=v; return 0;
	case HWTCON_WAIT_FOR_UPDATE_COMPLETE: if(get_user(v,(int __user*)p)) return -EFAULT;
		wait_event_interruptible_timeout(udone,mkdone((u32)v),msecs_to_jiffies(5000)); return put_user(0,(u32 __user*)p+1)?-EFAULT:0;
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
	if(IS_ERR(kthread_run(uthread,NULL,"simeink"))) eink_speed=0;   /* no worker: show updates at once */
	/* Kobo's input code notes the time of every touch in its screen driver's private data
	 * (hwtcon_fb_set_last_event_sync). That driver has no chip here, so lend it ours. Exact kernel only. */
	{ const u32 *t=(const u32*)0xc04da37cUL; BUILD_BUG_ON(offsetof(struct fb_info,par)!=0x25c);
	  if(t[0]==0xe3093eb0&&t[1]==0xe34c30f3&&t[4]==0xe593425c){ struct fb_info **g=(struct fb_info**)0xc0f39eb0UL; if(!*g) *g=f; printk(KERN_INFO "SIMDRV: touch notes ready\n"); }
	  else printk(KERN_ERR "SIMDRV: not the expected kernel\n"); }
	return r;
}
