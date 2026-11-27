# RK754 四源缩放输出的 MPP 缓冲组归属

按 [RK749](realtime-composition-rk749-validation.md) 的全部实际命令运行，标识改为 rk754，CLI 前增加 LD_PRELOAD="$PWD/probe.so"。独立探针使用 gcc -I../../out/dependency-work/prefix-mpp-cancel-eos-20261118/include/rockchip -O2 -shared -fPIC probe.c -ldl -o probe.so，进程映射确认加载。CLI 790028，目标源 790026/790027，监控 790030/790031，本机源 36496/25516，VLC 7492。

按 5136384 字节及 rkmpp_drm_pool_alloc 调用者过滤。同一线程连续向同一 MPP 组成功申请的次数，源 0（节点 26，组 0xa80e2e8）和源 1（节点 45，组 0xa800f28）均达到 253 后下一次申请失败；源 2（节点 69）最后记录的成功计数为 64，源 3（节点 93）为 16。成功仅在二的幂次打印，失败打印精确计数。累计申请不等于当前占用。独立 fdinfo 末三次按 inode 去重记录 444、515、596 张。四路最大引用规划数均为 10207，该数未作为物理容量。此次未记录谁持有输出帧最后一个引用。

MPP 的 DMA heap 分配报告 Cannot allocate memory，CLI 以 av_buffersink_get_frame(video) failed: Generic error in an external library (native=-542398533) 退出 1。平均单核口径 CPU 234.135323%，峰值工作集 75624448 字节，droppedBuffers=0。目标源清理退出 255，VLC 文件 0 字节；无重入或漂移验收结果。

```c
#define _GNU_SOURCE
#include "mpp_buffer.h"
#include <dlfcn.h>
#include <sys/prctl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
static __typeof__(&mpp_buffer_get_with_tag) next_get;
static __thread MppBufferGroup last;
static __thread unsigned long count;
__attribute__((constructor)) static void init(void){next_get=dlsym(RTLD_NEXT,"mpp_buffer_get_with_tag");}
MPP_RET mpp_buffer_get_with_tag(MppBufferGroup g,MppBuffer *b,size_t n,const char *tag,const char *caller){
 if(!next_get)next_get=dlsym(RTLD_NEXT,"mpp_buffer_get_with_tag");
 MPP_RET r=next_get(g,b,n,tag,caller);
 if(n==5136384 && caller && !strcmp(caller,"rkmpp_drm_pool_alloc")){
 if(last!=g){last=g;count=0;}
 if(!r)++count;
 if(r || !(count&(count-1))){char name[16]={0};prctl(PR_GET_NAME,name);dprintf(2,"RK754 group=%p thread=%s consecutive_gets=%lu result=%d\n",g,name,count,r);}
 }
 return r;
}
```
