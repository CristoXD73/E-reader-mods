# cc.sh OUT SRC [extra]  compile one kernel file the way Kobo's build does, but with clang
L=$PWD/../m/linux/v4.9; G=$PWD/gen; O=$1; C=$2; shift 2
xcrun clang -target armv7-linux-gnueabi -mcpu=cortex-a7 -nostdinc -isystem $(xcrun clang -print-resource-dir)/include \
 -I$G/first -I$L/arch/arm/include -I$G/arm/generated -I$L/include -I$G -I$L/arch/arm/include/uapi -I$G/arm/generated/uapi -I$L/include/uapi -I$G/generated/uapi -include $L/include/linux/kconfig.h \
 -D__KERNEL__ -D__LINUX_ARM_ARCH__=7 -DCC_HAVE_ASM_GOTO -DMODULE -DKBUILD_BASENAME="\"$(basename $C .c | tr - _)\"" -DKBUILD_MODNAME="\"${MOD:-x}\"" \
 -std=gnu89 -marm -mabi=aapcs-linux -mfloat-abi=soft -msoft-float -O2 -fno-strict-aliasing -fno-common -fshort-wchar -ffreestanding -fno-PIE -fno-pic -fno-delete-null-pointer-checks -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-strict-overflow -fno-optimize-sibling-calls -mlong-calls -fno-builtin -w -Wno-error -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-function-pointer-types "$@" $C -o $O
