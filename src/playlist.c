#include "playlist.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int (*scan_poll)(void *);
static void *scan_ctx;
void dm_playlist_set_poll(int (*fn)(void *),void *ctx){scan_poll=fn;scan_ctx=ctx;}

static unsigned lower_ascii(unsigned c) { return c>='A' && c<='Z' ? c+32 : c; }
static bool digit(unsigned c) { return c>='0'&&c<='9'; }
static int namecmp(const void *av,const void *bv) {
    const unsigned char *a=av,*b=bv;
    const unsigned char *orig_a=a,*orig_b=b;
    while (*a&&*b) {
        if (digit(*a)&&digit(*b)) {
            const unsigned char *ae=a,*be=b;
            while (digit(*ae)) ae++;
            while (digit(*be)) be++;
            const unsigned char *an=a,*bn=b;
            while (an<ae&&*an=='0') an++;
            while (bn<be&&*bn=='0') bn++;
            size_t na=ae-an,nb=be-bn;
            if(na!=nb) return na<nb?-1:1;
            int v=memcmp(an,bn,na);
            if(v) return v;
            if(ae-a!=be-b) return (ae-a)<(be-b)?-1:1;
            a=ae;b=be;continue;
        }
        unsigned x=lower_ascii(*a++),y=lower_ascii(*b++);
        if(x!=y) return x<y?-1:1;
    }
    if(*a||*b) return *a?1:-1;
    return strcmp((const char*)orig_a,(const char*)orig_b);
}
static bool ext_eq(const char *name,const char *ext){
    const char *n=strrchr(name,'.');
    if(!n) return false;
    while(*n&&*ext) if(lower_ascii((unsigned char)*n++)!=(unsigned char)*ext++) return false;
    return !*n&&!*ext;
}
static bool supported(const char *n,unsigned codecs){
    return ((codecs&DM_MP3)&&ext_eq(n,".mp3"))||
           ((codecs&DM_AAC)&&ext_eq(n,".aac"))||
           ((codecs&DM_M4A)&&(ext_eq(n,".m4a")||ext_eq(n,".mp4")||ext_eq(n,".3gp")))||
           ((codecs&DM_WAV)&&ext_eq(n,".wav"));
}
static bool join(const char *dir,const char *n,char *out,size_t capacity){
    size_t len=strlen(dir);
    if(!len||!capacity) return false;
    int z=snprintf(out,capacity,"%s%s%s",dir,dir[len-1]=='/'?"":"/",n);
    return z>=0&&(size_t)z<capacity;
}
static bool copy_folder(char *out,const char *path){
    if(!path) return false;
    size_t n=strlen(path);
    if(!n||n>=DM_PATH_MAX) return false;
    for(size_t i=0;i<n;i++) if((unsigned char)path[i]<32||path[i]=='\\') return false;
    const char *start=path;
    // Refuse traversal explicitly. SD: and fat: are acceptable DSi mount names.
    for(const char *q=path;;q++) if(!*q||*q=='/'){
        size_t k=q-start;
        if((k==1&&start[0]=='.')||(k==2&&start[0]=='.'&&start[1]=='.')) return false;
        if(!*q) break;
        start=q+1;
    }
    while(n>1&&path[n-1]=='/'&&path[n-2]!=':') n--;
    memcpy(out,path,n);out[n]=0;return true;
}
static uint32_t random32(dm_playlist*p){uint32_t n=p->rng;n^=n<<13;n^=n>>17;n^=n<<5;return p->rng=n;}
void dm_playlist_init(dm_playlist*p,uint32_t seed){memset(p,0,sizeof *p);p->rng=seed?seed:0x9e3779b9u;}
void dm_playlist_destroy(dm_playlist*p){free(p->names);memset(p,0,sizeof *p);}
static void order(dm_playlist*p,unsigned current){
    for(unsigned i=0;i<p->count;i++)p->order[i]=(uint16_t)i;
    if(p->shuffle&&p->count){
        p->order[0]=(uint16_t)current;p->order[current]=0;
        for(unsigned i=p->count;i>2;i--){
            unsigned j=1+random32(p)%(i-1);
            uint16_t tmp=p->order[i-1];p->order[i-1]=p->order[j];p->order[j]=tmp;
        }
        p->position=0;
    }else p->position=current;
}
enum dm_result dm_playlist_scan(dm_playlist*p,const char*folder,unsigned codecs){
    char path[DM_PATH_MAX],full[DM_PATH_MAX+DM_NAME_MAX+2];
    if(!copy_folder(path,folder))return DM_BAD_PATH;
    DIR*d=opendir(path);if(!d)return DM_IO;
    char (*names)[DM_NAME_MAX+1]=malloc(DM_MAX_TRACKS*sizeof *names);
    if(!names){closedir(d);return DM_NOMEM;}
    unsigned count=0,scanned=0;bool truncated=false;
    struct dirent*e;
    for(;;){
        errno=0;e=readdir(d);if(!e){if(errno){free(names);closedir(d);return DM_IO;}break;}
        if(++scanned>8192){truncated=true;break;}
        if(scan_poll&&(scanned==1||(scanned&31u)==0)&&scan_poll(scan_ctx)){free(names);closedir(d);return DM_IO;}
        const char*n=e->d_name;
        if(n[0]=='.'||strlen(n)>DM_NAME_MAX||!supported(n,codecs)||!join(path,n,full,sizeof full))continue;
        struct stat st;
        if(stat(full,&st)||!S_ISREG(st.st_mode)) continue;
        if(count==DM_MAX_TRACKS){truncated=true;break;}
        strcpy(names[count++],n);
    }
    closedir(d);if(!count){free(names);return DM_EMPTY;}
    qsort(names,count,sizeof *names,namecmp);
    free(p->names);p->names=names;strcpy(p->folder,path);p->count=count;p->truncated=truncated;
    order(p,p->shuffle?random32(p)%p->count:0);return DM_OK;
}
const char *dm_playlist_track(const dm_playlist*p){return p->count&&p->position<p->count?p->names[p->order[p->position]]:NULL;}
bool dm_playlist_path(const dm_playlist*p,char*out,size_t capacity){
    const char*n=dm_playlist_track(p);return n&&join(p->folder,n,out,capacity);
}
bool dm_playlist_select(dm_playlist*p,unsigned sorted_index){
    if(sorted_index>=p->count)return false;
    for(unsigned i=0;i<p->count;i++)if(p->order[i]==sorted_index){p->position=i;return true;}
    return false;
}
void dm_playlist_shuffle(dm_playlist*p,bool enable){
    if(p->shuffle==enable)return;
    unsigned current=p->count&&p->position<p->count?p->order[p->position]:0;
    p->shuffle=enable;order(p,current);
}
bool dm_playlist_next(dm_playlist*p,bool natural_end){
    if(!p->count||p->position>=p->count)return false;
    if(natural_end&&p->repeat==DM_REPEAT_ONE)return true;
    if(p->position+1<p->count){p->position++;return true;}
    if(p->repeat==DM_REPEAT_ALL){p->position=0;return true;}
    return false;
}
bool dm_playlist_previous(dm_playlist*p){
    if(!p->count||p->position>=p->count)return false;
    if(p->position){p->position--;return true;}
    if(p->repeat==DM_REPEAT_ALL){p->position=p->count-1;return true;}
    return false;
}
static bool sd_folder(const char *path){return !strncmp(path,"sd:/",4)||!strncmp(path,"fat:/",5);}
static bool same_fat_path(const char*a,const char*b){
    while(*a&&*b)if(lower_ascii((unsigned char)*a++)!=lower_ascii((unsigned char)*b++))return false;
    return !*a&&!*b;
}
bool dm_folders_add(dm_folders*f,const char*path){
    char dir[DM_PATH_MAX];
    if(!copy_folder(dir,path)||!sd_folder(dir))return false;
    for(unsigned i=0;i<f->count;i++) if(same_fat_path(f->path[i],dir))return true;
    if(f->count>=DM_MAX_FOLDERS)return false;
    strcpy(f->path[f->count++],dir);return true;
}
bool dm_folders_remove(dm_folders*f,unsigned i){
    if(i>=f->count)return false;
    if(i+1<f->count)memmove(f->path[i],f->path[i+1],(f->count-i-1)*sizeof f->path[0]);
    f->count--;return true;
}
enum dm_result dm_folders_load(dm_folders*f,const char*file){
    if(!file||strlen(file)>=DM_PATH_MAX)return DM_BAD_PATH;
    FILE*fp=fopen(file,"r");
    if(!fp&&errno==ENOENT){
        char backup[DM_PATH_MAX+5];snprintf(backup,sizeof backup,"%s.bak",file);
        fp=fopen(backup,"r");
        if(!fp&&errno==ENOENT){f->count=0;return DM_OK;}
    }
    if(!fp)return DM_IO;
    dm_folders *temp=calloc(1,sizeof *temp);
    if(!temp){fclose(fp);return DM_NOMEM;}
    char line[DM_PATH_MAX+2];
    enum dm_result result=DM_OK;
    while(fgets(line,sizeof line,fp)){
        size_t n=strlen(line);
        if(n&&line[n-1]=='\n')line[--n]=0;
        else if(!feof(fp)){result=DM_BAD_PATH;break;}
        if(n&&line[n-1]=='\r')line[--n]=0;
        if(n&&!dm_folders_add(temp,line)){result=DM_BAD_PATH;break;}
    }
    if(ferror(fp))result=DM_IO;
    fclose(fp);
    if(result==DM_OK)*f=*temp;
    free(temp);return result;
}
enum dm_result dm_folders_save(const dm_folders*f,const char*file){
    char tmp[DM_PATH_MAX+5],backup[DM_PATH_MAX+5];
    if(!file||strlen(file)>=DM_PATH_MAX||f->count>DM_MAX_FOLDERS)return DM_BAD_PATH;
    for(unsigned i=0;i<f->count;i++){
        char dir[DM_PATH_MAX];
        if(!memchr(f->path[i],0,DM_PATH_MAX)||!copy_folder(dir,f->path[i])||!sd_folder(dir))return DM_BAD_PATH;
    }
    snprintf(tmp,sizeof tmp,"%s.tmp",file);snprintf(backup,sizeof backup,"%s.bak",file);
    FILE*fp=fopen(tmp,"w");if(!fp)return DM_IO;
    bool ok=true;
    for(unsigned i=0;i<f->count;i++)if(fprintf(fp,"%s\n",f->path[i])<0){ok=false;break;}
    if(fclose(fp)!=0)ok=false;
    if(!ok){remove(tmp);return DM_IO;}
    // FAT implementations may refuse to rename onto an existing file.
    struct stat st;
    bool had_old=stat(file,&st)==0;
    if(had_old){
        remove(backup);
        if(rename(file,backup)!=0){remove(tmp);return DM_IO;}
    }else if(errno!=ENOENT){remove(tmp);return DM_IO;}
    if(rename(tmp,file)!=0){
        if(had_old)rename(backup,file);
        remove(tmp);return DM_IO;
    }
    remove(backup);
    return DM_OK;
}
