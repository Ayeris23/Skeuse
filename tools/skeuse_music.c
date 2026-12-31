/*
 * Skeuse - iOS 6.1.4 on iPhone SE (1st gen, A9).
 * Copyright (C) 2026  KiwiOnGit
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/* CoverFlow V18 compatibility, assisted by ChatGPT. Native-first recovery. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <dlfcn.h>
#include <pthread.h>
#include <dispatch/dispatch.h>
extern const char *getprogname(void);


typedef struct { float x,y,w,h; } Rect;
typedef void (*ImageIMP)(void *, void *, void *, unsigned, unsigned, Rect);
typedef unsigned long (*TypeID)(const void *);
typedef unsigned long (*GetTypeID)(void);
typedef size_t (*SizeGetter)(const void *);
static ImageIMP original_image, original_view;
static TypeID cf_type;
static unsigned long cg_type;
static SizeGetter cg_width,cg_height,cg_stride,cg_bits;
static void (*orig_data_provider)(void *,void *,unsigned,void *,void *);
static const char *(*class_name_for_object)(void *);
static void *(*obj_class)(void *);
static void *(*selector_named)(const char *);
static void *(*instance_method)(void *,void *);
static const char *(*method_encoding)(void *);
static void *(*method_implementation)(void *);
static size_t data_length(void *data) {
    if (!data || !obj_class || !selector_named || !instance_method ||
        !method_encoding || !method_implementation) return 0;
    const char *name=class_name_for_object ? class_name_for_object(data) : NULL;
    if (!name || !strstr(name,"Data")) return 0;
    void *sel=selector_named("length");
    void *m=instance_method(obj_class(data),sel);
    const char *enc=m ? method_encoding(m) : NULL;
    if (!enc || (strcmp(enc,"I8@0:4") && strcmp(enc,"L8@0:4"))) return 0;
    size_t (*length)(void *,void *)=method_implementation(m);
    return length ? length(data,sel) : 0;
}

/* JPEG header validation. SOF length includes its two length bytes. */
typedef struct {
    unsigned marker, width, height, depth, components, sampling[3];
} JPEGInfo;
static unsigned short be16(const unsigned char *p) {
    return (unsigned short)(((unsigned)p[0]<<8)|p[1]);
}
static int jpeg_info(const unsigned char *p,size_t n,JPEGInfo *j) {
    memset(j,0,sizeof(*j));
    if (!p || n<2 || p[0]!=0xff || p[1]!=0xd8) return 0;
    size_t at=2;
    while (at<n) {
        if (p[at++]!=0xff) break;
        while (at<n && p[at]==0xff) ++at;
        if (at>=n) break;
        unsigned marker=p[at++];
        if (marker==0xda || marker==0xd9) break;
        if (marker==0xd8 || marker==0x01 || (marker>=0xd0 && marker<=0xd7)) continue;
        if (n-at<2) break;
        size_t len=be16(p+at);
        if (len<2 || len>n-at) break;
        if (marker>=0xc0 && marker<=0xcf && marker!=0xc4 && marker!=0xc8 && marker!=0xcc && len>=8) {
            unsigned comps=p[at+7];
            if (len!=8u+3u*comps) return 0;
            j->marker=marker; j->width=be16(p+at+5); j->height=be16(p+at+3);
            j->components=comps; j->depth=p[at+2];
            for (unsigned i=0;i<comps && i<3;++i) j->sampling[i]=p[at+9+3*i];
            return j->width && j->height;
        }
        at+=len;
    }
    return 0;
}
static int baseline_444(const JPEGInfo *j) {
    return j->marker==0xc0 && j->depth==8 && j->components==3 &&
        j->sampling[0]==0x11 && j->sampling[1]==0x11 && j->sampling[2]==0x11;
}
static const unsigned char *(*cf_data_bytes)(const void *);
static unsigned long (*cf_data_type)(void);
static long (*cf_data_length)(const void *);
static void *(*image_source)(const void *,const void *);
static size_t (*image_source_count)(const void *);
static void *(*image_source_image)(const void *,size_t,const void *);
static void (*release_cf)(const void *);
static void *(*make_dictionary)(const void *,const void **,const void **,long,const void *,const void *);
static void *(*make_string)(const void *,const char *,unsigned);
static const void *dict_keys,*dict_values;
static int get_jpeg(void *data,JPEGInfo *j,size_t *length) {
    if (!data || !class_name_for_object || !cf_type || !cf_data_type ||
        !cf_data_bytes || !cf_data_length) return 0;
    const char *name=class_name_for_object(data);
    if (!name || !strstr(name,"Data") || cf_type(data)!=cf_data_type()) return 0;
    long len=cf_data_length(data);
    if (len<=0 || len>16*1024*1024) return 0;
    *length=(size_t)len;
    return jpeg_info(cf_data_bytes(data),*length,j);
}
struct BlockInfo {
    void *isa;
    int flags;
    int reserved;
    void *invoke;
    const uintptr_t *descriptor;
};
static const char *block_signature(const struct BlockInfo *b) {
    if (!b) return NULL;
    const char *sig=NULL;
    if (b->descriptor && ((unsigned)b->flags & (1u<<30))) {
        const uintptr_t *p=b->descriptor+2;
        if ((unsigned)b->flags & (1u<<25)) p+=2;
        sig=(const char *)*p;
    }
    return sig;
}
/* Preserve the native callback ABI. */
typedef struct CGPoint { float x,y; } CGPoint;
typedef struct CGSize { float width,height; } CGSize;
typedef struct CGRect { CGPoint origin; CGSize size; } CGRect;
typedef void (^DataCompletion)(id,CGRect);
extern void *_Block_copy(const void *);
extern void _Block_release(const void *);

