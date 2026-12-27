/* GPL-2.0-or-later. Private local protocol, fixed-width fields. */
#ifndef AVE_TRIAL_WIRE_H
#define AVE_TRIAL_WIRE_H
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/time.h>
#include <string.h>
#define TRIAL_ROOT "/Library/SkeuSEAVETrial-v1"
#define TRIAL_SOCKET TRIAL_ROOT "/run/encoder.sock"
#define MAGIC 0x41564531u
#define MAX_AU (8u*1024u*1024u)
#define MAX_CONF 8192u
typedef struct {
    uint32_t magic, w, h, cw, ch, stride, surface, alloc, words[14];
} Hello;
typedef struct {uint32_t magic, index; int64_t pts; int32_t timescale; uint32_t force; int64_t duration; int32_t duration_scale; uint32_t reserved;} Request;
typedef struct {uint32_t magic; int32_t status; uint32_t conf, bytes, key;} Reply;
typedef char hello_size_check[sizeof(Hello)==88?1:-1];
typedef char request_size_check[sizeof(Request)==40?1:-1];
typedef char reply_size_check[sizeof(Reply)==20?1:-1];
static int read_all(int fd,void *buf,size_t n) {
    unsigned char *p=buf;
    while(n){ssize_t r=read(fd,p,n);if(r<0&&errno==EINTR)continue;if(r<=0)return -1;p+=r;n-=(size_t)r;}return 0;
}
static int write_all(int fd,const void *buf,size_t n) {
    const unsigned char *p=buf;
    while(n){ssize_t r=write(fd,p,n);if(r<0&&errno==EINTR)continue;if(r<=0)return -1;p+=r;n-=(size_t)r;}return 0;
}
static void socket_options(int fd,int seconds) {
    struct timeval t={seconds,0};
#ifdef SO_NOSIGPIPE
    int yes=1;setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&yes,sizeof(yes));
#endif
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof(t));
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof(t));
}
static void socket_address(struct sockaddr_un *a) {
    memset(a,0,sizeof(*a));a->sun_family=AF_UNIX;
#ifdef __APPLE__
    a->sun_len=sizeof(*a);
#endif
    memcpy(a->sun_path,TRIAL_SOCKET,sizeof(TRIAL_SOCKET));
}
#endif
