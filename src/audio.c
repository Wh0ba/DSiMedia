#include "audio.h"
#include "m4a_demux.h"
#include <maxmod9.h>
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <limits.h>
#include "mp3/mp3dec.h"
#include "aac/aacdec.h"

#define INPUT_CAP 16384
#define RING_FRAMES 16384u
#define MM_FRAMES 4096u
#define MAX_PCM_FRAMES 1152u
#define RESYNC_LIMIT 65536u
#define DECODE_FAILURE_LIMIT 12u
#define FRAMES_PER_TICK 6u

typedef enum {CODEC_NONE, CODEC_MP3, CODEC_ADTS, CODEC_M4A} codec_kind;
typedef enum {FRAME_EOF=0, FRAME_OK=1, FRAME_FAIL=-1, FRAME_RETRY=-2} frame_result;

static struct {
    FILE *fp;
    HMP3Decoder mp3;
    HAACDecoder aac;
    dm_m4a m4a;
    codec_kind kind;
    dm_audio_status status;
    bool initialized,stream,source_done,source_error,underflow,drain_armed;
    unsigned volume,rate,channels,failures;
    uint32_t duration_ms,audio_bytes,estimate_bytes,estimate_frames;
    bool duration_from_header;
    uint64_t read,write,origin,submitting,end_output;
    uint32_t input_pos,input_len;
    uint32_t file_size;
    const char *error;
    uint8_t input[INPUT_CAP+16];
    int16_t pcm[MAX_PCM_FRAMES*2];
    int16_t ring[RING_FRAMES*2];
} player = {.volume=100};

static uint32_t ms_at(uint64_t frames){
    if(!player.rate)return 0;
    uint64_t ms=(frames*1000)/player.rate;
    return ms>UINT32_MAX?UINT32_MAX:(uint32_t)ms;
}
static bool ensure_input(unsigned need){
    if(need>INPUT_CAP)return false;
    if(player.input_len-player.input_pos<need){
        if(player.input_pos){
            memmove(player.input,player.input+player.input_pos,player.input_len-player.input_pos);
            player.input_len-=player.input_pos;player.input_pos=0;
        }
        size_t got=fread(player.input+player.input_len,1,INPUT_CAP-player.input_len,player.fp);
        player.input_len+=(uint32_t)got;
        memset(player.input+player.input_len,0,16);
    }
    return player.input_len-player.input_pos>=need;
}
static void flag_error(const char*msg){
    player.error=msg;player.source_done=true;player.source_error=true;
}
static void close_file(void){
    if(player.mp3){MP3FreeDecoder(player.mp3);player.mp3=NULL;}
    if(player.aac){AACFreeDecoder(player.aac);player.aac=NULL;}
    if(player.fp){fclose(player.fp);player.fp=NULL;}
}
static void close_stream(void){
    if(player.stream){mmStreamClose();player.stream=false;}
}
static void release(void){close_stream();close_file();}

static unsigned mp3_frame_size(const uint8_t*h,unsigned *rate,unsigned *channels){
    static const uint16_t kb_v1[16]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
    static const uint16_t kb_v2[16]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0};
    static const unsigned rates[3]={44100,48000,32000};
    if(h[0]!=0xff||(h[1]&0xe0)!=0xe0)return 0;
    unsigned ver=(h[1]>>3)&3u,layer=(h[1]>>1)&3u;
    unsigned idx=h[2]>>4,sri=(h[2]>>2)&3u;
    if(ver==1||layer!=1||!idx||idx==15||sri==3)return 0;
    *rate=rates[sri]>>(ver==3?0:ver==2?1:2);
    *channels=(h[3]>>6)==3?1:2;
    unsigned kb=ver==3?kb_v1[idx]:kb_v2[idx];
    return ((ver==3?144000:72000)*kb)/ *rate+((h[2]>>1)&1);
}
static unsigned adts_frame_size(const uint8_t*h,unsigned *rate,unsigned *channels){
    static const unsigned rates[]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000};
    if(h[0]!=0xff||(h[1]&0xf6)!=0xf0)return 0;
    unsigned profile=h[2]>>6,sri=(h[2]>>2)&15;
    unsigned ch=((h[2]&1)<<2)|(h[3]>>6);
    if(profile!=1||sri>=sizeof rates/sizeof *rates||ch<1||ch>2||(h[6]&3))return 0;
    *rate=rates[sri];*channels=ch;
    unsigned n=((unsigned)(h[3]&3)<<11)|((unsigned)h[4]<<3)|(h[5]>>5);
    return n>=(h[1]&1?7u:9u)?n:0;
}
/* Locate a complete, structurally validated compressed frame. Skip bounded junk;
 * never feed partial frames into the decoder. */