/* Associate a single native cover request's original encoded data with its
 * exact MPPixelBufferBackedImage. Never match by index, order, or timing.
 * A copied ML3 callback owns its request holder even across queues. */
typedef void *(*CoverArtworkIMP)(void *,void *,CGSize);
static CoverArtworkIMP original_cover;
static pthread_key_t request_key,view_key;
static void *(*tls_get)(pthread_key_t);
static int (*tls_set)(pthread_key_t,const void *);
static void *(*retain_cf)(const void *);
static unsigned char (*equal_cf)(const void *,const void *);
static void *(*dict_mutable)(const void *,long,const void *,const void *);
static const void *(*dict_get)(const void *,const void *);
static void (*dict_set)(void *,const void *,const void *);
static void (*assoc_set)(void *,const void *,void *,uintptr_t);
static void *(*assoc_get)(void *,const void *);
static void *(*source_properties)(const void *,size_t,const void *);
static unsigned char (*number_get)(const void *,long,void *);
static unsigned long (*number_type)(void);
static const void *orientation_key;
static void *key_data,*key_cache,*key_bad;
static const void *bool_true;
static char association_key;
static pthread_mutex_t holder_lock=PTHREAD_MUTEX_INITIALIZER;
static int (*on_main_thread)(void);
static const void *cache_now_key,*cache_immediate_key;
static void *decode_options;
static volatile unsigned failure_seen;
#define READ(x) __sync_fetch_and_add(&(x),0u)
#define CACHE_SLOTS 32
#define CACHE_BUDGET (32u*1024u*1024u)
typedef struct { void *key,*data,*image; size_t bytes; unsigned touched; } CacheEntry;
static CacheEntry entries[CACHE_SLOTS];
static size_t cache_bytes;
static unsigned cache_clock;

static int handoff_ready;
static void *view_layer_sel;
static void *(*view_layer_imp)(void *,void *);
typedef struct { void *holder,*layer,*image; unsigned index,type; Rect rect; } ViewScope;
static void lock_holder(void) { (void)pthread_mutex_lock(&holder_lock); }
static void unlock_holder(void) { (void)pthread_mutex_unlock(&holder_lock); }
static int zero_rect(Rect r) { return r.x==0 && r.y==0 && r.w==0 && r.h==0; }
static int full_rect(Rect r,size_t w,size_t h) { return r.x==0 && r.y==0 && r.w==(float)w && r.h==(float)h; }
static int supported_rect(Rect r,size_t w,size_t h) { return zero_rect(r)||full_rect(r,w,h); }
static int is_wrapper(void *image) {
    const char *name=image&&class_name_for_object?class_name_for_object(image):NULL;
    return name && !strcmp(name,"MPPixelBufferBackedImage");
}
static void capture_original(void *holder,void *cache,void *data,CGRect crop,unsigned serial) {
    if (!holder) return;
    JPEGInfo info; size_t len=0;
    const char *name=cache&&class_name_for_object?class_name_for_object(cache):NULL;
    int good=name && strstr(name,"String") && get_jpeg(data,&info,&len) && baseline_444(&info) &&
        info.width<=2048 && info.height<=2048 &&
        crop.origin.x==0 && crop.origin.y==0 && crop.size.width==0 && crop.size.height==0;
    lock_holder();
    const void *old_key=dict_get(holder,key_cache), *old_data=dict_get(holder,key_data);
    if (!good || (old_key && !equal_cf(old_key,cache)) ||
        (old_data && !equal_cf(old_data,data))) {
        dict_set(holder,key_bad,bool_true);
    } else if (!dict_get(holder,key_bad)) {
        dict_set(holder,key_cache,cache);
        dict_set(holder,key_data,data);
    }
    unlock_holder();
    (void)serial;
}
/* Own snapshots of the source and its exact ML3 cache key. Content equality
 * prevents a recycled iTunes cache ID from displaying old artwork. */
