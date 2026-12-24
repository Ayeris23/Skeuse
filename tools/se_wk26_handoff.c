/* SPDX-License-Identifier: GPL-2.0-or-later
 * Safari scoped X app-handoff compatibility.
 * Uses legacy Objective-C runtime via dlsym to avoid a modern SDK ABI dependency.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <dlfcn.h>
#include <syslog.h>
#include <mach-o/dyld.h>
#include "se_wk26.h"
extern const char *getprogname(void);
typedef void *id;
typedef void *SEL;
typedef void *Class;
typedef void *Method;
typedef void (*IMP)(void);
typedef signed char BOOL_;
static const char off_file[]="/Library/MobileSubstrate/skeuse_wk26_handoff_off";
static const char log_file[]="/private/var/mobile/Library/Logs/skeuse_wk26_compat.log";
static struct {
    Class (*getClass)(const char*);
    Class (*objectClass)(id);
    SEL (*sel)(const char*);
    const char *(*selName)(SEL);
    const char *(*className)(Class);
    const char *(*imageName)(Class);
    int (*classes)(Class*,int);
    Method *(*methods)(Class,unsigned*);
    Method (*inst)(Class,SEL);
    SEL (*methodName)(Method);
    unsigned (*nargs)(Method);
    void (*retType)(Method,char*,size_t);
    void (*argType)(Method,unsigned,char*,size_t);
    IMP (*getImp)(Method);
    IMP (*setImp)(Method,IMP);
    void *msg;
    int (*keyCreate)(pthread_key_t*,void(*)(void*));
    void *(*keyGet)(pthread_key_t);
    int (*keySet)(pthread_key_t,const void*);
    void (*dispatch)(void*,void*,void(*)(void*));
    void *mainQueue;
    int (*bt)(void**,int);
    int (*addrInfo)(const void*,void*);
} R;
static pthread_key_t key;
static unsigned key_ready=0,lines=0;

static void report(const char *phase,const char *detail){
    int old=errno;
    char line[512];int n=snprintf(line,sizeof line,"MobileSafari WK26Compat-Handoff pid=%d %s %.380s\n",(int)getpid(),phase,detail);
    if(n>0 && n<(int)sizeof line && __sync_fetch_and_add(&lines,1)<2000){
        int fd=open(log_file,O_WRONLY|O_APPEND|O_CREAT,0600);
        if(fd>=0){(void)write(fd,line,(size_t)n);close(fd);}else syslog(LOG_NOTICE,"%s",line);
    }
    errno=old;
}
static int enter(void){
    if(!key_ready || R.keyGet(key))return 0;
    return R.keySet(key,(void*)1)==0;
}
static void leave(void){R.keySet(key,NULL);}
#define SELN(s) R.sel(s)
static int responds(id o,const char *s){
    if(!o)return 0;
    return ((BOOL_(*)(id,SEL,SEL))R.msg)(o,SELN("respondsToSelector:"),SELN(s));
}
static id get(id o,const char *s){
    if(!responds(o,s))return NULL;
    return ((id(*)(id,SEL))R.msg)(o,SELN(s));
}
static const char *str(id o){
    if(!responds(o,"UTF8String"))return NULL;
    return ((const char*(*)(id,SEL))R.msg)(o,SELN("UTF8String"));
}
/* Match ObjC argument and return types using runtime API, not guessed offsets.
   b accepts legacy BOOL encodings c/B; i accepts signed 32-bit NSInteger. */
static int type_ok(char wanted,const char *s){
    while(*s && strchr("rnNoORV",*s))s++;
    if(wanted=='b')return *s=='c'||*s=='B';
    if(wanted=='i')return *s=='i'||*s=='l';
    return *s==wanted;
}
static int signature(Method m,const char *s){
    if(!m || R.nargs(m)!=strlen(s)-1)return 0;
    char a[32]={0};R.retType(m,a,sizeof a);
    if(!type_ok(s[0],a))return 0;
    for(unsigned i=0;s[i+1];i++){
        memset(a,0,sizeof a);R.argType(m,i,a,sizeof a);if(!type_ok(s[i+1],a))return 0;
    }
    return 1;
}
static int hook(Class c,const char *name,const char *types,IMP fn,IMP *old){
    if(!c)return 0;
    Method m=R.inst(c,SELN(name));
    if(!signature(m,types) || R.getImp(m)==fn)return 0;
    unsigned count=0;Method *own=R.methods(c,&count);int declared=0;
    for(unsigned i=0;own && i<count;i++)if(own[i]==m){declared=1;break;}
    free(own);if(!declared)return 0;
    *old=R.getImp(m);if(!*old)return 0;
    IMP prior=R.setImp(m,fn);if(prior!=*old){R.setImp(m,prior);*old=NULL;return 0;}
    char detail[140];snprintf(detail,sizeof detail,"%.60s %.70s",R.className(c),name);report("hook",detail);return 1;
}

static int navigation_type(id action){
    if(!responds(action,"objectForKey:"))return -1;
    id key=((id(*)(id,SEL,const char*))R.msg)(R.getClass("NSString"),SELN("stringWithUTF8String:"),"WebActionNavigationTypeKey");
    id n=((id(*)(id,SEL,id))R.msg)(action,SELN("objectForKey:"),key);
    if(!n || !signature(R.inst(R.objectClass(n),SELN("intValue")),"i@:"))return -1;
    return ((int(*)(id,SEL))R.msg)(n,SELN("intValue"));
}
/* Only the observed handoff: main frame, already committed HTTPS X page,
   navigation type Other, and exactly x-safari-https://redirect.x.com.
   Do not rewrite or open this request, or globally permit this scheme. */