static frame_result read_frame(unsigned *rate,unsigned *channels,unsigned *length,uint8_t **buf){
    const unsigned head=player.kind==CODEC_MP3?4:7;
    for(unsigned k=0;k<RESYNC_LIMIT;k++){
        if(!ensure_input(head)){
            if(ferror(player.fp))return FRAME_FAIL;
            return FRAME_EOF;
        }
        uint8_t*h=player.input+player.input_pos;
        if(player.kind==CODEC_MP3&&head==4&&!memcmp(h,"TAG",3))return FRAME_EOF;
        unsigned n=player.kind==CODEC_MP3?mp3_frame_size(h,rate,channels):adts_frame_size(h,rate,channels);
        if(n>0&&n<=8191){
            if(!ensure_input(n))return FRAME_FAIL;
            *length=n;*buf=player.input+player.input_pos;
            player.input_pos+=n;return FRAME_OK;
        }
        player.input_pos++;
    }
    return FRAME_FAIL;
}
static uint32_t be32(const uint8_t *p){
    return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];
}
static uint32_t estimate_ms(uint64_t samples,unsigned rate){
    if(!rate)return 0;
    uint64_t result=(samples*1000u)/rate;
    return result>UINT32_MAX?UINT32_MAX:(uint32_t)result;
}
static void estimate_duration(const uint8_t *frame,unsigned n,unsigned rate,unsigned channels,unsigned samples,int bitrate){
    if(player.kind==CODEC_M4A)return;
    if(player.kind==CODEC_MP3&&player.estimate_frames==0){
        // MP3 Xing/Info header appears after frame header, optional CRC and side info.
        // Xing/Info frame count estimates total samples for VBR (and LAME CBR).
        unsigned ver=(frame[1]>>3)&3u;
        unsigned side=ver==3?(channels==1?17u:32u):(channels==1?9u:17u);
        unsigned off=4+(frame[1]&1?0u:2u)+side;
        uint32_t frames=0;
        if(n>=off+12&&(!memcmp(frame+off,"Xing",4)||!memcmp(frame+off,"Info",4))&&(be32(frame+off+4)&1))
            frames=be32(frame+off+8);
        else if(n>=54&&!memcmp(frame+36,"VBRI",4))frames=be32(frame+50);
        // A malicious header can't claim more frames than even one byte/frame.
        if(frames&&frames<=player.audio_bytes){
            player.duration_ms=estimate_ms((uint64_t)frames*samples,rate);
            player.duration_from_header=true;
        }else if(bitrate>0){
            uint64_t ms=(uint64_t)player.audio_bytes*8000u/(unsigned)bitrate;
            player.duration_ms=ms>UINT32_MAX?UINT32_MAX:(uint32_t)ms;
        }
    }
    if(player.estimate_frames<16&&!player.duration_from_header){
        player.estimate_frames++;player.estimate_bytes+=n;
        // ADTS VBR frames and MP3 without Xing: use an average of at most the
        // first 16 successfully decoded frame sizes; no scan of the whole file.
        if(player.kind==CODEC_ADTS||player.estimate_frames>1){
            uint64_t count=(uint64_t)player.audio_bytes*player.estimate_frames;
            uint64_t estimated_samples=count*samples/player.estimate_bytes;
            player.duration_ms=estimate_ms(estimated_samples,rate);
        }
    }else if(!player.estimate_frames)player.estimate_frames=1;
}
static frame_result decode_frame(void){
    unsigned expected_rate=0,expected_channels=0,n=0;
    uint8_t*buf=NULL;
    if(player.kind==CODEC_M4A){
        int got=dm_m4a_next(&player.m4a,player.input,INPUT_CAP);
        if(got<0)return FRAME_FAIL;
        if(!got)return FRAME_EOF;
        n=(unsigned)got;buf=player.input;memset(buf+n,0,16);
        expected_rate=player.m4a.rate;expected_channels=player.m4a.channels;
    }else{
        frame_result r=read_frame(&expected_rate,&expected_channels,&n,&buf);
        if(r!=FRAME_OK)return r;
    }
    if(expected_rate<8000||expected_rate>48000||expected_channels<1||expected_channels>2)return FRAME_FAIL;
    /* Mid-stream sample-rate changes must not corrupt the hardware stream. */
    if(player.rate&&(expected_rate!=player.rate||expected_channels!=player.channels))return FRAME_FAIL;
    uint8_t*in=buf;int left=(int)n,res,rate,channels,total,bitrate=0;
    if(player.kind==CODEC_MP3){
        res=MP3Decode(player.mp3,&in,&left,player.pcm,0);
        if(res!=ERR_MP3_NONE)return FRAME_RETRY;
        MP3FrameInfo info;MP3GetLastFrameInfo(player.mp3,&info);
        rate=info.samprate;channels=info.nChans;total=info.outputSamps;bitrate=info.bitrate;
    }else{
        res=AACDecode(player.aac,&in,&left,player.pcm);
        if(res!=ERR_AAC_NONE)return FRAME_RETRY;
        AACFrameInfo info;AACGetLastFrameInfo(player.aac,&info);
        if(info.profile!=AAC_PROFILE_LC)return FRAME_FAIL;
        rate=info.sampRateOut;channels=info.nChans;total=info.outputSamps;
    }
    if(rate!=(int)expected_rate||channels!=(int)expected_channels||total<=0||
       total%(int)expected_channels||total/channels>(int)MAX_PCM_FRAMES)return FRAME_FAIL;
    unsigned frames=(unsigned)total/channels;
    if(!player.rate){player.rate=(unsigned)rate;player.channels=(unsigned)channels;
        if(player.kind==CODEC_M4A)player.duration_ms=ms_at((uint64_t)player.m4a.sample_count*1024);
    }
    estimate_duration(buf,n,(unsigned)rate,(unsigned)channels,frames,bitrate);
    for(unsigned i=0;i<frames;i++){
        unsigned dest=(unsigned)((player.write+i)&(RING_FRAMES-1))*2;
        player.ring[dest]=player.pcm[i*channels];
        player.ring[dest+1]=player.pcm[i*channels+(channels==2)];
    }
    player.write+=frames;return FRAME_OK;
}
static void pump(unsigned count){
    for(unsigned i=0;i<count&&!player.source_done;i++){
        /* Preserve a full Maxmod buffer of past PCM for exact pause rewind. */
        if(player.write-player.read+MAX_PCM_FRAMES>RING_FRAMES-MM_FRAMES)break;
        frame_result res=decode_frame();
        if(res==FRAME_OK){player.failures=0;}
        else if(res==FRAME_EOF){player.source_done=true;if(!player.rate)flag_error("No decodable audio frames");}
        else if(res==FRAME_RETRY&&++player.failures<DECODE_FAILURE_LIMIT){}
        else flag_error("Corrupt or unsupported audio frame");
    }
}
static mm_word fill_stream(mm_word length, mm_addr dest, mm_stream_formats format){
    (void)format;
    int16_t*out=(int16_t*)dest;
    uint64_t avail=player.write-player.read;
    unsigned n=avail<length?(unsigned)avail:length;
    for(unsigned i=0;i<n;){
        unsigned pos=(unsigned)((player.read+i)&(RING_FRAMES-1));
        unsigned chunk=RING_FRAMES-pos;
        if(chunk>n-i)chunk=n-i;
        memcpy(out+i*2,player.ring+pos*2,chunk*4u);i+=chunk;
    }
    if(n<length){
        memset(out+n*2,0,(length-n)*4u);
        if(!player.source_done)player.underflow=true;
    }
    player.read+=n;
    if(player.source_done&&player.read==player.write&&!player.drain_armed){
        player.end_output=player.submitting+n;player.drain_armed=true;
    }
    player.submitting+=length;return length;
}
static bool open_stream(void){
    if(!player.rate)return false;
    player.origin=player.read;player.submitting=0;player.underflow=player.drain_armed=false;player.end_output=0;
    mm_stream s={
        .sampling_rate=player.rate,.buffer_length=MM_FRAMES,.callback=fill_stream,
        .format=MM_STREAM_16BIT_STEREO,.timer=MM_TIMER0,.manual=true
    };
    mmStreamOpen(&s);
    mmStreamVolume((mm_byte)(player.volume*127/100));
    player.stream=true;return true;
}
static uint64_t played_position(void){
    if(!player.stream||player.underflow)return player.read;
    uint64_t n=player.origin+mmStreamGetPosition();
    return n<player.read?n:player.read;
}
bool dm_audio_init(void){
    if(player.initialized)return true;
    mm_ds_system cfg={.mod_count=0,.samp_count=0,.mem_bank=0,.fifo_channel=FIFO_MAXMOD};
    player.initialized=mmInit(&cfg);
    if(!player.initialized)player.error="Maxmod initialization failed";
    return player.initialized;
}
void dm_audio_stop(void){
    release();player.status=DM_AUDIO_IDLE;player.kind=CODEC_NONE;player.error=NULL;
    player.rate=player.channels=player.failures=0;player.duration_ms=player.audio_bytes=player.estimate_bytes=player.estimate_frames=0;player.duration_from_header=false;
    player.read=player.write=player.origin=player.submitting=player.end_output=0;
    player.source_done=player.source_error=player.underflow=player.drain_armed=false;
    player.input_pos=player.input_len=0;
}
static bool skip_id3(void){
    uint8_t h[10];
    if(fseek(player.fp,0,SEEK_SET))return false;
    size_t n=fread(h,1,sizeof h,player.fp);
    if(ferror(player.fp))return false;
    if(n==sizeof h&&!memcmp(h,"ID3",3)){
        if(h[6]&128||h[7]&128||h[8]&128||h[9]&128)return false;
        uint32_t size=((uint32_t)h[6]<<21)|((uint32_t)h[7]<<14)|((uint32_t)h[8]<<7)|h[9];
        size+=10+(h[5]&16?10:0);
        if(size>player.file_size||size>(uint32_t)LONG_MAX)return false;
        player.audio_bytes=player.file_size-size;return fseek(player.fp,(long)size,SEEK_SET)==0;
    }
    player.audio_bytes=player.file_size;
    return !fseek(player.fp,0,SEEK_SET);
}
bool dm_audio_open(const char*path){
    dm_audio_stop();
    if(!player.initialized&&!dm_audio_init()){player.status=DM_AUDIO_ERROR;return false;}
    const char*ext=path?strrchr(path,'.'):NULL;
    if(ext&&!strcasecmp(ext,".mp3"))player.kind=CODEC_MP3;
    else if(ext&&!strcasecmp(ext,".aac"))player.kind=CODEC_ADTS;
    else if(ext&&(!strcasecmp(ext,".m4a")||!strcasecmp(ext,".mp4")||!strcasecmp(ext,".3gp")))player.kind=CODEC_M4A;
    else {flag_error("Unsupported audio file extension");goto fail;}
    player.fp=fopen(path,"rb");
    if(!player.fp){flag_error("Unable to open file");goto fail;}
    if(fseek(player.fp,0,SEEK_END)){flag_error("Unable to seek file");goto fail;}
    long size=ftell(player.fp);
    if(size<=0||(uint64_t)size>0x7fffffff){flag_error("Invalid/too large audio file");goto fail;}
    player.file_size=(uint32_t)size;
    if(player.kind==CODEC_MP3){
        player.mp3=MP3InitDecoder();
        if(!player.mp3){flag_error("MP3 decoder allocation failed");goto fail;}
    }else{
        player.aac=AACInitDecoder();
        if(!player.aac){flag_error("AAC decoder allocation failed");goto fail;}
    }
    if(player.kind==CODEC_M4A){
        if(!dm_m4a_open(&player.m4a,player.fp)){flag_error("Unsupported or malformed M4A container");goto fail;}
        AACFrameInfo info={.nChans=(int)player.m4a.channels,.sampRateCore=(int)player.m4a.rate,.profile=AAC_PROFILE_LC};
        if(AACSetRawBlockParams(player.aac,0,&info)){flag_error("Unsupported AAC format");goto fail;}
    }else if(!skip_id3()){flag_error("Invalid ID3 tag or seek failed");goto fail;}
    pump(24);
    if(!player.rate||!player.write||player.source_error){
        if(!player.error)flag_error("No decodable audio frames");
        goto fail;
    }
    if(!open_stream()){flag_error("Audio stream initialization failed");goto fail;}
    player.status=DM_AUDIO_PLAYING;return true;
fail:
    release();player.status=DM_AUDIO_ERROR;return false;
}
void dm_audio_tick(void){
    if(player.status!=DM_AUDIO_PLAYING)return;
    /* Maxmod manual update executes only a RAM-buffer copy callback. File I/O and
     * decode are not inside any IRQ; all sources are bounded and tick-driven. */
    pump(FRAMES_PER_TICK);
    mmStreamUpdate();
    if(player.drain_armed&&(uint64_t)mmStreamGetPosition()>=player.end_output+16u){
        // Wait for the last real sample to leave the hardware ring, even if
        // silence was inserted on an earlier underflow.
        release();player.status=player.source_error?DM_AUDIO_ERROR:DM_AUDIO_EOF;
    }
}
void dm_audio_pause(bool paused){
    if(paused&&player.status==DM_AUDIO_PLAYING){
        uint64_t position=played_position();close_stream();player.read=position;player.status=DM_AUDIO_PAUSED;
    }else if(!paused&&player.status==DM_AUDIO_PAUSED){
        pump(12);
        if(player.read==player.write&&player.source_done){release();player.status=player.source_error?DM_AUDIO_ERROR:DM_AUDIO_EOF;return;}
        if(open_stream())player.status=DM_AUDIO_PLAYING;
        else {release();player.status=DM_AUDIO_ERROR;player.error="Audio resume failed";}
    }
}
dm_audio_status dm_audio_state(void){return player.status;}
const char*dm_audio_error(void){return player.error?player.error:"";}
uint32_t dm_audio_elapsed_ms(void){return ms_at(played_position());}
uint32_t dm_audio_duration_ms(void){return player.duration_ms;}
uint32_t dm_audio_sample_rate(void){return player.rate;}
uint8_t dm_audio_channels(void){return (uint8_t)player.channels;}
unsigned dm_audio_codecs(void){return DM_AUDIO_CODEC_MP3|DM_AUDIO_CODEC_AAC|DM_AUDIO_CODEC_M4A;}
void dm_audio_set_volume(unsigned x){
    player.volume=x>100?100:x;
    if(player.stream)mmStreamVolume((mm_byte)(player.volume*127/100));
}
unsigned dm_audio_volume(void){return player.volume;}
