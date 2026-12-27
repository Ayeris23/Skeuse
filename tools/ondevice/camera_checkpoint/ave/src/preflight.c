/* Native 32-bit client: test the very same bridge before replacing the Camera plugin. */
#include "wire.h"
#include "staging32.h"
int main(void){
    setvbuf(stdout,NULL,_IOLBF,0);
    if(getuid()!=501||stage_resolve())return 1;
    Hello h={0};h.magic=MAGIC;h.w=1920;h.h=1080;h.cw=1920;h.ch=1088;h.stride=1920;
    Obj surface=make_surface(h.cw,h.ch,h.stride);
    if(!surface)return 1;
    int rc=1,fd=-1;
    if(describe(surface,h.cw,h.ch,h.stride,h.words,&h.alloc))goto done;
    h.surface=a.IOSurfaceGetID(surface);
    fd=socket(AF_UNIX,SOCK_STREAM,0);if(fd<0)goto done;
    socket_options(fd,5);
    struct sockaddr_un sa;socket_address(&sa);
    if(connect(fd,(struct sockaddr*)&sa,sizeof(sa)))goto done;
    Reply r={0};
    if(write_all(fd,&h,sizeof(h))||read_all(fd,&r,sizeof(r))||r.magic!=MAGIC||r.status||r.conf||r.bytes)goto done;
    for(unsigned i=0;i<3;i++){
        if(a.IOSurfaceLock(surface,0,NULL))goto done;
        uint8_t *y=a.IOSurfaceGetBaseAddressOfPlane(surface,0),*uv=a.IOSurfaceGetBaseAddressOfPlane(surface,1);
        if(!y||!uv||a.IOSurfaceGetBytesPerRowOfPlane(surface,0)!=h.stride||
           a.IOSurfaceGetBytesPerRowOfPlane(surface,1)!=h.stride){
            a.IOSurfaceUnlock(surface,0,NULL);goto done;
        }
        memset(y,60+i*40,h.stride*h.ch);memset(uv,128,h.stride*h.ch/2);
        if(a.IOSurfaceUnlock(surface,0,NULL))goto done;
        Request q={MAGIC,i,i,30,0,1,30,0};
        if(write_all(fd,&q,sizeof(q))||read_all(fd,&r,sizeof(r))||r.magic!=MAGIC||r.status||
           !r.bytes||r.bytes>MAX_AU||r.conf>MAX_CONF||(i==0&&(!r.conf||!r.key))||(i&&r.conf))goto done;
        unsigned char *p=malloc(r.bytes+r.conf);if(!p)goto done;
        int err=read_all(fd,p,r.bytes+r.conf);
        if(!i&&p[0]!=1)err=1;
        free(p);if(err)goto done;
        printf("Bridge frame %u: compressed=%u avcC=%u\n",i+1,r.bytes,r.conf);
    }
    puts("BRIDGE PREFLIGHT PASS: three padded 1080p hardware samples");rc=0;
done:
    if(fd>=0)close(fd);
    a.CFRelease(surface);return rc;
}