static int snapshot_source(void *holder,void **key,void **data) {
    *key=NULL; *data=NULL;
    if (!holder) return 0;
    lock_holder();
    if (!dict_get(holder,key_bad)) {
        const void *d=dict_get(holder,key_data),*k=dict_get(holder,key_cache);
        if (d && k) { *key=retain_cf(k); *data=retain_cf(d); }
    }
    unlock_holder();
    return *key && *data;
}
static int same_source(const void *a,const void *b) {
    return a==b || (a && b && cf_data_length(a)==cf_data_length(b) && equal_cf(a,b));
}
static void erase_entry_locked(CacheEntry *e) {
    if (!e->image) return;
    cache_bytes-=e->bytes;
    release_cf(e->image); release_cf(e->data); release_cf(e->key);
    memset(e,0,sizeof(*e));
}
static CacheEntry *find_entry_locked(void *key,void *data) {
    for (unsigned i=0;i<CACHE_SLOTS;++i) {
        CacheEntry *e=&entries[i];
        if (e->image && equal_cf(e->key,key) && same_source(e->data,data)) return e;
    }
    return NULL;
}
static void *lookup_image(void *key,void *data) {
    lock_holder();
    CacheEntry *e=find_entry_locked(key,data);
    void *result=NULL;
    if (e) { e->touched=++cache_clock; result=retain_cf(e->image); }
    unlock_holder();
    return result;
}
static void insert_image(void *key,void *data,void *image,size_t bytes) {
    if (!bytes || bytes>CACHE_BUDGET) return;
    lock_holder();
    CacheEntry *existing=find_entry_locked(key,data);
    if (existing) { existing->touched=++cache_clock; unlock_holder(); return; }
    /* Replace an obsolete key with the newly observed source. Each caller
     * still owns its own exact source and result, even on concurrent change. */
    for (unsigned i=0;i<CACHE_SLOTS;++i)
        if (entries[i].image && equal_cf(entries[i].key,key)) erase_entry_locked(&entries[i]);
    for (;;) {
        CacheEntry *empty=NULL,*oldest=NULL;
        for (unsigned i=0;i<CACHE_SLOTS;++i) {
            CacheEntry *e=&entries[i];
            if (!e->image) { if (!empty) empty=e; }
            else if (!oldest || e->touched<oldest->touched) oldest=e;
        }
        if (empty && cache_bytes<=CACHE_BUDGET-bytes) {
            *empty=(CacheEntry){retain_cf(key),retain_cf(data),retain_cf(image),bytes,++cache_clock};
            cache_bytes+=bytes;
            break;
        }
        if (!oldest) break;
        erase_entry_locked(oldest);
    }
    unlock_holder();
}
static int holder_still_matches(void *holder,void *key,void *data) {
    lock_holder();
    const void *k=dict_get(holder,key_cache),*d=dict_get(holder,key_data);
    int ok=!dict_get(holder,key_bad) && k && d && equal_cf(key,k) && same_source(data,d);
    unlock_holder();
    return ok;
}
static void associate_request(void *wrapper,void *holder,unsigned n) {
    if (!is_wrapper(wrapper) || !holder) return;
    lock_holder();
    void *previous=assoc_get(wrapper,&association_key);
    int bad=dict_get(holder,key_bad)!=NULL;
    if (previous && previous!=holder) {
        const void *a=dict_get(previous,key_data),*b=dict_get(holder,key_data);
        const void *ka=dict_get(previous,key_cache),*kb=dict_get(holder,key_cache);
        if (!bad && !dict_get(previous,key_bad) && a && b && ka && kb && equal_cf(ka,kb) && equal_cf(a,b)) {
            /* Native cache reused the exact same wrapper and source. Keep its decoded image. */
            unlock_holder(); return;
        }
        /* Ambiguous reuse: fail closed instead of tagging the wrong album. */
        dict_set(previous,key_bad,bool_true);
        dict_set(holder,key_bad,bool_true);
        bad=1;
    }
    if (!bad || previous) assoc_set(wrapper,&association_key,bad?NULL:holder,0x301u);
    unlock_holder();
    (void)n;
}
static void init_handoff(void) {
    int (*tls_create)(pthread_key_t *,void (*)(void *))=dlsym(RTLD_DEFAULT,"pthread_key_create");
    tls_get=dlsym(RTLD_DEFAULT,"pthread_getspecific");
    tls_set=dlsym(RTLD_DEFAULT,"pthread_setspecific");
    retain_cf=dlsym(RTLD_DEFAULT,"CFRetain");
    equal_cf=dlsym(RTLD_DEFAULT,"CFEqual");
    dict_mutable=dlsym(RTLD_DEFAULT,"CFDictionaryCreateMutable");
    dict_get=dlsym(RTLD_DEFAULT,"CFDictionaryGetValue");
    dict_set=dlsym(RTLD_DEFAULT,"CFDictionarySetValue");
    assoc_set=dlsym(RTLD_DEFAULT,"objc_setAssociatedObject");
    assoc_get=dlsym(RTLD_DEFAULT,"objc_getAssociatedObject");
    on_main_thread=dlsym(RTLD_DEFAULT,"pthread_main_np");
    number_get=dlsym(RTLD_DEFAULT,"CFNumberGetValue");
    number_type=dlsym(RTLD_DEFAULT,"CFNumberGetTypeID");
    const void **b=dlsym(RTLD_DEFAULT,"kCFBooleanTrue"); if (b) bool_true=*b;
    void *imageio=dlopen("/System/Library/Frameworks/ImageIO.framework/ImageIO",RTLD_LAZY|RTLD_LOCAL);
    if (imageio) {
        source_properties=dlsym(imageio,"CGImageSourceCopyPropertiesAtIndex");
        const void **p=dlsym(imageio,"kCGImagePropertyOrientation"); if(p) orientation_key=*p;
        p=dlsym(imageio,"kCGImageSourceShouldCache"); if(p) cache_now_key=*p;
        p=dlsym(imageio,"kCGImageSourceShouldCacheImmediately"); if(p) cache_immediate_key=*p;
    }
    if (!class_name_for_object || !tls_create || !tls_get || !tls_set || !retain_cf || !release_cf || !equal_cf || !dict_mutable ||
        !dict_get || !dict_set || !make_string || !assoc_set || !assoc_get || !dict_keys || !dict_values ||
        !image_source || !image_source_count || !image_source_image || !source_properties || !orientation_key ||
        !number_get || !number_type || !bool_true || !cg_width || !cg_height || !cg_bits || !cg_type || !cf_type ||
        !cf_data_type || !cf_data_bytes || !cf_data_length || !selector_named || !instance_method ||
        !method_encoding || !method_implementation || tls_create(&request_key,NULL)!=0 || tls_create(&view_key,NULL)!=0) {
        return;
    }
    key_data=make_string(NULL,"data",0x08000100u);
    key_cache=make_string(NULL,"cache",0x08000100u);
    key_bad=make_string(NULL,"bad",0x08000100u);
    if (make_dictionary && cache_now_key && bool_true) {
        const void *keys[]={cache_now_key,cache_immediate_key};
        const void *vals[]={bool_true,bool_true};
        decode_options=make_dictionary(NULL,keys,vals,cache_immediate_key?2:1,dict_keys,dict_values);
    }
    void *(*get_cls)(const char *)=dlsym(RTLD_DEFAULT,"objc_getClass");
    void *cls=get_cls?get_cls("IUMusicCoverFlowView"):NULL;
    view_layer_sel=selector_named("coverFlowLayer");
    void *m=cls?instance_method(cls,view_layer_sel):NULL;
    const char *enc=m?method_encoding(m):NULL;
    if (enc && !strcmp(enc,"@8@0:4")) view_layer_imp=method_implementation(m);
    handoff_ready=key_data && key_cache && key_bad && view_layer_imp;

}
/* This is the same ImageIO route verified in v9. The shared cache keeps
 * original bytes + CGImage, bounded by 32 entries and estimated 32 MiB.
 * We request eager native caching when the local OS supports the option.
 * No recompression, color-space conversion or scaling is introduced. */
