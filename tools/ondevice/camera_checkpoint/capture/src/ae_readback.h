/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Poseidon hash bab997307ff2776aa46a9e70ce57f80dcb90d7d1401cbb45189953135243a06f.
 * Independently mapped firmware ID table, Thumb dispatch, and AE virtual methods:
 * 0203: u16 output at packet +0xc, padded to four bytes like existing AF GET.
 * 0212: six u32 output fields at +0xc..+0x20. Their semantics/units are NOT
 * established. Do not add them to frame metadata or use for control yet.
 * Existing selector 9, same lock/transport as the demonstrated focus getters.
 * No new SET, metadata buffer allocation, sensor mode or capture changes. */
#ifndef SKEUSE_AE_READBACK_H
#define SKEUSE_AE_READBACK_H
#define AE_READ_BIAS "/private/var/tmp/skeuse_ae_readback_bias_v1"
#define AE_READ_PARAMS "/private/var/tmp/skeuse_ae_readback_params_v1"
typedef struct { uint32_t reserved, opcode, channel; uint16_t value,pad; } AEReadBias;
typedef struct { uint32_t reserved, opcode, channel, values[6]; } AEReadParams;
typedef char ae_read_bias_size_check[(sizeof(AEReadBias)==16)?1:-1];
typedef char ae_read_params_size_check[(sizeof(AEReadParams)==36)?1:-1];

static void ae_readback_tick(H6Stream *st) {
    H6Session *s=st->session;
    if(!s || s->ae_readback_fault || st->channel!=0 || !st->trial_full_photo ||
       !st->trial_yuv_photo || st->out_w!=4032 || st->out_h!=3024 ||
       st->out_pixfmt!=PIXFMT_420F || !st->running || st->draining ||
       !st->first_published || st->startup_good<4 || !st->ae_enabled || st->ae_locked ||
       st->still_pending || st->focus_frames || st->settle_frames ||
       st->hdr_camera.mode || st->native_bracket.active || st->hdr_fixed_target ||
       access(AE_COMPARE_ARM,0)!=0 || access(NB_ARM,0)==0 || access(NH_ARM,0)==0)
        return;
    bool bias=access(AE_READ_BIAS,0)==0, params=access(AE_READ_PARAMS,0)==0;
    if(bias==params || (bias && s->ae_readback_count) ||
       (params && (s->ae_readback_count>=6 || st->frame_count%90)))
        return;
    if(pthread_mutex_trylock(&st->dev->isp_lock)!=0)return;
    ++s->ae_readback_count;
    if(bias) {
        AEReadBias cmd={0,0x0203,0,0,0};
        h6log("[ae-readback-v1] begin=bias session=%u frame=%u expected_bias=%u packet=16\n",
              s->id,st->frame_count,st->rear_target);
        kern_return_t rc=isp_send_cmd(st->dev->conn,&cmd,sizeof(cmd),"AEGetBias");
        bool ok=!rc && cmd.value>0 && cmd.value<=4096 &&
                (!st->rear_target || cmd.value==st->rear_target);
        s->ae_readback_fault=!ok;
        h6log("[ae-readback-v1] bias-%s session=%u frame=%u rc=0x%08x returned=%u pad=0x%04x expected=%u measured_shutter=0\n",
              ok?"ok":"unverified",s->id,st->frame_count,(unsigned)rc,cmd.value,cmd.pad,st->rear_target);
    } else {
        AEReadParams cmd={0,0x0212,0,{0,0,0,0,0,0}};
        h6log("[ae-readback-v1] begin=params session=%u frame=%u sample=%u packet=36\n",
              s->id,st->frame_count,s->ae_readback_count);
        kern_return_t rc=isp_send_cmd(st->dev->conn,&cmd,sizeof(cmd),"AEGetParams");
        bool any=false;
        for(unsigned i=0;i<6;i++)any|=cmd.values[i]!=0;
        s->ae_readback_fault=rc!=0 || !any;
        h6log("[ae-readback-v1] params-%s session=%u frame=%u rc=0x%08x raw=%u,%u,%u,%u,%u,%u requested_bias=%u units=unknown\n",
              s->ae_readback_fault?"unverified":"observed",s->id,st->frame_count,(unsigned)rc,
              cmd.values[0],cmd.values[1],cmd.values[2],cmd.values[3],cmd.values[4],cmd.values[5],st->rear_target);
    }
    pthread_mutex_unlock(&st->dev->isp_lock);
}
#endif
