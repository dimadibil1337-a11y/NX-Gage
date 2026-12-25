/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Keep the ordinary libnx service and constructor sequence, but bring SD
 * online first and persist progress through each step before entering C++.
 */
#include <switch.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
extern u32 __nx_applet_type;
extern void __libnx_init_time(void), __libnx_init_cwd(void);
extern void __nx_win_init(void) __attribute__((weak));
extern void userAppInit(void) __attribute__((weak));
extern void _start(void);
static FsFileSystem *trace_fs;
static bool socket_ready;
void userAppExit(void){if(socket_ready)socketExit();}
static const char trace_path[]="/eka2l1-startup-014.log";
static void trace(const char *s){
    if(!trace_fs)return;
    FsFile f; s64 offset=0;
    fsFsCreateFile(trace_fs,trace_path,0,0);
    if(R_FAILED(fsFsOpenFile(trace_fs,trace_path,FsOpenMode_Write|FsOpenMode_Append,&f)))return;
    if(R_SUCCEEDED(fsFileGetSize(&f,&offset)))fsFileWrite(&f,offset,s,strlen(s),FsWriteOption_Flush);
    fsFileClose(&f);
}
static void trace_num(const char *tag,u64 n){
    char buf[128];size_t k=0;
    while(tag[k]&&k<100){buf[k]=tag[k];k++;}
    buf[k++]=' ';buf[k++]='0';buf[k++]='x';
    static const char digits[]="0123456789abcdef";
    for(int j=60;j>=0;j-=4)buf[k++]=digits[(n>>j)&15];
    buf[k++]='\n';buf[k]=0;trace(buf);
}
/* Keep the standard libnx fatal path, but record native exception addresses
 * without malloc/stdout. The extra stack is only used on an actual fault. */
__attribute__((aligned(16))) u8 __nx_exception_stack[0x10000];
u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);
void __libnx_exception_handler(ThreadExceptionDump *d) {
    trace("\nNATIVE EXCEPTION\n");
    trace_num("description", d->error_desc);
    trace_num("pc", d->pc.x);
    trace_num("pc module offset", d->pc.x - (uintptr_t)&_start);
    trace_num("lr module offset", d->lr.x - (uintptr_t)&_start);
    trace_num("sp", d->sp.x);
    trace_num("far", d->far.x);
    trace_num("esr", d->esr);
    trace_num("x0", d->cpu_gprs[0].x);
    trace_num("x1", d->cpu_gprs[1].x);
    trace_num("x2", d->cpu_gprs[2].x);
    trace_num("x3", d->cpu_gprs[3].x);
}
void __appInit(void){
    Result rc=smInitialize();
    if(R_FAILED(rc))diagAbortWithResult(MAKERESULT(Module_Libnx,LibnxError_InitFail_SM));
    rc=fsInitialize();
    if(R_FAILED(rc))diagAbortWithResult(MAKERESULT(Module_Libnx,LibnxError_InitFail_FS));
    rc=fsdevMountSdmc();
    if(R_SUCCEEDED(rc))trace_fs=fsdevGetDeviceFileSystem("sdmc");
    trace("\nNX Gage 0.0.14: SM and SD initialized\n");
    if(hosversionGet()==0){
        rc=setsysInitialize();
        if(R_SUCCEEDED(rc)){SetSysFirmwareVersion fw;rc=setsysGetFirmwareVersion(&fw);if(R_SUCCEEDED(rc))hosversionSet(MAKEHOSVERSION(fw.major,fw.minor,fw.micro));setsysExit();}
    }
    trace_num("HOS",hosversionGet());
    rc=appletInitialize();trace_num("appletInitialize",rc);
    if(R_FAILED(rc))diagAbortWithResult(MAKERESULT(Module_Libnx,LibnxError_InitFail_AM));
    if(__nx_applet_type!=AppletType_None){rc=hidInitialize();trace_num("hidInitialize",rc);if(R_FAILED(rc))diagAbortWithResult(MAKERESULT(Module_Libnx,LibnxError_InitFail_HID));}
    rc=timeInitialize();trace_num("timeInitialize",rc);
    if(R_FAILED(rc))diagAbortWithResult(MAKERESULT(Module_Libnx,LibnxError_InitFail_Time));
    __libnx_init_time();__libnx_init_cwd();
    trace("before native window\n");
    if(&__nx_win_init)__nx_win_init();
    trace("native window initialized\n");
    /* The C++ default looper constructs a libuv signal/async loop before main.
     * On Horizon uv_pipe is implemented with BSD loopback sockets. Initialize
     * the socket service BEFORE constructors, otherwise libuv aborts. */
    rc=socketInitializeDefault();trace_num("socketInitializeDefault",rc);
    if(R_FAILED(rc))diagAbortWithResult(rc);
    socket_ready=true;
    setenv("UV_THREADPOOL_SIZE","2",0);setenv("UV_THREADPOOL_STACK_SIZE","1048576",0);
    int pair[2];
    if(pipe(pair)==0){
        char c='x';ssize_t n=write(pair[1],&c,1);trace_num("loopback pipe write result",(u64)n);
        close(pair[0]);close(pair[1]);
    }else trace_num("loopback pipe errno",(u64)errno);
    if(&userAppInit)userAppInit();
    trace("before C++ constructors\n");
}
/* Mirrors newlib's original __libc_init_array. Log the start of each
 * constructor, including its module-relative PC. No constructors are skipped. */
extern void (*__preinit_array_start[])(void),(*__preinit_array_end[])(void);
extern void (*__init_array_start[])(void),(*__init_array_end[])(void);
extern void _init(void);
void __libc_init_array(void){
    for(void (**p)(void)=__preinit_array_start;p<__preinit_array_end;p++){
        trace_num("preinit PC",(uintptr_t)*p-(uintptr_t)&_start);(*p)();
    }
    trace("before _init\n");_init();
    unsigned i=0;
    for(void (**p)(void)=__init_array_start;p<__init_array_end;p++,i++){
        trace_num("ctor index",i);trace_num("ctor PC",(uintptr_t)*p-(uintptr_t)&_start);(*p)();
    }
    trace("all constructors completed\n");
}