static void *decode_original(void *data,const JPEGInfo *j) {
    void *src=image_source(data,NULL),*props=NULL,*image=NULL;
    if (src && image_source_count(src)==1) {
        props=source_properties(src,0,NULL);
        if (props) {
            const void *o=dict_get(props,orientation_key);
            int32_t val=1;
            if (!o || (cf_type(o)==number_type() && number_get(o,3,&val) && val==1)) {
                image=image_source_image(src,0,decode_options);
                if (image && (cf_type(image)!=cg_type || cg_width(image)!=j->width || cg_height(image)!=j->height ||
                    (cg_bits(image)!=32 && cg_bits(image)!=24))) { release_cf(image); image=NULL; }
                if (!image && decode_options) image=image_source_image(src,0,NULL);
            }
        }
    }
    if (props) release_cf(props);
    if (src) release_cf(src);
    if (image && (cf_type(image)!=cg_type || cg_width(image)!=j->width || cg_height(image)!=j->height ||
        (cg_bits(image)!=32 && cg_bits(image)!=24))) { release_cf(image); image=NULL; }
    return image;
}
static void *recover_cgimage(void *holder,Rect view_rect,Rect layer_rect,int prewarm) {
    void *key=NULL,*data=NULL;
    if (!snapshot_source(holder,&key,&data)) return NULL;
    JPEGInfo j; size_t len=0;
    if (!get_jpeg(data,&j,&len) || !baseline_444(&j) || j.width>2048 || j.height>2048 ||
        (!prewarm && (!supported_rect(view_rect,j.width,j.height)||!supported_rect(layer_rect,j.width,j.height)))) {
        release_cf(data); release_cf(key); return NULL;
    }
    void *image=lookup_image(key,data);
    if (image) {
        (void)prewarm;
    } else {
        image=decode_original(data,&j);
        if (image) {
            size_t stride=cg_stride?cg_stride(image):0;
            if (!stride) stride=(size_t)j.width*4u;
            if (stride<=16384u) insert_image(key,data,image,len+stride*j.height);
        }
    }
    /* If the native wrapper's source became ambiguous while decoding, discard
     * the result for this request; the content-verified shared entry is safe. */
    if (image && !holder_still_matches(holder,key,data)) { release_cf(image); image=NULL; }
    release_cf(data); release_cf(key);
    return image;
}
static void *traced_cover_art(void *self,void *cmd,CGSize size) {
    if (!handoff_ready) return original_cover(self,cmd,size);
    void *holder=dict_mutable(NULL,0,dict_keys,dict_values);
    if (!holder) return original_cover(self,cmd,size);
    void *previous=tls_get(request_key);
    if (tls_set(request_key,holder)!=0) { release_cf(holder); return original_cover(self,cmd,size); }
    void *result=original_cover(self,cmd,size);
    (void)tls_set(request_key,previous);
    associate_request(result,holder,0);
    /* Only enable anticipation after this Music process actually observes
     * a failing tagged native handoff. On a fixed/native pipeline it never
     * predecodes. Worker execution is mandatory to avoid blocking the UI. */
    if (READ(failure_seen) && is_wrapper(result) && on_main_thread && !on_main_thread()) {
        Rect zero={0,0,0,0};
        void *warm=recover_cgimage(holder,zero,zero,1);
        if (warm) { release_cf(warm); }
    }
    release_cf(holder);
    return result;
}
static void traced_view(void *self,void *cmd,void *image,unsigned index,unsigned type,Rect rect) {
    if (!handoff_ready) { original_view(self,cmd,image,index,type,rect); return; }
    void *holder=NULL;
    if (is_wrapper(image)) {
        lock_holder();
        void *v=assoc_get(image,&association_key);
        if (v && !dict_get(v,key_bad)) holder=retain_cf(v);
        unlock_holder();
    }
    if (!holder) { original_view(self,cmd,image,index,type,rect); return; }
    ViewScope scope={holder,view_layer_imp(self,view_layer_sel),image,index,type,rect};
    void *previous=tls_get(view_key);
    int scoped=tls_set(view_key,&scope)==0;
    original_view(self,cmd,image,index,type,rect);
    if (scoped) (void)tls_set(view_key,previous);
    release_cf(holder);
}