static void (*old_decide)(id,SEL,id,id,id,id,id);
static int same(const char *a,const char *b){return a && b && !strcmp(a,b);}
static int handoff_match(const char *scheme,const char *host,int nav,int main,
                         int current_x,int committed_x,int listener_ok,int new_window){
    return same(scheme,"x-safari-https") && same(host,"redirect.x.com") &&
           nav==5 && main && current_x && committed_x && listener_ok && !new_window;
}
static int x_https(id u){
    return same(str(get(u,"scheme")),"https") &&
           (same(str(get(u,"host")),"x.com") || same(str(get(u,"host")),"www.x.com"));
}
static void decide(id self,SEL cmd,id action,id req,id frame,id newname,id listener){
    int e=errno,apply=0;
    if(enter()){
        id u=get(req,"URL");
        const char *scheme=str(get(u,"scheme")), *host=str(get(u,"host"));
        if(same(scheme,"x-safari-https") && same(host,"redirect.x.com")){
            id web=get(frame,"webView"),main=get(web,"mainFrame");
            int main_ok=main && frame==main;
            int current=x_https(get(self,"URL"));
            int committed=x_https(get(get(get(main,"dataSource"),"request"),"URL"));
            int nav=navigation_type(action);
            int named=newname && !same(str(newname),"");
            int listener_ok=listener && responds(listener,"ignore") &&
                signature(R.inst(R.objectClass(listener),SELN("ignore")),"v@:") &&
                signature(R.inst(R.objectClass(self),SELN("_ignorePolicyListener:")),"v@:@");
            apply=handoff_match(scheme,host,nav,main_ok,current,committed,listener_ok,named);
            char detail[210];snprintf(detail,sizeof detail,
                "nav=%d main=%d current_x=%d committed_x=%d listener=%d new_window=%d match=%d",
                nav,main_ok,current,committed,listener_ok,named,apply);
            report("handoff-check",detail);
            if(apply)report("handoff-cancel","using stock _ignorePolicyListener:; no URL rewritten or loaded");
        }
        leave();
    }
    errno=e;
    if(apply){
        ((void(*)(id,SEL,id))R.msg)(self,SELN("_ignorePolicyListener:"),listener);
        return;
    }
    old_decide(self,cmd,action,req,frame,newname,listener);
}
static void install(void *unused){
    (void)unused;
    if(R.keyCreate(&key,NULL)){report("refused","thread guard unavailable");return;}key_ready=1;
    Class tab=R.getClass("TabDocument");
    if(tab && signature(R.inst(tab,SELN("_ignorePolicyListener:")),"v@:@") &&
       hook(tab,"_decidePolicyForAction:request:frame:newFrameName:decisionListener:","v@:@@@@@",(IMP)decide,(IMP*)&old_decide))
        report("ready","scoped stock-policy X handoff cancellation enabled");
    else report("refused","unexpected Safari policy method ABI");
}
/* The MobileSafari UUID is from the exact 10B350 SE executable examined
   during the trial. Never match a different build using this private API. */
static int safari_image_ok(void){
    static const unsigned char expected[]={0x67,0x08,0x63,0x11,0x34,0x16,0x3f,0x17,0x94,0x2f,0xae,0x75,0x54,0xef,0x9c,0x3f};
    const uint32_t *h=(const uint32_t*)_dyld_get_image_header(0);
    if(!h || h[0]!=0xfeedfaceu || h[1]!=12 || h[4]>256 || h[5]>0x4000)return 0;
    const unsigned char *p=(const unsigned char*)h+28,*end=p+h[5];
    for(unsigned i=0;i<h[4];i++){
        if((size_t)(end-p)<8)return 0;
        const uint32_t *c=(const uint32_t*)p;unsigned n=c[1];
        if(n<8 || (n&3) || n>(size_t)(end-p))return 0;
        if(c[0]==0x1b && n==24)return !memcmp(p+8,expected,16);
        p+=n;
    }
    return 0;
}
void se_wk26_handoff_start(void){
    static int started;
    if(started)return;
    started=1;
    const char *p=getprogname();if(!p || strcmp(p,"MobileSafari"))return;
    if(access(off_file,F_OK)==0){report("disabled","manual handoff switch");return;}
    if(!safari_image_ok()){report("refused","MobileSafari image UUID does not match");return;}
#define LOAD(field,name) R.field=(__typeof__(R.field))dlsym(RTLD_DEFAULT,name);if(!R.field){report("refused","missing " name);return;}
    LOAD(getClass,"objc_getClass");LOAD(objectClass,"object_getClass");LOAD(sel,"sel_registerName");LOAD(selName,"sel_getName");
    LOAD(className,"class_getName");LOAD(imageName,"class_getImageName");LOAD(classes,"objc_getClassList");LOAD(methods,"class_copyMethodList");
    LOAD(inst,"class_getInstanceMethod");LOAD(methodName,"method_getName");LOAD(nargs,"method_getNumberOfArguments");
    LOAD(retType,"method_getReturnType");LOAD(argType,"method_getArgumentType");LOAD(getImp,"method_getImplementation");LOAD(setImp,"method_setImplementation");
    LOAD(msg,"objc_msgSend");LOAD(keyCreate,"pthread_key_create");LOAD(keyGet,"pthread_getspecific");LOAD(keySet,"pthread_setspecific");
    LOAD(dispatch,"dispatch_async_f");LOAD(mainQueue,"_dispatch_main_q");
#undef LOAD
    report("start","integrated handoff policy on main queue");
    R.dispatch(R.mainQueue,NULL,install);
}
