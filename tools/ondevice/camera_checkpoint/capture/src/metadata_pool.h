/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Independently derived protocol for the verified Poseidon firmware.
 * 0x0116 enumerates at most 15 candidate types; the count at +0xc is
 * replaced with the returned record count. 16-byte rows begin at +0x10.
 * The size calculation for type 8 is shared with META_DATA_ENABLE.
 * Only a catalogue GET, never a pool/config/metadata SET or DMA submission. */
#ifndef SKEUSE_METADATA_POOL_H
#define SKEUSE_METADATA_POOL_H
#define META_POOL_ARM "/private/var/tmp/skeuse_metadata_pool_v1"
typedef struct {
    uint16_t type, pool, field4, field6;
    uint32_t bytes;
    uint16_t field12, field14;
} MetaPoolRecord;
typedef struct {
    uint32_t reserved, opcode, channel, count;
    MetaPoolRecord records[15];
} MetaPoolQuery;
typedef char meta_pool_row_size_check[sizeof(MetaPoolRecord)==16?1:-1];
typedef char meta_pool_packet_size_check[sizeof(MetaPoolQuery)==256?1:-1];
static void metadata_pool_tick(H6Stream *st) {
    H6Session *s=st->session;
    if(!s || s->metadata_pool_attempted || st->channel!=0 || !st->trial_full_photo ||
       !st->trial_yuv_photo || st->out_w!=4032 || st->out_h!=3024 ||
       st->out_pixfmt!=PIXFMT_420F || !st->running || st->draining ||
       !st->first_published || st->startup_good<4 || !st->ae_enabled || st->ae_locked ||
       st->still_pending || st->focus_frames || st->settle_frames ||
       st->hdr_camera.mode || st->native_bracket.active || st->hdr_fixed_target ||
       access(AE_COMPARE_ARM,0)!=0 || access(NB_ARM,0)==0 || access(NH_ARM,0)==0 ||
       access(AE_READ_BIAS,0)==0 || access(AE_READ_PARAMS,0)==0 ||
       access(META_POOL_ARM,0)!=0)
        return;
    if(pthread_mutex_trylock(&st->dev->isp_lock)!=0)return;
    s->metadata_pool_attempted=true;
    MetaPoolQuery q;
    memset(&q,0,sizeof(q));
    q.opcode=0x0116;
    q.count=15;
    h6log("[metadata-pool-v1] begin session=%u frame=%u active_image_pool=%u packet=%u\n",
          s->id,st->frame_count,st->pool_id,(unsigned)sizeof(q));
    kern_return_t rc=isp_send_cmd(st->dev->conn,&q,sizeof(q),"PoolConfigGet");
    bool valid=!rc && q.count>0 && q.count<=15;
    unsigned meta=0,image=0;
    uint32_t meta_bytes=0;
    unsigned meta_pool=0;
    if(valid) {
        for(unsigned i=0;i<q.count;i++){
            const MetaPoolRecord *r=&q.records[i];
            h6log("[metadata-pool-v1] row=%u type=%u pool=%u raw4=%u raw6=%u size=%u raw12=%u raw14=%u\n",
                  i,r->type,r->pool,r->field4,r->field6,r->bytes,r->field12,r->field14);
            if(r->type==8) {++meta;meta_bytes=r->bytes;meta_pool=r->pool;}
            else if(r->pool==st->pool_id)++image;
        }
    }
    h6log("[metadata-pool-v1] result session=%u rc=0x%08x count=%u valid=%u image_match=%u metadata_entries=%u metadata_pool=%u metadata_bytes=%u\n",
          s->id,(unsigned)rc,q.count,valid,image,meta,meta_pool,meta_bytes);
    pthread_mutex_unlock(&st->dev->isp_lock);
}
#endif