static void traced_data_provider(void *self,void *cmd,unsigned fmt,void *cache,void *completion) {
    unsigned n=0;
    const char *sig=block_signature(completion);
    const char *expected="v24@?0@4{CGRect={CGPoint=ff}{CGSize=ff}}8";
    void *holder=handoff_ready?tls_get(request_key):NULL;
    if (holder && fmt==0x1000feedu && sig && !strcmp(sig,expected)) {
        DataCompletion downstream=(DataCompletion)completion;
        id holder_id=(id)holder, cache_id=(id)cache;
        DataCompletion capture=^(id data,CGRect rect) {
            capture_original(holder_id,cache_id,data,rect,n);
            downstream(data,rect);
        };
        const char *cs=block_signature((const struct BlockInfo *)capture);
        if (cs && !strcmp(cs,expected)) {
            void *copied=_Block_copy(capture);
            if (copied) {
                orig_data_provider(self,cmd,fmt,cache,copied);
                _Block_release(copied); return;
            }
        }

    }
    orig_data_provider(self,cmd,fmt,cache,completion);
}
static int ph_read_code(uintptr_t address,void *bytes,size_t len) {
    if (sizeof(void *)!=4 || !address || !bytes || !len) return 0;
    unsigned *task=dlsym(RTLD_DEFAULT,"mach_task_self_");
    int (*vm_read)(unsigned,uintptr_t,uintptr_t,uintptr_t,uintptr_t *)=
        dlsym(RTLD_DEFAULT,"vm_read_overwrite");
    if (!task || !*task || !vm_read) return 0;
    uintptr_t got=0;
    return vm_read(*task,address,len,(uintptr_t)bytes,&got)==0 && got==len;
}
typedef struct {
    uint32_t field0,field1,field2,field3;
    int32_t field4,field5;
    signed char flag;
} PHFormatSpec;
typedef char ph_spec_size_check[sizeof(PHFormatSpec)==28?1:-1];
static void *uiimage_class;
static void *(*class_super)(void *);
static void *ph_cg_sel;
static void *(*orig_ph_wrap_cg_class_scale)(void *,void *,void *,float,int);
static void *(*orig_ph_album)(void *,void *,void *,const void *);
static void *(*orig_ph_album_alt)(void *,void *,void *,int,int,int,signed char);
static int ph_is_image_object(void *image) {
    if (!image || !obj_class || !class_super || !uiimage_class) return 0;
    for(void *cls=obj_class(image);cls;cls=class_super(cls)) if(cls==uiimage_class)return 1;
    return 0;
}

