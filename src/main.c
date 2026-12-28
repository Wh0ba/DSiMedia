// SPDX-License-Identifier: MIT
// DSiMedia, standalone media browser and audio player. No network, no NAND writes.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include "dm_ui.h"
#include "audio.h"
#include "gallery.h"
#include "playlist.h"
#ifndef HOST_TEST
#include <nds.h>
#include <fat.h>
#include "power_protocol.h"
#endif

#define TOP DM_UI_TOP
#define BOT DM_UI_BOTTOM
#define C_BG DM_UI_BG
#define C_PANEL DM_UI_PANEL
#define C_TEXT DM_UI_TEXT
#define C_MUTED DM_UI_MUTED
#define C_ACC DM_UI_ACCENT
#define C_TOP DM_UI_TOP_BG
#define C_WHITE DM_UI_TOP_TEXT
#define C_SOFT DM_UI_TOP_MUTED
#define C_WARN DM_UI_DANGER
#define ROWS 4u
#define MAX_ENTRIES 512u
#define THUMB_W 36
#define THUMB_H 22
#define PREVIEW_W 256
#define PREVIEW_H 134

enum screen_kind { MUSIC_FOLDERS, MUSIC_SAVED, MUSIC_QUEUE, PHOTO };
static enum screen_kind tab=MUSIC_FOLDERS;
static dm_playlist playlist;
static dm_folders folders,folder_backup;
static dm_gallery_entry entries[MAX_ENTRIES];
static char music_dir[DM_PATH_MAX],photo_dir[DM_PATH_MAX],sd_root[16],config[DM_PATH_MAX];
static char playing_path[DM_PATH_MAX+DM_NAME_MAX+2],preview_path[DM_GALLERY_PATH_MAX];
static char message[112]="Browse a folder, then tap Play all.";
static char current_name[DM_NAME_MAX+1];
static uint16_t preview_pixels[PREVIEW_W*PREVIEW_H];
static uint16_t thumbs[ROWS][THUMB_W*THUMB_H];
static uint8_t thumb_status[ROWS]; // 0 pending, 1 decoded, 2 folder/off/error
static unsigned entry_count,index_selected,offset;
static bool list_truncated,preview_valid,preview_requested,photo_nand;
static bool dirty_top=true,dirty_bottom=true,can_save=false,quit=false,audio_ready=false;
static unsigned failed_attempts;
static volatile uint32_t power_action;
#ifndef HOST_TEST
static void power_message(uint32_t value,void *unused){
    (void)unused;
    if(value==DSILINK_POWER_OFF||(value==DSILINK_POWER_EXIT&&!power_action))power_action=value;
}
#endif

