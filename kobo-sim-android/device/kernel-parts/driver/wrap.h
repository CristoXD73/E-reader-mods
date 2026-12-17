#include <linux/module.h>
#include <linux/init.h>
#undef module_init
#undef module_exit
#undef EXPORT_SYMBOL
#undef EXPORT_SYMBOL_GPL
#undef MODULE_DEVICE_TABLE
#undef MODULE_LICENSE
#undef MODULE_AUTHOR
#undef MODULE_DESCRIPTION
#undef MODULE_VERSION
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define MODULE_DEVICE_TABLE(a,b)
#define MODULE_LICENSE(x)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_VERSION(x)
#define CAT_(a,b) a##b
#define CAT(a,b) CAT_(a,b)
#define module_init(f) int CAT(simi_,PART)(void){ return f(); }
#define module_exit(f)