static void *ph_replacement_cg(void *image) {
    if (!ph_is_image_object(image)||!ph_cg_sel||!instance_method||
        !method_encoding||!method_implementation||!cf_type||!cg_type||!cg_width||!cg_height) return NULL;
    void *m=instance_method(obj_class(image),ph_cg_sel);
    const char *enc=m?method_encoding(m):NULL;
    if(!enc||(strcmp(enc,"^{CGImage=}8@0:4")&&strcmp(enc,"^{CGImage}8@0:4"))) return NULL;
    void *(*get_cg)(void *,void *)=method_implementation(m);
    void *cg=get_cg?get_cg(image,ph_cg_sel):NULL;
    return cg && cf_type(cg)==cg_type && cg_width(cg)==512 && cg_height(cg)==512 ? cg:NULL;
}
static int ph_valid_replacement(void *image) {return ph_replacement_cg(image)!=NULL;}
static int ph_valid_packed(void *image) {
    void *cg=ph_replacement_cg(image);
    return cg&&cg_bits&&cg_stride&&cg_bits(cg)==16&&cg_stride(cg)==1024;
}
static int ph_l555_format(const PHFormatSpec *f) {
    return f&&f->field0==3101&&f->field1==512&&f->field2==512&&
        f->field3==1024&&f->field4==1&&(uint32_t)f->field5==0x4c353535u;
}
static unsigned ph_spread9(unsigned x) {
    x&=511u;
    x=(x|(x<<8))&0x00ff00ffu;
    x=(x|(x<<4))&0x0f0f0f0fu;
    x=(x|(x<<2))&0x33333333u;
    x=(x|(x<<1))&0x55555555u;
    return x;
}
static size_t ph_layout_index(unsigned mode,unsigned x,unsigned y) {
    if(!mode)return (size_t)y*512+x;
    if(mode==17)return ph_spread9(x)|(ph_spread9(y)<<1);
    unsigned shift=mode<=8?mode:mode<=16?mode-8:mode-17;
    unsigned tile=1u<<shift,mask=tile-1;
    unsigned outerx=x>>shift,outery=y>>shift;
    unsigned localx=x&mask,localy=y&mask;
    size_t outer=mode>=18?(ph_spread9(outerx)|(ph_spread9(outery)<<1)):
        (size_t)outery*(512u>>shift)+outerx;
    unsigned local=mode>=9&&mode<=16?(ph_spread9(localx)|(ph_spread9(localy)<<1)):
        localy*tile+localx;
    return outer*tile*tile+local;
}
static unsigned ph_mask_at(const unsigned char *src,unsigned mode,unsigned x,unsigned y) {
    return (src[2*ph_layout_index(mode,x,y)+1]>>7)&1u;
}
static unsigned ph_mask_mismatches(const unsigned char *src,unsigned mode,unsigned high) {
    unsigned border=0;
    for(unsigned x=0;x<512;++x) border+=ph_mask_at(src,mode,x,0)+ph_mask_at(src,mode,x,511);
    for(unsigned y=1;y<511;++y) border+=ph_mask_at(src,mode,0,y)+ph_mask_at(src,mode,511,y);
    return (unsigned)((int)260100-(int)high+2*(int)border);
}
static unsigned ph_layout_detect(const unsigned char *src) {
    unsigned high=0;
    for(unsigned i=0;i<262144;++i) high+=(src[2*i+1]>>7)&1u;
    unsigned linear=ph_mask_mismatches(src,0,high),best=linear,selected=0,ties=1;
    /* Remove identical index mappings: mode 9=1 (2x2 local Morton);
     * mode 16=17 (2x2 outer tile order), mode 18=17 (2x2 local order),
     * mode 25=8 (2x2 outer tile order). */
    for(unsigned mode=1;mode<=25;++mode) {
        if(mode==9||mode==16||mode==18||mode==25)continue;
        unsigned miss=ph_mask_mismatches(src,mode,high);
        if(miss<best) {best=miss;selected=mode;ties=1;}
        else if(miss==best) ++ties;
    }
    unsigned use=(high==260100&&best==0&&linear>0&&ties==1)?selected:0;
    return use;
}
static void ph_linearize(const unsigned char *src,unsigned char *dst,unsigned mode) {
    for(unsigned y=0;y<512;++y)for(unsigned x=0;x<512;++x) {
        size_t from=2*ph_layout_index(mode,x,y);
        /* V16 verified full Morton addressing; V17 corrected angle but
         * the user confirmed it remained horizontally mirrored. Applying
         * a vertical-axis (Y-axis) mirror AFTER V17's clockwise rotation
         * simplifies (x,y)->(511-y,x)->(y,x): swap the Morton X/Y axes.
         * No renderer, pixel format, scale, pitch or metadata changes.
         * Other classified layout candidates keep their original mapping. */
        size_t to=mode==17?2*((size_t)x*512+y):2*((size_t)y*512+x);
        dst[to]=src[from];dst[to+1]=src[from+1];
    }
}
static void *ph_l555_image(void *self,void *data,const PHFormatSpec *f) {
    if(!ph_l555_format(f)||!cf_type||!cf_data_type||!cf_data_length||!cf_data_bytes||!release_cf||
       !data||cf_type(data)!=cf_data_type()||cf_data_length(data)!=524288||
       !orig_ph_wrap_cg_class_scale||!selector_named) {
        return NULL;
    }
    const unsigned char *src=cf_data_bytes(data);
    if(!src)return NULL;
    void *(*data_create)(const void *,const unsigned char *,long)=dlsym(RTLD_DEFAULT,"CFDataCreate");
    void *(*provider_create)(const void *)=dlsym(RTLD_DEFAULT,"CGDataProviderCreateWithCFData");
    void *(*space_create)(void)=dlsym(RTLD_DEFAULT,"CGColorSpaceCreateDeviceRGB");
    void *(*image_create)(size_t,size_t,size_t,size_t,size_t,void *,uint32_t,void *,const void *,unsigned char,int)=
        dlsym(RTLD_DEFAULT,"CGImageCreate");
    if(!data_create||!provider_create||!space_create||!image_create) {
        return NULL;
    }
    const size_t count=512u*512u;
    unsigned mode=ph_layout_detect(src);
    /* Only the verified stock Morton layout is supported. */
    if(mode!=17) return NULL;
    unsigned char *linear=NULL;
    if(mode) {
        linear=malloc(count*2);
        if(!linear)return NULL;
        ph_linearize(src,linear,mode);src=linear;
    }
    void *copy=NULL;
    copy=data_create(NULL,src,(long)(count*2));
    free(linear);
    if(!copy)return NULL;
    void *provider=provider_create(copy);release_cf(copy);
    if(!provider)return NULL;
    void *space=space_create();
    if(!space){release_cf(provider);return NULL;}
    void *cg=image_create(512,512,5,16,1024,space,0x1006u,provider,NULL,0,0);
    release_cf(space);release_cf(provider);
    if(!cg)return NULL;
    void *image=orig_ph_wrap_cg_class_scale(self,selector_named("imageWithCGImage:scale:orientation:"),cg,2.0f,0);
    release_cf(cg);
    return image;
}

