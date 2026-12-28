"""patch_a9screen.py FILE : only ask the binder driver for work when it has some. Every empty question cost a system call and a line in the kernel's log ("ioctl ... returned -11")"""
import sys; p=sys.argv[1]; s=open(p).read(); a='int got=io(in,sizeof in);'; assert s.count(a)==1
s=s.replace(a,'struct pollfd bq={bf,POLLIN,0}; int got=poll(&bq,1,0)>0?io(in,sizeof in):0;'); open(p,'w').write(s)
s=open(p).read(); a='&&!strstr(q->name,"MainLauncher")) appup=1;'; assert s.count(a)==1
s=s.replace(a,'&&!strstr(q->name,"MainLauncher")&&!appup){ appup=1; int u=open("/dev/a9up",O_WRONLY|O_CLOEXEC); if(u>=0){ write(u,"1\\n",2); close(u); } }'); open(p,'w').write(s)
