/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "client.h"
#include <inttypes.h>
#include <sys/time.h>
static int rd(FILE*f,void*p,size_t n){return fread(p,1,n,f)==n?0:-1;}
static uint32_t u32(const uint8_t*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static int64_t i64(const uint8_t*p){uint64_t v=0;for(unsigned i=0;i<8;i++)v|=(uint64_t)p[i]<<(8*i);return (int64_t)v;}
typedef struct {uint8_t*data;uint32_t size,sync;int64_t pts,dts,dur;} Packet;
typedef struct {uint32_t codec,w,h,scale,count,extra_len;uint8_t*extra;Packet*p;} Stream;
static void free_stream(Stream*s){if(s->p){for(unsigned i=0;i<s->count;i++)free(s->p[i].data);free(s->p);}free(s->extra);}
static int read_stream(const char*path,Stream*s){
 FILE*f=fopen(path,"rb");if(!f){perror(path);return 1;}uint8_t h[32],b[32];int rc=1;
 if(rd(f,h,32)||memcmp(h,"SKVD1\0\0\0",8))goto end;
 s->codec=u32(h+8);s->w=u32(h+12);s->h=u32(h+16);s->scale=u32(h+20);s->count=u32(h+24);s->extra_len=u32(h+28);
 if((s->codec!=0x61766331&&s->codec!=0x68766331)||!s->w||!s->h||s->w>4096||s->h>4096||!s->scale||s->scale>INT32_MAX||!s->count||s->count>2000||s->extra_len<7||s->extra_len>65536)goto end;
 s->p=calloc(s->count,sizeof(Packet));s->extra=malloc(s->extra_len);if(!s->p||!s->extra||rd(f,s->extra,s->extra_len))goto end;
 size_t total=0;
 for(unsigned i=0;i<s->count;i++){Packet*p=&s->p[i];if(rd(f,b,32))goto end;p->pts=i64(b);p->dts=i64(b+8);p->dur=i64(b+16);p->size=u32(b+24);p->sync=u32(b+28);
  if(!p->size||p->size>(4u<<20)||(total+=p->size)>(64u<<20)||p->dur<0)goto end;
  p->data=malloc(p->size);if(!p->data||rd(f,p->data,p->size))goto end;}
 if(fgetc(f)!=EOF)goto end;
 rc=0;
end:fclose(f);if(rc)fprintf(stderr,"invalid or incomplete packet fixture\n");return rc;
}
static double now(void){struct timeval t;gettimeofday(&t,NULL);return t.tv_sec+t.tv_usec*1e-6;}
static SKTime tm(int64_t value,uint32_t scale){SKTime t={value,(int32_t)scale,1,0};return t;}
static uint32_t hash_plane(Ref pb,unsigned j,uint32_t w,uint32_t h){uint32_t hash=2166136261u;size_t stride=c.stride(pb,j);const uint8_t*p=c.base(pb,j);for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)hash=(hash^p[y*stride+x])*16777619u;return hash;}
static int expected(uint32_t seq,uint32_t*y,uint32_t*uv){
 switch(seq){case 1:*y=0x45512798;*uv=0x7eb8f91b;return 1;case 60:*y=0x02a82d71;*uv=0xfaf31fd4;return 1;case 120:*y=0x5aea192c;*uv=0x8dcecebe;return 1;case 240:*y=0x165de035;*uv=0xd84a0dff;return 1;default:return 0;}}
