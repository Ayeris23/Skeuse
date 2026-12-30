/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SKWIRE_H
#define SKWIRE_H
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <string.h>
#define SK_MAGIC 0x31444b53u
#define SK_SOCKET "/Library/SkeuSEVideo/run/decoder.sock"
#define SK_MAX_PACKET (4u*1024*1024)
#define SK_MAX_EXTRADATA 65536u
#define SK_MAX_OUTPUT 32
enum {SK_CREATE=1,SK_DECODE=2,SK_FINISH=3,SK_ACK=4};
typedef struct {int64_t value; int32_t scale; uint32_t flags; int64_t epoch;} SKTime;
typedef struct {uint32_t magic,command,seq,length,w,h,flags,reserved; SKTime pts,dts,dur;} SKReq;
typedef struct {uint32_t magic,count; int32_t status; uint32_t reserved;} SKReply;
typedef struct {uint32_t seq,id,w,h,pixel,flags;int32_t status;uint32_t reserved;SKTime pts,dur;} SKFrame;
_Static_assert(sizeof(SKTime)==24,"time ABI");
_Static_assert(sizeof(SKReq)==104,"request ABI");
_Static_assert(sizeof(SKReply)==16,"reply ABI");
_Static_assert(sizeof(SKFrame)==80,"frame ABI");
static inline int sk_read(int fd,void *buffer,size_t n){uint8_t*p=buffer;while(n){ssize_t k=read(fd,p,n);if(k<0&&errno==EINTR)continue;if(k<=0)return -1;p+=k;n-=(size_t)k;}return 0;}
static inline int sk_write(int fd,const void*buffer,size_t n){const uint8_t*p=buffer;while(n){ssize_t k=write(fd,p,n);if(k<0&&errno==EINTR)continue;if(k<=0)return -1;p+=k;n-=(size_t)k;}return 0;}
static inline void sk_addr(struct sockaddr_un*s){memset(s,0,sizeof(*s));s->sun_family=AF_UNIX;memcpy(s->sun_path,SK_SOCKET,sizeof(SK_SOCKET));}
static inline void sk_sockopts(int fd){struct timeval t={10,0};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof(t));setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof(t));
#ifdef SO_NOSIGPIPE
int on=1;setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&on,sizeof(on));
#endif
}
#endif
