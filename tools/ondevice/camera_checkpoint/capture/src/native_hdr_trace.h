/* Trace-only additions for native HDR investigation (GPL-2.0-or-later).
 * No setters, capture decisions, frame metadata or original return values changed.
 * Bound logging; report primitive CF values, small dictionary contents, and image
 * observations (never load a new image). No pixel data is logged. */
#ifndef SKEUSE_NATIVE_HDR_TRACE_H
#define SKEUSE_NATIVE_HDR_TRACE_H
#ifndef NH_LOG
#define NH_LOG "/Library/SkeuSECameraRecovery-v1/logs/skeuse_nativehdr.log"
#endif
#ifndef NH_ARM
#define NH_ARM "/Library/SkeuSECameraRecovery-v1/flags/skeuse_nativehdr_trace"
#endif
static void nh_log(const char *fmt, ...) {
    if (access(NH_ARM,0)) return;
    char line[768];
    int n = snprintf(line,sizeof(line),"[nativehdr-v1] pid=%d ticks=%llu ",getpid(),(unsigned long long)mach_absolute_time());
    if(n<0 || n>=(int)sizeof(line)-2)return;
    va_list ap;
    va_start(ap,fmt);
    int count=vsnprintf(line+n,sizeof(line)-(size_t)n-1,fmt,ap);
    va_end(ap);
    if(count<0)return;
    size_t end=(size_t)n+(size_t)count;
    if(end>=sizeof(line)-1)end=sizeof(line)-2;
    line[end++]='\n';
    int fd=open(NH_LOG,O_WRONLY|O_CREAT|O_APPEND,0644);
    if(fd>=0){(void)write(fd,line,end);close(fd);}
}
static void nh_cf_value(CFTypeRef v,char *out,size_t len) {
    if(!v){snprintf(out,len,"null");return;}
    CFTypeID t=p_CFGetTypeID(v);
    if(t==p_CFBooleanGetTypeID()) {
        snprintf(out,len,"bool:%s",p_CFBooleanGetValue(v)?"true":"false");
    } else if(t==p_CFNumberGetTypeID()) {
        double num=0;
        if(p_CFNumberGetValue(v,kCFNumberFloat64Type,&num))snprintf(out,len,"num:%.17g",num);
        else snprintf(out,len,"number(unreadable)");
    } else if(t==p_CFStringGetTypeID()) {
        char tmp[180]; cfstr_to_cstr(v,tmp,sizeof(tmp));
        for(char *p=tmp;*p;++p)if(*p=='\n'||*p=='\r'||*p=='\t')*p=' ';
        snprintf(out,len,"str:%s",tmp);
    } else if(t==p_CFDictionaryGetTypeID()) {
        if(p_CFDictionaryGetCount)snprintf(out,len,"dict:%ld",(long)p_CFDictionaryGetCount(v));
        else snprintf(out,len,"dict");
    } else if(p_CFArrayGetTypeID&&p_CFArrayGetCount&&t==p_CFArrayGetTypeID()) {
        snprintf(out,len,"array:%ld",(long)p_CFArrayGetCount(v));
    } else if(p_CFDataGetTypeID&&p_CFDataGetLength&&t==p_CFDataGetTypeID()) {
        snprintf(out,len,"data:%ld",(long)p_CFDataGetLength(v));
    } else snprintf(out,len,"CFType:%lu",(unsigned long)t);
}
static void nh_dictionary(CFTypeRef v,const char *scope,void *obj,const char *key,unsigned depth) {
    if(!v||depth>1||!p_CFDictionaryGetCount||!p_CFDictionaryGetKeysAndValues||
       p_CFGetTypeID(v)!=p_CFDictionaryGetTypeID())return;
    CFIndex n=p_CFDictionaryGetCount(v);
    if(n<1||n>32){nh_log("%s object=%p %s dict-size=%ld contents-not-expanded",scope,obj,key,(long)n);return;}
    const void *keys[32],*vals[32];
    p_CFDictionaryGetKeysAndValues(v,keys,vals);
    for(CFIndex i=0;i<n;i++){
        char k[200],s[200];nh_cf_value(keys[i],k,sizeof(k));nh_cf_value(vals[i],s,sizeof(s));
        nh_log("%s object=%p dict=%s depth=%u key=%s val=%s",scope,obj,key,depth,k,s);
        if(depth==0)nh_dictionary(vals[i],scope,obj,k,1);
    }
}
/* Trace only a native still request or our own frame metadata. No unbounded
 * object descriptions, no raw pixel buffers, no dereference of opaque objects.
 * Array order is retained; dictionary order is immaterial. */