/* Scoped identity tracking: only the exact NSData read by a stock getter. */
typedef struct { void *data; } StockScope;
static pthread_key_t stock_key;
static void *(*orig_stock_file)(void *,void *,void *);
static int stock_path(void *path) {
    if (!path) return 0;
    void *sel=selector_named("UTF8String");
    void *m=instance_method(obj_class(path),sel);
    const char *enc=m?method_encoding(m):NULL;
    if(!enc || (strcmp(enc,"r*8@0:4") && strcmp(enc,"*8@0:4"))) return 0;
    const char *(*utf8)(void *,void *)=method_implementation(m);
    const char *v=utf8?utf8(path,sel):NULL;
    if(!v)return 0;
    const char *names[]={
        "/System/Library/PrivateFrameworks/iPodUI.framework/CoverFlowPlaceHolderAudioBook@2x.s551",
        "/System/Library/PrivateFrameworks/iPodUI.framework/CoverFlowPlaceHolderMusic@2x.s551",
        "/System/Library/PrivateFrameworks/iPodUI.framework/CoverFlowPlaceHolderPodcast@2x.s551",
        "/System/Library/PrivateFrameworks/iPodUI.framework/CoverFlowPlaceHolderVideo@2x.s551"};
    for(unsigned i=0;i<4;++i)if(!strcmp(v,names[i]))return 1;
    return 0;
}
static void *stock_file(void *self,void *cmd,void *path) {
    void *v=orig_stock_file(self,cmd,path);
    StockScope *scope=tls_get(stock_key);
    if(scope && v && stock_path(path) && data_length(v)==524288) scope->data=v;
    return v;
}
#define STOCK_GETTER(name) \
static void *(*orig_##name)(void *,void *); \
static void *name(void *self,void *cmd) { \
    StockScope scope={0}; void *previous=tls_get(stock_key); \
    if(tls_set(stock_key,&scope)!=0)return orig_##name(self,cmd); \
    void *v=orig_##name(self,cmd); (void)tls_set(stock_key,previous); return v; \
}
STOCK_GETTER(stock_music)
STOCK_GETTER(stock_audiobook)
STOCK_GETTER(stock_podcast)
STOCK_GETTER(stock_video)
#undef STOCK_GETTER
static void *stock_album(void *self,void *cmd,void *data,const void *info) {
    StockScope *scope=tls_get(stock_key);
    PHFormatSpec f={0};
    int valid=scope && scope->data==data && self==uiimage_class && info &&
        ph_read_code((uintptr_t)info,&f,sizeof(f)) && ph_l555_format(&f);
    void *v=orig_ph_album(self,cmd,data,info);
    if(v || !valid || data_length(data)!=524288)return v;
    void *alt=ph_l555_image(self,data,&f);
    if(ph_valid_packed(alt))return alt;
    if(orig_ph_album_alt) {
        alt=orig_ph_album_alt(self,selector_named("imageFromAlbumArtData:height:width:bytesPerRow:cache:"),data,512,512,1024,0);
        if(ph_valid_replacement(alt))return alt;
    }
    return v;
}
/* Keep the original crash protection, but track valid placeholders per layer
 * and slot, rather than treating any placeholder as proof all are valid. */
static char placeholder_keys[4];
static void (*original_ph_rect)(void *,void *,void *,unsigned,Rect);
static void (*original_ph_plain)(void *,void *,void *,unsigned);
static void note_placeholder(void *self,void *image,unsigned index) {
    if(assoc_set && bool_true && index<4)
        assoc_set(self,&placeholder_keys[index],image?(void *)bool_true:NULL,0x301u);
}
static void set_ph_rect(void *self,void *cmd,void *image,unsigned index,Rect rect) {
    original_ph_rect(self,cmd,image,index,rect); note_placeholder(self,image,index);
}
static void set_ph_plain(void *self,void *cmd,void *image,unsigned index) {
    original_ph_plain(self,cmd,image,index); note_placeholder(self,image,index);
}
static void set_image(void *self,void *cmd,void *image,unsigned index,unsigned type,Rect rect) {
    void *recovered=NULL;
    if(!image && handoff_ready) {
        ViewScope *view=tls_get(view_key);
        if(view && view->layer==self && view->index==index && view->type==type && view->holder) {
            (void)__sync_lock_test_and_set(&failure_seen,1u);
            recovered=recover_cgimage(view->holder,view->rect,rect,0);
            if(recovered) {image=recovered;rect=(Rect){0,0,(float)cg_width(image),(float)cg_height(image)};}
        }
    }
    int safe=image!=NULL;
    if(!safe && assoc_get) {
        safe=1; for(unsigned i=0;i<4;++i)if(!assoc_get(self,&placeholder_keys[i]))safe=0;
    }
    if(safe)original_image(self,cmd,image,index,type,rect);
    if(recovered)release_cf(recovered);
}
static void *(*get_class)(const char *);
static void *(*set_method)(void *,void *);
static void *method_for(const char *cls,int meta,const char *sel,const char *abi) {
    void *c=get_class(cls); if(c && meta)c=obj_class(c);
    void *m=c?instance_method(c,selector_named(sel)):NULL;
    const char *enc=m?method_encoding(m):NULL;
    return enc && !strcmp(enc,abi)?m:NULL;
}
static void *get_original(const char *cls,int meta,const char *sel,const char *abi) {
    void *m=method_for(cls,meta,sel,abi);return m?method_implementation(m):NULL;
}
static void hook(const char *cls,int meta,const char *sel,const char *abi,void *replacement,void **original) {
    void *m=method_for(cls,meta,sel,abi);if(!m)return;
    void *imp=method_implementation(m);if(!imp || imp==replacement)return;
    *original=imp;set_method(m,replacement);
}
#define HOOK(c,k,s,a,f,o) hook(c,k,s,a,(void *)f,(void **)&o)
static int init_runtime(void) {
    get_class=dlsym(RTLD_DEFAULT,"objc_getClass");
    obj_class=dlsym(RTLD_DEFAULT,"object_getClass");
    selector_named=dlsym(RTLD_DEFAULT,"sel_registerName");
    instance_method=dlsym(RTLD_DEFAULT,"class_getInstanceMethod");
    method_encoding=dlsym(RTLD_DEFAULT,"method_getTypeEncoding");
    method_implementation=dlsym(RTLD_DEFAULT,"method_getImplementation");
    set_method=dlsym(RTLD_DEFAULT,"method_setImplementation");
    class_name_for_object=dlsym(RTLD_DEFAULT,"object_getClassName");
    if(!get_class||!obj_class||!selector_named||!instance_method||!method_encoding||!method_implementation||!set_method)return 0;
    return 1;
}
static void install_guard(void) {
    if(original_image || !init_runtime())return;
    assoc_set=dlsym(RTLD_DEFAULT,"objc_setAssociatedObject");
    assoc_get=dlsym(RTLD_DEFAULT,"objc_getAssociatedObject");
    const void **b=dlsym(RTLD_DEFAULT,"kCFBooleanTrue");if(b)bool_true=*b;
    HOOK("UICoverFlowLayer",0,"setImage:atIndex:type:imageSubRect:","v36@0:4^v8I12I16{CGRect={CGPoint=ff}{CGSize=ff}}20",set_image,original_image);
    if(!original_image)return;
    HOOK("UICoverFlowLayer",0,"setPlaceholderImage:atPlaceholderIndex:imageSubRect:","v32@0:4^v8I12{CGRect={CGPoint=ff}{CGSize=ff}}16",set_ph_rect,original_ph_rect);
    HOOK("UICoverFlowLayer",0,"setPlaceholderImage:atPlaceholderIndex:","v16@0:4^v8I12",set_ph_plain,original_ph_plain);
}
static void install(void *unused) {
    (void)unused;
    install_guard();
    if(!original_image || !init_runtime())return;
    cf_type=dlsym(RTLD_DEFAULT,"CFGetTypeID");
    GetTypeID cg=dlsym(RTLD_DEFAULT,"CGImageGetTypeID");if(cg)cg_type=cg();
    cg_width=dlsym(RTLD_DEFAULT,"CGImageGetWidth");cg_height=dlsym(RTLD_DEFAULT,"CGImageGetHeight");
    cg_stride=dlsym(RTLD_DEFAULT,"CGImageGetBytesPerRow");cg_bits=dlsym(RTLD_DEFAULT,"CGImageGetBitsPerPixel");
    cf_data_bytes=dlsym(RTLD_DEFAULT,"CFDataGetBytePtr");cf_data_type=dlsym(RTLD_DEFAULT,"CFDataGetTypeID");
    cf_data_length=dlsym(RTLD_DEFAULT,"CFDataGetLength");release_cf=dlsym(RTLD_DEFAULT,"CFRelease");
    make_dictionary=dlsym(RTLD_DEFAULT,"CFDictionaryCreate");make_string=dlsym(RTLD_DEFAULT,"CFStringCreateWithCString");
    dict_keys=dlsym(RTLD_DEFAULT,"kCFTypeDictionaryKeyCallBacks");dict_values=dlsym(RTLD_DEFAULT,"kCFTypeDictionaryValueCallBacks");
    void *io=dlopen("/System/Library/Frameworks/ImageIO.framework/ImageIO",RTLD_LAZY|RTLD_LOCAL);
    if(io){image_source=dlsym(io,"CGImageSourceCreateWithData");image_source_count=dlsym(io,"CGImageSourceGetCount");image_source_image=dlsym(io,"CGImageSourceCreateImageAtIndex");}
    init_handoff();
    if(handoff_ready) {
        HOOK("MPMediaLibraryDataProviderSystemML3",0,"_loadArtworkImageDataForMLArtworkFormatID:artworkCacheID:completionBlock:","v20@0:4I8@12@?16",traced_data_provider,orig_data_provider);
        HOOK("MPConcreteMediaItemArtwork",0,"coverFlowImageWithSize:","@16@0:4{CGSize=ff}8",traced_cover_art,original_cover);
        HOOK("IUMusicCoverFlowView",0,"setImage:atIndex:type:imageSubRect:","v36@0:4@8I12I16{CGRect={CGPoint=ff}{CGSize=ff}}20",traced_view,original_view);
    }
    int (*tls_create)(pthread_key_t *,void (*)(void *))=dlsym(RTLD_DEFAULT,"pthread_key_create");
    if(!tls_create||!tls_get||!tls_set||tls_create(&stock_key,NULL)!=0)return;
    uiimage_class=get_class("UIImage");class_super=dlsym(RTLD_DEFAULT,"class_getSuperclass");ph_cg_sel=selector_named("CGImage");
    orig_ph_wrap_cg_class_scale=get_original("UIImage",1,"imageWithCGImage:scale:orientation:","@20@0:4^{CGImage=}8f12i16");
    orig_ph_album_alt=get_original("UIImage",1,"imageFromAlbumArtData:height:width:bytesPerRow:cache:","@28@0:4@8i12i16i20c24");
    HOOK("UIImage",1,"imageFromAlbumArtData:artworkInfo:","@16@0:4@8^{MLArtworkInstanceInfo={MLArtworkFormatSpec=IIIIiic}{CGRect={CGPoint=ff}{CGSize=ff}}}12",stock_album,orig_ph_album);
    if(!orig_ph_album)return;
    HOOK("NSData",1,"dataWithContentsOfFile:","@12@0:4@8",stock_file,orig_stock_file);
    if(!orig_stock_file)return;
    HOOK("IUMusicCoverFlowController",1,"_placeholderMusicImage","@8@0:4",stock_music,orig_stock_music);
    HOOK("IUMusicCoverFlowController",1,"_placeholderAudioBookImage","@8@0:4",stock_audiobook,orig_stock_audiobook);
    HOOK("IUMusicCoverFlowController",1,"_placeholderPodcastImage","@8@0:4",stock_podcast,orig_stock_podcast);
    HOOK("IUMusicCoverFlowController",1,"_placeholderVideoImage","@8@0:4",stock_video,orig_stock_video);
}
#undef HOOK
__attribute__((constructor)) static void skeuse_music_init(void) {
    const char *prog=getprogname();if(!prog||strcmp(prog,"Music~iphone"))return;
    extern int skeuse_enh_disabled(const char *,const char *);
    if(skeuse_enh_disabled("music","/private/var/tmp/skeuse_no_music"))return;
    install_guard();
    dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW,500000000LL),dispatch_get_main_queue(),NULL,install);
}
