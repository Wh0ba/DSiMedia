#include "m4a_demux.h"
#include <limits.h>
#include <string.h>
#define TAG(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))
typedef struct {uint32_t type,start,end;} box;
static uint32_t be32(const uint8_t*b){return ((uint32_t)b[0]<<24)|((uint32_t)b[1]<<16)|((uint32_t)b[2]<<8)|b[3];}
static bool read_at(dm_m4a *m,uint32_t pos,void*out,size_t n){
    if(pos>m->file_size||n>m->file_size-pos||pos>(uint32_t)LONG_MAX)return false;
    if(m->file_cursor!=pos&&fseek(m->file,(long)pos,SEEK_SET)){m->file_cursor=UINT32_MAX;return false;}
    if(fread(out,1,n,m->file)!=n){m->file_cursor=UINT32_MAX;return false;}
    m->file_cursor=pos+(uint32_t)n;return true;
}
static bool next_box(dm_m4a*m,uint32_t*pos,uint32_t end,box*b){
    uint8_t h[16];uint32_t p=*pos;
    if(p>end||end-p<8||!read_at(m,p,h,8))return false;
    uint32_t size=be32(h),head=8;
    if(size==1){if(end-p<16||!read_at(m,p+8,h+8,8)||be32(h+8))return false;size=be32(h+12);head=16;}
    else if(!size)size=end-p;
    if(size<head||size>end-p)return false;
    b->type=be32(h+4);b->start=p+head;b->end=p+size;*pos=b->end;return true;
}
static bool find_box(dm_m4a*m,uint32_t pos,uint32_t end,uint32_t type,box*b){
    for(unsigned count=0;pos<end&&count<65536;count++){
        if(!next_box(m,&pos,end,b))return false;
        if(b->type==type)return true;
    }return false;
}
static bool child(dm_m4a*m,box outer,uint32_t type,box*b){return find_box(m,outer.start,outer.end,type,b);}
static bool descriptor(const uint8_t*in,size_t len,size_t*offset,unsigned*tag,size_t*start,size_t*end){
    size_t p=*offset,n=0;if(p>=len)return false;
    *tag=in[p++];
    for(unsigned i=0;i<4;i++){
        if(p>=len)return false;
        unsigned k=in[p++];n=n*128+(k&127u);
        if(!(k&128)){if(n>len-p)return false;*start=p;*end=p+n;*offset=*end;return true;}
    }return false;
}
static const uint32_t aac_rates[]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000};
static bool config(dm_m4a*m,box esds){
    uint8_t b[1024];size_t n=esds.end-esds.start;
    if(n<8||n>sizeof b||!read_at(m,esds.start,b,n)||be32(b))return false;
    size_t off=4,start,end;unsigned tag;
    if(!descriptor(b,n,&off,&tag,&start,&end)||tag!=3||end-start<3)return false;
    size_t p=start+3;unsigned flags=b[start+2];
    if(flags&0x80)p+=2;
    if(flags&0x40){if(p>=end)return false;p+=1+b[p];}
    if(flags&0x20)p+=2;
    if(p>end||!descriptor(b,end,&p,&tag,&start,&end)||tag!=4||end-start<13)return false;
    if(b[start]!=0x40&&b[start]!=0x67)return false; /* MPEG4 audio or MPEG2 AAC LC */
    p=start+13;
    if(!descriptor(b,end,&p,&tag,&start,&end)||tag!=5||end-start<2)return false;
    unsigned ot=b[start]>>3,idx=((b[start]&7)<<1)|(b[start+1]>>7);
    unsigned channels=(b[start+1]>>3)&15;
    /* AAC LC, ordinary 1024-sample frame, no core coder dependency/extensions */
    if(ot!=2||idx>=sizeof aac_rates/sizeof *aac_rates||channels<1||channels>2||(b[start+1]&7))return false;
    // A backwards-compatible ASC can signal HE-AAC after the first 16 bits.
    // Recognize the standard sync extension and reject if SBR is explicitly on.
    if(end-start>=5&&(((unsigned)b[start+2]<<3)|(b[start+3]>>5))==0x2b7&&
       (b[start+3]&31)==5&&(b[start+4]&128))return false;
    m->rate=aac_rates[idx];m->channels=channels;
    /* A DSi-friendly range, reject 96/88/64kHz outputs. */
    return m->rate<=48000;
}
static bool description(dm_m4a*m,box stsd){
    uint8_t b[8];if(stsd.end-stsd.start<8||!read_at(m,stsd.start,b,8)||be32(b))return false;
    uint32_t count=be32(b+4),p=stsd.start+8;
    if(!count||count>64)return false;
    for(uint32_t i=1;i<=count;i++){
        box e,esds;
        if(!next_box(m,&p,stsd.end,&e))return false;
        if(e.type!=TAG('m','p','4','a')||e.end-e.start<28)continue;
        if(!read_at(m,e.start+8,b,2)||b[0]||b[1])continue; /* version 0 only */
        if(find_box(m,e.start+28,e.end,TAG('e','s','d','s'),&esds)&&config(m,esds)){
            m->desc=i;return true;
        }
    }return false;
}
static bool table(dm_m4a*m,box b,uint32_t width,uint32_t*offset,uint32_t*count){
    uint8_t h[8];if(b.end-b.start<8||!read_at(m,b.start,h,8)||be32(h))return false;
    *offset=b.start+8;*count=be32(h+4);
    return *count&&*count<=(b.end-*offset)/width;
}
static bool parse_track(dm_m4a*m,box track){
    box media,handler,minf,stbl,stsd,stsz,stsc,stco;
    uint8_t h[12];
    if(!child(m,track,TAG('m','d','i','a'),&media)||
       !child(m,media,TAG('h','d','l','r'),&handler)||
       handler.end-handler.start<12||!read_at(m,handler.start,h,12)||be32(h+8)!=TAG('s','o','u','n')||
       !child(m,media,TAG('m','i','n','f'),&minf)||
       !child(m,minf,TAG('s','t','b','l'),&stbl)||
       !child(m,stbl,TAG('s','t','s','d'),&stsd)||!description(m,stsd)||
       !child(m,stbl,TAG('s','t','s','z'),&stsz)||
       !child(m,stbl,TAG('s','t','s','c'),&stsc)||
       stsz.end-stsz.start<12||!read_at(m,stsz.start,h,12)||be32(h))return false;
    m->fixed_size=be32(h+4);m->sample_count=be32(h+8);m->sizes_at=stsz.start+12;
    if(!m->sample_count||(!m->fixed_size&&m->sample_count>(stsz.end-m->sizes_at)/4))return false;
    if(!table(m,stsc,12,&m->mapping_at,&m->mapping_count))return false;
    if(child(m,stbl,TAG('s','t','c','o'),&stco))m->offsets64=false;
    else if(child(m,stbl,TAG('c','o','6','4'),&stco))m->offsets64=true;
    else return false;
    return table(m,stco,m->offsets64?8:4,&m->chunks_at,&m->chunk_count);
}
bool dm_m4a_open(dm_m4a*m,FILE*f){
    memset(m,0,sizeof *m);m->file=f;
    if(!f||fseek(f,0,SEEK_END))return false;
    long n=ftell(f);if(n<8||(uint64_t)n>0x7fffffff)return false;
    m->file_size=m->file_cursor=(uint32_t)n;
    box moov,track;
    if(!find_box(m,0,m->file_size,TAG('m','o','o','v'),&moov))return false;
    uint32_t p=moov.start;
    for(unsigned i=0;p<moov.end&&i<65536;i++){
        if(!next_box(m,&p,moov.end,&track))return false;
        if(track.type==TAG('t','r','a','k')&&parse_track(m,track))return true;
    }
    return false;
}
static bool read_map(dm_m4a*m,uint32_t idx,uint32_t*out){
    uint8_t x[12];
    if(idx>=m->mapping_count||!read_at(m,m->mapping_at+12*idx,x,12))return false;
    out[0]=be32(x);out[1]=be32(x+4);out[2]=be32(x+8);
    return out[0]&&out[1]&&out[2]==m->desc;
}
int dm_m4a_next(dm_m4a*m,uint8_t*out,size_t cap){
    if(m->sample_index>=m->sample_count)return 0;
    if(!m->remaining){
        uint32_t map[3],next[3];uint8_t x[8];
        if(++m->chunk_index>m->chunk_count||!read_map(m,m->mapping_index,map)||map[0]>m->chunk_index||
            (m->chunk_index==1&&map[0]!=1))return -1;
        if(m->mapping_index+1<m->mapping_count){
            if(!read_map(m,m->mapping_index+1,next)||next[0]<=map[0]||next[0]<m->chunk_index)return -1;
            if(next[0]==m->chunk_index){m->mapping_index++;memcpy(map,next,sizeof map);}
        }
        unsigned w=m->offsets64?8:4;
        if(!read_at(m,m->chunks_at+(m->chunk_index-1)*w,x,w)||(m->offsets64&&be32(x)))return -1;
        m->offset=be32(x+(m->offsets64?4:0));m->remaining=map[1];
    }
    uint32_t size=m->fixed_size;
    if(!size){
        if(m->sample_index<m->size_cache_start||m->sample_index-m->size_cache_start>=m->size_cache_count){
            m->size_cache_start=m->sample_index;
            m->size_cache_count=m->sample_count-m->sample_index;
            if(m->size_cache_count>sizeof m->size_cache/4)m->size_cache_count=sizeof m->size_cache/4;
            if(!read_at(m,m->sizes_at+4*m->sample_index,m->size_cache,m->size_cache_count*4))return -1;
        }
        size=be32(m->size_cache+4*(m->sample_index-m->size_cache_start));
    }
    if(!size||size>cap||size>INT_MAX||!read_at(m,m->offset,out,size))return -1;
    m->offset+=size;m->sample_index++;m->remaining--;return (int)size;
}
