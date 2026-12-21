#include <linux/module.h>
int a[sizeof(struct module)]; int b[__builtin_offsetof(struct module,init)]; int c[__builtin_offsetof(struct module,exit)];