static void status(const char *msg){
    snprintf(message,sizeof message,"%s",msg?msg:"");
    dirty_top=dirty_bottom=true;
}
static bool equal_ext(const char *name,const char *ext){
    const char *p=strrchr(name,'.');if(!p)return false;
    while(*p&&*ext){unsigned a=(unsigned char)*p++;if(a>='A'&&a<='Z')a+=32;if(a!=(unsigned char)*ext++)return false;}
    return !*p&&!*ext;
}
static bool is_audio(const char *name){
    unsigned c=dm_audio_codecs();
    return ((c&DM_MP3)&&equal_ext(name,".mp3"))||((c&DM_AAC)&&equal_ext(name,".aac"))||
           ((c&DM_M4A)&&(equal_ext(name,".m4a")||equal_ext(name,".mp4")||equal_ext(name,".3gp")))||
           ((c&DM_WAV)&&equal_ext(name,".wav"));
}
static bool path_join(const char *path,const char *name,char *dst,size_t cap){
    if(!path||!*path||!name||!*name||strchr(name,'/')||strchr(name,'\\')||!strcmp(name,".")||!strcmp(name,".."))return false;
    size_t len=strlen(path);int n=snprintf(dst,cap,"%s%s%s",path,path[len-1]=='/'?"":"/",name);
    return n>=0&&(size_t)n<cap;
}
static const char *basename_of(const char *path){
    const char *slash=strrchr(path,'/');return slash&&slash[1]?slash+1:path;
}
static unsigned lower_ascii(unsigned c){return c>='A'&&c<='Z'?c+32:c;}
static bool digit(unsigned c){return c>='0'&&c<='9';}
static int entrycmp(const void *av,const void *bv){
    const dm_gallery_entry *a=av,*b=bv;
    if(a->directory!=b->directory)return a->directory?-1:1;
    const unsigned char *x=(const unsigned char*)a->name,*y=(const unsigned char*)b->name;
    while(*x&&*y){
        if(digit(*x)&&digit(*y)){
            const unsigned char *xe=x,*ye=y;
            while(digit(*xe))xe++;
            while(digit(*ye))ye++;
            const unsigned char *xn=x,*yn=y;
            while(xn<xe&&*xn=='0')xn++;
            while(yn<ye&&*yn=='0')yn++;
            size_t nx=xe-xn,ny=ye-yn;
            if(nx!=ny)return nx<ny?-1:1;
            int c=memcmp(xn,yn,nx);if(c)return c;
            if(xe-x!=ye-y)return xe-x<ye-y?-1:1;
            x=xe;y=ye;continue;
        }
        unsigned u=lower_ascii(*x++),v=lower_ascii(*y++);
        if(u!=v)return u<v?-1:1;
    }
    return *x||*y?(*x?1:-1):strcmp(a->name,b->name);
}
static bool local_dir_exists(const char *path){
    DIR*d=opendir(path);if(!d)return false;closedir(d);return true;
}
static void clear_thumbs(void){memset(thumb_status,0,sizeof thumb_status);}
static unsigned count_items(void){
    switch(tab){
        case MUSIC_SAVED:return folders.count;
        case MUSIC_QUEUE:return playlist.count;
        default:return entry_count;
    }
}
static void select_index(unsigned i){
    unsigned n=count_items(),old=offset;
    index_selected=n?(i<n?i:n-1):0;
    if(index_selected<offset||index_selected>=offset+ROWS)offset=index_selected/ROWS*ROWS;
    if(!n)offset=0;
    if(offset!=old)clear_thumbs();
    dirty_bottom=true;if(tab==MUSIC_SAVED)dirty_top=true;
}
static void list_music(void){
    entry_count=0;list_truncated=false;
    DIR*d=opendir(music_dir);
    if(!d){status("Cannot open this SD folder.");return;}
    struct dirent *e;
    unsigned visited=0;
    while((e=readdir(d))){
        if(power_action||++visited>8192){list_truncated=true;break;}
        if(audio_ready&&(visited&15)==0)dm_audio_tick();
        const char *name=e->d_name;
        if(name[0]=='.'||strlen(name)>DM_GALLERY_NAME_MAX)continue;
        char full[DM_PATH_MAX+DM_NAME_MAX+2];
        if(!path_join(music_dir,name,full,sizeof full))continue;
        struct stat st;if(stat(full,&st))continue;
        bool dir=S_ISDIR(st.st_mode);
        if(!dir&&(!S_ISREG(st.st_mode)||!is_audio(name)))continue;
        if(entry_count==MAX_ENTRIES){list_truncated=true;continue;}
        strcpy(entries[entry_count].name,name);entries[entry_count++].directory=dir;
    }
    closedir(d);qsort(entries,entry_count,sizeof entries[0],entrycmp);
}
static int gallery_poll(void *unused){
    (void)unused;if(audio_ready)dm_audio_tick();return power_action!=0;
}
static void list_photo(void){
    entry_count=0;list_truncated=false;clear_thumbs();
    int n=dm_gallery_list(photo_dir,entries,MAX_ENTRIES,&list_truncated);
    if(n<0){status("Cannot read this photo folder.");return;}
    entry_count=(unsigned)n;qsort(entries,entry_count,sizeof entries[0],entrycmp);
}
static bool up_folder(char *dir,const char *root){
    size_t n=strlen(dir),rn=strlen(root);
    if(n<=rn)return false;
    while(n>rn&&dir[n-1]=='/')dir[--n]=0;
    char *p=strrchr(dir,'/');
    if(!p||p<dir+rn-1){snprintf(dir,DM_PATH_MAX,"%s",root);return true;}
    if((size_t)(p-dir)+1<=rn){snprintf(dir,DM_PATH_MAX,"%s",root);return true;}
    *p=0;return true;
}
static void photo_clear(void){
    preview_valid=false;preview_requested=false;preview_path[0]=0;dirty_top=true;
}
static void tab_switch(enum screen_kind t){
    if(t==tab)return;
    if(t==PHOTO){dm_audio_stop();photo_clear();status("Music stopped. Browse photos.");}
    tab=t;offset=index_selected=0;list_truncated=false;clear_thumbs();
    if(tab==MUSIC_FOLDERS)list_music();
    if(tab==PHOTO)list_photo();
    if(tab==MUSIC_QUEUE&&playlist.count)select_index(playlist.position);
    dirty_top=dirty_bottom=true;
}
static void save_current_folder(void){
    if(!can_save){status("Cannot write playlist settings on SD.");return;}
    folder_backup=folders;
    if(!dm_folders_add(&folders,music_dir)){status("Playlist list full or invalid folder.");return;}
    if(dm_folders_save(&folders,config)!=DM_OK){folders=folder_backup;status("Saving playlists failed.");return;}
    status("Folder saved to your playlists.");
}
static void remove_saved(void){
    if(index_selected>=folders.count||!can_save)return;
    folder_backup=folders;
    if(!dm_folders_remove(&folders,index_selected))return;
    if(dm_folders_save(&folders,config)!=DM_OK){folders=folder_backup;status("Removing playlist failed.");return;}
    select_index(index_selected);status("Playlist removed. Files untouched.");
}
static bool start_track(void){
    char path[sizeof playing_path];
    const char *name=dm_playlist_track(&playlist);
    if(!audio_ready||!name||!dm_playlist_path(&playlist,path,sizeof path)){status("No playable track selected.");return false;}
    snprintf(playing_path,sizeof playing_path,"%s",path);
    snprintf(current_name,sizeof current_name,"%s",name);
    bool ok=dm_audio_open(path);
    if(ok){status("Playing from SD.");}
    else status(dm_audio_error());
    if(tab==MUSIC_QUEUE)select_index(playlist.position);
    dirty_top=dirty_bottom=true;
    return ok;
}
static void start_folder(const char *path,const char *track){
    if(!audio_ready){status("Audio service not available.");return;}
    // Pause the old stream while scanning. Restore it if scan failed.
    bool was_playing=dm_audio_state()==DM_AUDIO_PLAYING;
    if(was_playing)dm_audio_pause(true);
    enum dm_result r=dm_playlist_scan(&playlist,path,dm_audio_codecs());
    if(r!=DM_OK){if(was_playing&&!power_action)dm_audio_pause(false);status(r==DM_EMPTY?"No supported tracks in folder.":"Could not read folder playlist.");return;}
    if(track){
        for(unsigned i=0;i<playlist.count;i++)if(!strcmp(playlist.names[i],track)){dm_playlist_select(&playlist,i);break;}
    }
    failed_attempts=0;start_track();
    if(playlist.truncated)status("Playlist limited to 512 tracks.");
    dirty_top=dirty_bottom=true;
}
static void auto_advance(void){
    dm_audio_status a=dm_audio_state();
    if(a!=DM_AUDIO_EOF&&a!=DM_AUDIO_ERROR)return;
    if(!playlist.count){dm_audio_stop();return;}
    if(a==DM_AUDIO_ERROR){
        // Never loop forever over corrupt/unsupported tracks, even on Repeat all/one.
        if(++failed_attempts>=playlist.count){dm_audio_stop();status("No more readable tracks.");return;}
    }else failed_attempts=0;
    if(!dm_playlist_next(&playlist,a==DM_AUDIO_EOF)){dm_audio_stop();status(a==DM_AUDIO_EOF?"Playlist finished.":"No more readable tracks.");return;}
    start_track();
}
static void skip_track(bool next){
    if(!playlist.count){status("First choose a playlist or a track.");return;}
    bool moved=next?dm_playlist_next(&playlist,false):dm_playlist_previous(&playlist);
    if(!moved){if(!next&&dm_audio_elapsed_ms()>0)start_track();else status(next?"End of playlist.":"Start of playlist.");return;}
    failed_attempts=0;start_track();
}
static void play_toggle(void){
    dm_audio_status s=dm_audio_state();
    if(s==DM_AUDIO_PLAYING){dm_audio_pause(true);status("Paused.");}
    else if(s==DM_AUDIO_PAUSED){dm_audio_pause(false);status("Playing from SD.");}
    else if(playlist.count){failed_attempts=0;start_track();}
    else if(tab==MUSIC_FOLDERS)start_folder(music_dir,NULL);
    else if(tab==MUSIC_SAVED&&index_selected<folders.count)start_folder(folders.path[index_selected],NULL);
    else status("Choose a folder or a track first.");
    dirty_top=dirty_bottom=true;
}
static void repeat_cycle(void){
    playlist.repeat=(enum dm_repeat)((playlist.repeat+1)%3);dirty_top=dirty_bottom=true;
}
static void shuffle_toggle(void){
    dm_playlist_shuffle(&playlist,!playlist.shuffle);
    if(tab==MUSIC_QUEUE)select_index(playlist.position);
    dirty_bottom=true;
}
static void photo_switch_volume(void){
    if(!photo_nand&&!dm_gallery_nand_available()){status("Camera NAND unavailable in this mode.");return;}
    photo_nand=!photo_nand;
    const char *root=photo_nand?dm_gallery_nand_root():sd_root;
    if(!root||!*root){photo_nand=false;root=sd_root;}
    snprintf(photo_dir,sizeof photo_dir,"%s",root);
    offset=index_selected=0;photo_clear();list_photo();
    status(photo_nand?"Camera NAND (read only).":"SD image browser.");
}
static void open_item(unsigned i){
    if(i>=count_items())return;
    select_index(i);
    if(tab==MUSIC_SAVED){start_folder(folders.path[i],NULL);return;}
    if(tab==MUSIC_QUEUE){
        if(dm_playlist_select(&playlist,playlist.order[i])){failed_attempts=0;start_track();}
        return;
    }
    dm_gallery_entry *e=&entries[i];
    char *dir=tab==PHOTO?photo_dir:music_dir;
    if(e->directory){
        char next[DM_PATH_MAX];
        if(!path_join(dir,e->name,next,sizeof next)){status("Folder path too long.");return;}
        snprintf(dir,DM_PATH_MAX,"%s",next);offset=index_selected=0;
        if(tab==PHOTO){photo_clear();list_photo();}
        else list_music();
        dirty_top=dirty_bottom=true;
    }else if(tab==PHOTO){
        if(!dm_gallery_join(photo_dir,e->name,preview_path,sizeof preview_path)){status("Image path too long.");return;}
        preview_valid=false;preview_requested=true;
        status("Loading photo...");
    }else start_folder(music_dir,e->name);
}
static void go_up(void){
    if(tab==MUSIC_FOLDERS&&up_folder(music_dir,sd_root)){offset=index_selected=0;list_music();dirty_top=dirty_bottom=true;}
    if(tab==PHOTO&&up_folder(photo_dir,photo_nand?dm_gallery_nand_root():sd_root)){offset=index_selected=0;photo_clear();list_photo();dirty_top=dirty_bottom=true;}
}
static void step_selection(int delta){
    unsigned n=count_items();if(!n)return;
    int i=(int)index_selected+delta;
    if(i<0)i=0;
    if(i>=(int)n)i=(int)n-1;
    select_index((unsigned)i);
}
static const char *state_text(void){
    switch(dm_audio_state()){case DM_AUDIO_PLAYING:return "PLAYING";case DM_AUDIO_PAUSED:return "PAUSED";
        case DM_AUDIO_EOF:return "FINISHED";case DM_AUDIO_ERROR:return "ERROR";default:return "STOPPED";}
}
static void folder_icon(int y){
    dm_ui_round(BOT,10,y+5,18,14,2,DM_UI_RGB(231,177,70));
    dm_ui_round(BOT,10,y+3,9,6,2,DM_UI_RGB(231,177,70));
}
static void music_icon(int y){
    dm_ui_rect(BOT,17,y+5,2,13,C_ACC);dm_ui_rect(BOT,19,y+5,7,4,C_ACC);dm_ui_round(BOT,11,y+15,8,6,3,C_ACC);
}
static void page_label(void){
    unsigned n=count_items();char s[32];
    snprintf(s,sizeof s,"%u/%u",n?index_selected+1:0,n);
    dm_ui_text_fit(BOT,209,29,45,s,C_MUTED,1);
}
static void label_button(int x,int y,int w,int h,const char *text,bool active){
    dm_ui_button(BOT,x,y,w,h,text,active);
}
static void draw_top(void){
    dm_ui_begin(TOP,C_TOP);
    dm_ui_text(TOP,10,8,"DSiMedia",C_WHITE,2);
    dm_ui_text(TOP,126,12,tab==PHOTO?"PHOTO GALLERY":state_text(),C_SOFT,1);
    dm_ui_rect(TOP,0,30,256,1,DM_UI_RGB(68,94,105));
    if(tab==PHOTO){
        if(preview_valid){uint16_t *p=dm_ui_pixels(TOP);memcpy(p+32*256,preview_pixels,sizeof preview_pixels);}
        else{
            dm_ui_round(TOP,12,40,232,122,8,DM_UI_RGB(27,42,53));
            dm_ui_rect(TOP,82,62,92,65,DM_UI_RGB(79,112,121));dm_ui_rect(TOP,86,66,84,57,DM_UI_RGB(30,49,58));
            dm_ui_round(TOP,114,80,15,15,7,DM_UI_RGB(235,187,86));
            dm_ui_text(TOP,44,139,"Tap a photo to preview.",C_SOFT,1);
        }
        dm_ui_round(TOP,4,167,248,24,5,DM_UI_RGB(25,39,49));
        dm_ui_text_fit(TOP,10,170,236,preview_valid?basename_of(preview_path):message,C_WHITE,1);
        dm_ui_text_fit(TOP,10,181,236,photo_nand?"CAMERA - READ ONLY":photo_dir,C_SOFT,1);
        return;
    }
    // Album-art placeholder is a stylized original record, not a claim of embedded art.
    dm_ui_round(TOP,10,42,72,72,8,DM_UI_RGB(28,44,56));
    dm_ui_round(TOP,17,49,58,58,29,DM_UI_RGB(60,91,99));
    dm_ui_round(TOP,23,55,46,46,23,DM_UI_RGB(19,31,41));
    dm_ui_round(TOP,37,69,18,18,9,DM_UI_RGB(62,190,172));
    dm_ui_round(TOP,43,75,6,6,3,C_TOP);
    dm_ui_text(TOP,92,44,current_name[0]?"NOW PLAYING":"YOUR MUSIC",C_SOFT,1);
    dm_ui_text_fit(TOP,92,58,154,current_name[0]?current_name:"Choose a folder",C_WHITE,1);
    dm_ui_text_fit(TOP,92,71,154,playlist.folder[0]?basename_of(playlist.folder):"On your SD card",C_SOFT,1);
    char line[42];
    uint32_t elapsed_ms=dm_audio_elapsed_ms(), duration_ms=dm_audio_duration_ms();
    uint32_t sec=elapsed_ms/1000,duration=duration_ms/1000;
    if(duration_ms)snprintf(line,sizeof line,"%02lu:%02lu / ~%02lu:%02lu",(unsigned long)(sec/60),(unsigned long)(sec%60),(unsigned long)(duration/60),(unsigned long)(duration%60));
    else snprintf(line,sizeof line,"%02lu:%02lu   %lu Hz",(unsigned long)(sec/60),(unsigned long)(sec%60),(unsigned long)dm_audio_sample_rate());
    dm_ui_text_fit(TOP,92,89,154,playlist.count?line:"MP3 / AAC",C_WHITE,1);
    snprintf(line,sizeof line,"%u of %u tracks",playlist.count?playlist.position+1:0,playlist.count);
    dm_ui_text(TOP,12,123,line,C_SOFT,1);
    dm_ui_round(TOP,12,135,232,8,4,DM_UI_RGB(50,74,84));
    if(duration_ms){unsigned progress=(unsigned)(elapsed_ms>duration_ms?232u:((uint64_t)232u*elapsed_ms/duration_ms));if(progress)dm_ui_round(TOP,12,135,(int)progress,8,4,DM_UI_RGB(60,190,172));}
    else if(playlist.count)dm_ui_round(TOP,12,135,(int)(232u*(playlist.position+1)/playlist.count),8,4,DM_UI_RGB(60,190,172));
    dm_ui_text(TOP,12,148,duration_ms?"Est. track progress":"Queue progress",C_SOFT,1);
    dm_ui_text_fit(TOP,12,159,232,message,C_WHITE,1);
    if(tab==MUSIC_FOLDERS)dm_ui_text_fit(TOP,12,169,232,music_dir,C_SOFT,1);
    else if(tab==MUSIC_SAVED&&index_selected<folders.count)dm_ui_text_fit(TOP,12,169,232,folders.path[index_selected],C_SOFT,1);
    dm_ui_text_fit(TOP,12,180,232,"Abdulwahab Fanar - github.com/Wh0ba",C_SOFT,1);
}
static void draw_bottom(void){
    dm_ui_begin(BOT,C_BG);
    const char *tabs[]={"Folders","Saved","Queue","Photos"};
    for(unsigned i=0;i<4;i++)label_button(3+63*(int)i,3,61,20,tabs[i],tab==(enum screen_kind)i);
    if(tab==MUSIC_FOLDERS){
        label_button(3,26,34,17,"Up",false);
        label_button(38,26,77,17,"Play all",true);
        label_button(116,26,83,17,"Save folder",false);
    }else if(tab==MUSIC_SAVED){
        label_button(3,26,102,17,"Play folder",true);
        label_button(108,26,90,17,"Remove",false);
    }else if(tab==MUSIC_QUEUE){
        dm_ui_text_fit(BOT,6,29,197,playlist.count?basename_of(playlist.folder):"No active playlist",C_MUTED,1);
    }else{
        label_button(3,26,34,17,"Up",false);
        label_button(38,26,93,17,photo_nand?"SD photos":"Camera NAND",true);
        dm_ui_text_fit(BOT,138,29,66,photo_nand?"Read only":"SD card",C_MUTED,1);
    }
    page_label();
    unsigned n=count_items();
    for(unsigned i=0;i<ROWS;i++){
        unsigned j=offset+i;int y=46+(int)i*23;
        bool selected=j==index_selected&&j<n;
        dm_ui_round(BOT,3,y,250,21,4,selected?DM_UI_RGB(203,232,225):C_PANEL);
        if(j>=n)continue;
        if(selected)dm_ui_rect(BOT,4,y+3,3,15,C_ACC);
        const char *name="";
        if(tab==MUSIC_SAVED){folder_icon(y);name=basename_of(folders.path[j]);}
        else if(tab==MUSIC_QUEUE){music_icon(y);name=playlist.names[playlist.order[j]];}
        else {
            name=entries[j].name;
            if(entries[j].directory)folder_icon(y);
            else if(tab==PHOTO&&thumb_status[i]==1){
                uint16_t *p=dm_ui_pixels(BOT);
                for(unsigned k=0;k<THUMB_H-2;k++)memcpy(p+(y+k)*256+8,thumbs[i]+k*THUMB_W,THUMB_W*sizeof(uint16_t));
            }else if(tab==PHOTO){dm_ui_round(BOT,9,y+3,29,15,3,DM_UI_RGB(113,143,146));}
            else music_icon(y);
        }
        int left=tab==PHOTO?49:35;
        dm_ui_text_fit(BOT,left,y+7,251-left-10,name,C_TEXT,1);
        if(tab==MUSIC_QUEUE&&j==playlist.position)dm_ui_text(BOT,240,y+7,">",C_ACC,1);
    }
    if(!n)dm_ui_text_fit(BOT,12,71,232,tab==MUSIC_SAVED?"Save a music folder to start.":tab==MUSIC_QUEUE?"Play a folder to start.":"Empty folder",C_MUTED,1);
    if(tab==PHOTO){
        label_button(3,141,78,22,"< Page",false);
        label_button(83,141,90,22,"Open",true);
        label_button(175,141,78,22,"Page >",false);
        dm_ui_text_fit(BOT,6,171,244,list_truncated?"512 entries shown. Narrow folder.":photo_dir,C_MUTED,1);
        dm_ui_text(BOT,6,183,"B: up   L/R: page   START: exit",C_MUTED,1);
    }else{
        label_button(3,141,54,23,"Prev",false);
        label_button(59,141,92,23,dm_audio_state()==DM_AUDIO_PLAYING?"Pause":"Play",true);
        label_button(153,141,51,23,"Next",false);
        label_button(206,141,47,23,"Stop",false);
        const char *repeat=playlist.repeat==DM_REPEAT_ONE?"Repeat 1":playlist.repeat==DM_REPEAT_ALL?"Repeat all":"Repeat off";
        label_button(3,167,74,22,repeat,playlist.repeat!=DM_REPEAT_OFF);
        label_button(79,167,76,22,playlist.shuffle?"Shuffle on":"Shuffle",playlist.shuffle);
        label_button(157,167,24,22,"-",false);
        char vol[16];snprintf(vol,sizeof vol,"%u%%",dm_audio_volume());
        dm_ui_text_fit(BOT,183,175,43,vol,C_MUTED,1);
        label_button(229,167,24,22,"+",false);
    }
}
static void touch_at(int x,int y){
    if(y>=3&&y<23){unsigned t=(unsigned)(x<3?0:x-3)/63;if(t<4)tab_switch((enum screen_kind)t);return;}
    if(y>=26&&y<43){
        if(tab==MUSIC_FOLDERS){if(x<38)go_up();else if(x<116)start_folder(music_dir,NULL);else if(x<200)save_current_folder();}
        else if(tab==MUSIC_SAVED){if(x<107)open_item(index_selected);else if(x<200)remove_saved();}
        else if(tab==PHOTO){if(x<38)go_up();else if(x<132)photo_switch_volume();}
        return;
    }
    if(y>=46&&y<138){unsigned i=(unsigned)(y-46)/23;open_item(offset+i);return;}
    if(y>=141&&y<164){
        if(tab==PHOTO){if(x<82)step_selection(-(int)ROWS);else if(x<174)open_item(index_selected);else step_selection((int)ROWS);}
        else {if(x<58)skip_track(false);else if(x<152)play_toggle();else if(x<205)skip_track(true);else {dm_audio_stop();status("Stopped.");}}
        return;
    }
    if(tab!=PHOTO&&y>=167&&y<189){
        if(x<78)repeat_cycle();else if(x<156)shuffle_toggle();
        else if(x<183){unsigned v=dm_audio_volume();dm_audio_set_volume(v>10?v-10:0);dirty_bottom=true;}
        else if(x>=228){unsigned v=dm_audio_volume();dm_audio_set_volume(v<90?v+10:100);dirty_bottom=true;}
    }
}
static void process_photo_work(void){
    if(tab!=PHOTO)return;
    if(preview_requested){
        preview_requested=false;preview_valid=dm_gallery_read_image(preview_path,preview_pixels,PREVIEW_W,PREVIEW_H);
        status(preview_valid?"Photo preview":"Could not decode image.");
        return;
    }
    // One thumbnail per UI iteration; never call decoder in interrupt/audio callback.
    for(unsigned i=0;i<ROWS;i++){
        unsigned j=offset+i;
        if(j>=entry_count||thumb_status[i])continue;
        if(entries[j].directory){thumb_status[i]=2;continue;}
        char path[DM_GALLERY_PATH_MAX];
        thumb_status[i]=dm_gallery_join(photo_dir,entries[j].name,path,sizeof path)&&dm_gallery_read_image(path,thumbs[i],THUMB_W,THUMB_H)?1:2;
        dirty_bottom=true;break;
    }
}
#ifndef HOST_TEST
static void input(void){
    scanKeys();unsigned k=keysDown(),repeat=keysDownRepeat();
    if(k&KEY_START){quit=true;return;}
    if(k&KEY_SELECT)tab_switch((enum screen_kind)((tab+1)%4));
    if(repeat&KEY_UP)step_selection(-1);
    if(repeat&KEY_DOWN)step_selection(1);
    if(repeat&KEY_LEFT)step_selection(-(int)ROWS);
    if(repeat&KEY_RIGHT)step_selection((int)ROWS);
    if(k&KEY_A)open_item(index_selected);
    if(k&KEY_B)go_up();
    if(k&KEY_X){if(tab==PHOTO)photo_switch_volume();else play_toggle();}
    if(k&KEY_Y){if(tab==MUSIC_FOLDERS)save_current_folder();else if(tab==MUSIC_SAVED)remove_saved();else if(tab==PHOTO)open_item(index_selected);else shuffle_toggle();}
    if(k&KEY_L){if(tab==PHOTO)step_selection(-(int)ROWS);else skip_track(false);}
    if(k&KEY_R){if(tab==PHOTO)step_selection((int)ROWS);else skip_track(true);}
    if(k&KEY_TOUCH){touchPosition pos;touchRead(&pos);touch_at(pos.px,pos.py);}
}
static void show_fatal(const char *why){
    dm_ui_begin(TOP,C_TOP);dm_ui_text(TOP,12,16,"DSiMedia",C_WHITE,2);
    dm_ui_text_fit(TOP,12,52,232,why,C_WHITE,1);dm_ui_text(TOP,12,73,"START to exit.",C_SOFT,1);
    dm_ui_present(TOP);
    while(!power_action){cothread_yield_irq(IRQ_VBLANK);scanKeys();if(keysDown()&KEY_START)break;}
}
static void shut_down(void){
    if(audio_ready)dm_audio_stop();
    dm_gallery_shutdown();
    dm_playlist_destroy(&playlist);
    if(power_action!=DSILINK_POWER_OFF)return;
    dm_ui_begin(TOP,C_TOP);dm_ui_text(TOP,12,78,"Powering off",C_WHITE,2);dm_ui_text(TOP,12,104,"Media files closed.",C_SOFT,1);dm_ui_present(TOP);
    while(!fifoSendValue32(FIFO_PM,PM_REQ_SHUTDOWN))cothread_yield_irq(IRQ_VBLANK);
    for(;;)cothread_yield_irq(IRQ_VBLANK);
}
int main(void){
    defaultExceptionHandler();fifoSetValue32Handler(DSILINK_POWER_CHANNEL,power_message,NULL);
    dm_ui_init();keysSetRepeat(20,5);dm_playlist_init(&playlist,0x593d51u);
    #ifndef DSI_MEDIA_TEST_DS_MODE
    if(!isDSiMode()){show_fatal("DSi mode and SD card required.");shut_down();return 0;}
#endif
    if(!fatInitDefault()){show_fatal("SD card or DLDI unavailable.");shut_down();return 0;}
    snprintf(sd_root,sizeof sd_root,"%s",local_dir_exists("sd:/")?"sd:/":"fat:/");
    if(!local_dir_exists(sd_root)){show_fatal("No readable SD card.");shut_down();return 0;}
    snprintf(music_dir,sizeof music_dir,"%s",sd_root);snprintf(photo_dir,sizeof photo_dir,"%s",sd_root);
    char app_dir[DM_PATH_MAX];snprintf(app_dir,sizeof app_dir,"%sDSiMedia",sd_root);
    if((mkdir(app_dir,0777)==0||errno==EEXIST)&&path_join(app_dir,"playlists.txt",config,sizeof config)){
        can_save=true;
        if(dm_folders_load(&folders,config)!=DM_OK)status("Could not read saved playlists.");
    }
    if(power_action){shut_down();return 0;}
    dm_gallery_set_poll(gallery_poll,NULL);dm_playlist_set_poll(gallery_poll,NULL);
#ifndef DSI_MEDIA_TEST_DS_MODE
    dm_gallery_init();
    if(!setCpuClock(true))status("CPU boost unavailable; playback may be slower.");
#endif
    audio_ready=dm_audio_init();
    list_music();unsigned frames=0;
    while(!quit&&!power_action){
        cothread_yield_irq(IRQ_VBLANK);
        dm_audio_tick();if(tab!=PHOTO)auto_advance();
        input();if(quit||power_action)break;
        if(++frames>=15){frames=0;dirty_top=true;}
        if(dirty_top){draw_top();dm_ui_present(TOP);dirty_top=false;dm_audio_tick();}
        if(dirty_bottom){draw_bottom();dm_ui_present(BOT);dirty_bottom=false;dm_audio_tick();}
        process_photo_work();
    }
    shut_down();return 0;
}
#endif