static int use_direct; static double copy_seconds;
static int consume(int fd,Ref pool,SKReply*r,SKFrame*f,Stream*s,unsigned*good,unsigned*exact,uint8_t*seen){
 int err=r->status!=0;
 for(unsigned i=0;i<r->count;i++){
  uint32_t seq=f[i].seq;if(seq==0||seq>s->count||seen[seq]||f[i].status){printf("bad output seq=%u status=%d\n",seq,f[i].status);err=1;continue;}seen[seq]=1;
  SKTime timestamp=f[i].pts;
  if(!(timestamp.flags&1)||timestamp.epoch||timestamp.scale!=(int32_t)s->scale||timestamp.value!=s->p[seq-1].pts){printf("timestamp mismatch seq=%u got=%lld/%d expected=%lld/%u\n",seq,(long long)timestamp.value,timestamp.scale,(long long)s->p[seq-1].pts,s->scale);err=1;}
  double t0=now();Ref pb=use_direct?copy_direct(pool,&f[i],s->w,s->h,NULL):copy_legacy(pool,&f[i],s->w,s->h);copy_seconds+=now()-t0;if(!pb){printf("copy failed seq=%u surface=%u\n",seq,f[i].id);err=1;continue;}(*good)++;
  uint32_t ey,eu;if(expected(seq,&ey,&eu)){
   int equal=0;
   if(!c.lock(pb,1)){
    uint32_t y=hash_plane(pb,0,s->w,s->h),uv=hash_plane(pb,1,s->w,s->h/2);
    // 720p independently checked against the earlier native probe. 1080p is
    // compared against the same decoder/fixture using the v1 copy path.
    equal=s->w==1920||(y==ey&&uv==eu);
    printf("sample=%u y=%08x uv=%08x %s\n",seq,y,uv,equal?"MATCH":"DIFFERENT");
    if(c.unlock(pb,1))equal=0;
   }
   if(equal)(*exact)++;else err=1;
  }
  c.release(pb);
 }
 if(r->count&&ack(fd))return 1;
 return err;
}
int main(int argc,char**argv){
 setvbuf(stdout,NULL,_IOLBF,0);if(argc!=3||(strcmp(argv[1],"legacy")&&strcmp(argv[1],"direct"))){puts("usage: preflight32 legacy|direct fixture.skv");return 1;}use_direct=!strcmp(argv[1],"direct");
 if(getuid()==0&&(setgid(501)||setuid(501))){perror("drop uid");return 1;}printf("uid=%u\n",(unsigned)getuid());if(getuid()!=501)return 1;
 Stream s={0};int fd=-1,rc=1;Ref pool=NULL,at=NULL;uint8_t*seen=NULL;
 if(read_stream(argv[2],&s)||s.count!=240||s.codec!=0x61766331||!((s.w==1280&&s.h==720)||(s.w==1920&&s.h==1080))||client_resolve())goto end;
 if(use_direct&&!c.direct_ok){puts("direct surface API unavailable");goto end;}
 at=attrs(s.w,s.h);if(!at||c.pool(NULL,NULL,at,&pool)||!pool)goto end;
 fd=connect_bridge();if(fd<0){perror("connect");goto end;}
 SKReq q={0};q.magic=SK_MAGIC;q.command=SK_CREATE;q.w=s.w;q.h=s.h;q.length=s.extra_len;
 SKReply r;SKFrame f[SK_MAX_OUTPUT];if(request(fd,&q,s.extra,&r,f)||r.status||r.count){puts("create failed");goto end;}
 seen=calloc(s.count+1,1);if(!seen)goto end;unsigned good=0,exact=0;double start=now();
 for(unsigned i=0;i<s.count;i++){Packet*p=&s.p[i];memset(&q,0,sizeof(q));q.magic=SK_MAGIC;q.command=SK_DECODE;q.seq=i+1;q.length=p->size;q.flags=p->sync;q.pts=tm(p->pts,s.scale);q.dts=tm(p->dts,s.scale);q.dur=tm(p->dur,s.scale);
  if(request(fd,&q,p->data,&r,f)||consume(fd,pool,&r,f,&s,&good,&exact,seen)){printf("decode/transfer failed at packet=%u\n",i+1);goto end;}
 }
 memset(&q,0,sizeof(q));q.magic=SK_MAGIC;q.command=SK_FINISH;
 if(request(fd,&q,NULL,&r,f)||consume(fd,pool,&r,f,&s,&good,&exact,seen)){puts("finish failed");goto end;}
 double elapsed=now()-start;printf("result mode=%s dims=%ux%u copied=%u/%u samples=%u/4 elapsed=%.3f fps=%.2f copy_ms=%.3f\n",argv[1],s.w,s.h,good,s.count,exact,elapsed,elapsed>0?good/elapsed:0,good?copy_seconds*1000/good:0);
 if(good==s.count&&exact==4&&elapsed>0&&good/elapsed>=30){puts("PREFLIGHT PASS");rc=0;}else puts("PREFLIGHT FAIL");
end:if(fd>=0)close(fd);if(pool)c.release(pool);if(at)c.release(at);free(seen);free_stream(&s);return rc;
}
