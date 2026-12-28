#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "audio.h"
#include "maxmod9.h"

static mm_stream active;
static unsigned position,opens,closes,volume;
static bool streaming;
static uint64_t audible_samples, total_samples;
static int amplitude;
static int16_t samples[8192];
static void request(unsigned n){
    assert(n<=4096);assert(streaming);
    assert(active.callback(n,samples,active.format)==n);
    for(unsigned i=0;i<n*2;i++){
        int a=abs((int)samples[i]);if(a>amplitude)amplitude=a;
        if(a>32)audible_samples++;
        total_samples++;
    }
}
bool mmInit(mm_ds_system*c){assert(c->mod_count==0);return true;}
void mmStreamOpen(mm_stream*s){
    assert(!streaming);assert(s->manual);assert(s->format==MM_STREAM_16BIT_STEREO);
    active=*s;streaming=true;position=0;opens++;
    request(s->buffer_length-16);
}
void mmStreamUpdate(void){
    unsigned n=(active.sampling_rate/60u)&~3u;assert(n);position+=n;request(n);
}
void mmStreamClose(void){assert(streaming);streaming=false;closes++;}
mm_word mmStreamGetPosition(void){assert(streaming);return position;}
void mmStreamVolume(mm_byte v){assert(streaming);volume=v;}
#ifndef DM_CORRUPTION_TEST
static void verify(const char*path,unsigned rate,unsigned channels){
    audible_samples=total_samples=amplitude=0;
    assert(dm_audio_open(path));assert(dm_audio_state()==DM_AUDIO_PLAYING);
    assert(dm_audio_sample_rate()==rate);assert(dm_audio_channels()==channels);
    assert(dm_audio_duration_ms()>750&&dm_audio_duration_ms()<1800);
    for(unsigned i=0;i<15;i++)dm_audio_tick();
    assert(dm_audio_elapsed_ms()>=180&&dm_audio_elapsed_ms()<350);
    uint32_t elapsed=dm_audio_elapsed_ms();
    dm_audio_pause(true);assert(dm_audio_state()==DM_AUDIO_PAUSED&&!streaming);
    for(unsigned i=0;i<30;i++)dm_audio_tick();
    assert(dm_audio_elapsed_ms()==elapsed);
    dm_audio_set_volume(50);dm_audio_pause(false);
    assert(streaming&&dm_audio_state()==DM_AUDIO_PLAYING&&volume==63);
    unsigned max_ticks=600;
    while(dm_audio_state()==DM_AUDIO_PLAYING&&max_ticks--)dm_audio_tick();
    if(dm_audio_state()!=DM_AUDIO_EOF)fprintf(stderr,"Failed EOF %s state=%d err=%s ticks=%u\n",path,dm_audio_state(),dm_audio_error(),max_ticks);
    assert(dm_audio_state()==DM_AUDIO_EOF);
    assert(!streaming&&audible_samples>rate/2&&amplitude>100);
    assert(dm_audio_elapsed_ms()>=1000&&dm_audio_elapsed_ms()<=1250);
    printf("PASS %s (%u Hz, %u ch, peak %d, %llu audible samples, %u ms; estimate %u ms)\n",path,rate,channels,amplitude,(unsigned long long)audible_samples,dm_audio_elapsed_ms(),dm_audio_duration_ms());
}
int main(int argc,char**argv){
    assert(argc==7);assert(dm_audio_init());assert(dm_audio_codecs()==7);
    verify(argv[1],44100,2);verify(argv[2],32000,1);
    verify(argv[3],44100,2);verify(argv[4],22050,1);verify(argv[5],44100,2);
    assert(!dm_audio_open(argv[6]));assert(dm_audio_state()==DM_AUDIO_ERROR);
    dm_audio_stop();assert(dm_audio_state()==DM_AUDIO_IDLE);
    assert(opens==closes);printf("PASS malformed file rejected; %u opens and closes\n",opens);
    return 0;
}

#else
int main(int argc,char **argv){
    assert(dm_audio_init());
    for(int i=1;i<argc;i++){
        if(dm_audio_open(argv[i])){
            unsigned limit=300;
            while(dm_audio_state()==DM_AUDIO_PLAYING&&limit--)dm_audio_tick();
            assert(dm_audio_state()==DM_AUDIO_EOF||dm_audio_state()==DM_AUDIO_ERROR);
        }else assert(dm_audio_state()==DM_AUDIO_ERROR);
        dm_audio_stop();
    }
    assert(opens==closes);
    printf("PASS bounded termination on %d damaged media inputs\n",argc-1);
    return 0;
}
#endif