static void nh_dump_tree(CFTypeRef v,const char *kind,const char *path,unsigned depth,unsigned *budget,int hexdata) {
    if(!*budget)return;
    (*budget)--;
    char desc[200];
    nh_cf_value(v,desc,sizeof(desc));
    nh_log("[nativehdr-v2] %s path=%s value=%s",kind,path,desc);
    if(!v)return;
    if(depth>=6){nh_log("[nativehdr-v2] %s path=%s depth-limit",kind,path);return;}
    CFTypeID t=p_CFGetTypeID(v);
    if(t==p_CFDictionaryGetTypeID()&&p_CFDictionaryGetCount&&p_CFDictionaryGetKeysAndValues) {
        CFIndex n=p_CFDictionaryGetCount(v);
        if(n<0||n>32){nh_log("[nativehdr-v2] %s path=%s dictionary-not-expanded count=%ld",kind,path,(long)n);return;}
        const void *keys[32],*vals[32];
        p_CFDictionaryGetKeysAndValues(v,keys,vals);
        for(CFIndex i=0;i<n&&*budget;i++){
            char k[192],child[384];nh_cf_value(keys[i],k,sizeof(k));
            const char *name=(keys[i]&&p_CFGetTypeID(keys[i])==p_CFStringGetTypeID())?k+4:k;
            int used=snprintf(child,sizeof(child),"%s.%s",path,name);
            if(used<0||used>=(int)sizeof(child)){nh_log("[nativehdr-v2] %s path=%s key-path-truncated",kind,path);continue;}
            nh_dump_tree(vals[i],kind,child,depth+1,budget,hexdata);
        }
    } else if(p_CFArrayGetTypeID&&p_CFArrayGetCount&&p_CFArrayGetValueAtIndex&&t==p_CFArrayGetTypeID()) {
        CFIndex n=p_CFArrayGetCount(v);
        if(n<0)return;
        if(n>32)nh_log("[nativehdr-v2] %s path=%s array-limit count=%ld",kind,path,(long)n);
        for(CFIndex i=0;i<n&&i<32&&*budget;i++){
            char child[384];int used=snprintf(child,sizeof(child),"%s[%ld]",path,(long)i);
            if(used<0||used>=(int)sizeof(child)){nh_log("[nativehdr-v2] %s path=%s index-path-truncated",kind,path);break;}
            nh_dump_tree(p_CFArrayGetValueAtIndex(v,i),kind,child,depth+1,budget,hexdata);
        }
    } else if(hexdata&&p_CFDataGetTypeID&&p_CFDataGetLength&&p_CFDataGetBytePtr&&t==p_CFDataGetTypeID()) {
        CFIndex n=p_CFDataGetLength(v);const uint8_t *bytes=p_CFDataGetBytePtr(v);
        if(n>0&&bytes) {
            const char digits[]="0123456789abcdef";char hex[129];
            unsigned count=n>64?64u:(unsigned)n;
            for(unsigned i=0;i<count;i++){hex[2*i]=digits[bytes[i]>>4];hex[2*i+1]=digits[bytes[i]&15u];}
            hex[2*count]=0;
            nh_log("[nativehdr-v2] %s path=%s data-prefix=%s%s",kind,path,hex,n>64?" (truncated)":"");
        }
    }
}
static void nh_property(const char *scope,const char *op,void *obj,CFStringRef name,OSStatus rc,CFTypeRef v) {
    if(access(NH_ARM,0))return;
    char key[192],val[200];cfstr_to_cstr(name,key,sizeof(key));nh_cf_value(v,val,sizeof(val));
    nh_log("%s %s object=%p key=%s rc=%d val=%s",scope,op,obj,key,(int)rc,val);
    /* Read values of capture requests, not returned format dictionaries. */
    if(op[0]=='s' && v)nh_dictionary(v,scope,obj,key,0);
}
static void nh_images(const char *where) {
    if(access(NH_ARM,0)||!nh_image_count||!nh_image_name)return;
    uint32_t n=nh_image_count(), found=0;
    if(n>2048)n=2048;
    for(uint32_t i=0;i<n;i++){
        const char *name=nh_image_name(i);
        if(!name)continue;
        if(strstr(name,"HDR")||strstr(name,"hdr")||strstr(name,"videoprocessor")||strstr(name,"VideoProcessor")){
            nh_log("images at=%s path=%s",where,name);found++;
        }
    }
    nh_log("images at=%s matching=%u (snapshot only)",where,found);
}
#endif
