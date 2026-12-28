// SPDX-License-Identifier: MIT
// Host UI integration: real playlist, raster and image decoder; mock audio state
// to isolate UI transitions from codec/device timing.
#include "../src/main.c"
#include <assert.h>

static dm_audio_status mock_state;
static unsigned mock_opens,mock_volume=80;
static char mock_path[DM_PATH_MAX+DM_NAME_MAX+2];
bool dm_audio_init(void){return true;}
bool dm_audio_open(const char *path){snprintf(mock_path,sizeof mock_path,"%s",path);mock_state=DM_AUDIO_PLAYING;mock_opens++;return true;}
void dm_audio_tick(void){}
void dm_audio_pause(bool pause){if(mock_state==DM_AUDIO_PLAYING||mock_state==DM_AUDIO_PAUSED)mock_state=pause?DM_AUDIO_PAUSED:DM_AUDIO_PLAYING;}
void dm_audio_stop(void){mock_state=DM_AUDIO_IDLE;}
dm_audio_status dm_audio_state(void){return mock_state;}
const char *dm_audio_error(void){return "Invalid track";}
uint32_t dm_audio_elapsed_ms(void){return mock_state==DM_AUDIO_PLAYING||mock_state==DM_AUDIO_PAUSED?123000:0;}
uint32_t dm_audio_duration_ms(void){return 246000;}
uint32_t dm_audio_sample_rate(void){return 44100;}
uint8_t dm_audio_channels(void){return 2;}
unsigned dm_audio_codecs(void){return DM_MP3|DM_AAC|DM_M4A;}
void dm_audio_set_volume(unsigned v){mock_volume=v;}
unsigned dm_audio_volume(void){return mock_volume;}
static void tap_entry(const char *name){
    for(unsigned i=0;i<entry_count;i++)if(!strcmp(entries[i].name,name)){
        select_index(i);touch_at(110,46+(int)(i-offset)*23+10);return;
    }
    assert(!"entry missing");
}
static void ppm(int screen,const char *prefix,const char *name){
    char filename[1024];assert(snprintf(filename,sizeof filename,"%s/%s.ppm",prefix,name)>0);
    FILE*f=fopen(filename,"wb");assert(f);fprintf(f,"P6\n256 192\n255\n");
    const uint16_t*p=dm_ui_pixels(screen);
    for(unsigned i=0;i<256*192;i++){
        unsigned v=p[i];unsigned char rgb[3]={(v&31)*255/31,((v>>5)&31)*255/31,((v>>10)&31)*255/31};
        assert(fwrite(rgb,1,3,f)==3);
    }
    assert(fclose(f)==0);
}
int main(int argc,char **argv){
    assert(argc==2);
    dm_ui_init();dm_playlist_init(&playlist,0x1234);
    strcpy(sd_root,"sd:/");strcpy(music_dir,sd_root);strcpy(photo_dir,sd_root);
    strcpy(config,"sd:/DSiMedia/playlists.txt");
    assert(local_dir_exists(sd_root));can_save=true;audio_ready=dm_audio_init();
    assert(dm_gallery_init());dm_gallery_set_poll(gallery_poll,NULL);
    dm_playlist_set_poll(gallery_poll,NULL);
    list_music();tap_entry("Music");assert(!strcmp(music_dir,"sd:/Music"));
    assert(entry_count==3);
    touch_at(150,34);assert(folders.count==1);
    dm_folders saved={0};assert(dm_folders_load(&saved,config)==DM_OK&&saved.count==1);
    touch_at(80,34);assert(playlist.count==3&&strstr(mock_path,"Track1.mp3"));
    touch_at(122,153);assert(mock_state==DM_AUDIO_PAUSED);
    touch_at(122,153);assert(mock_state==DM_AUDIO_PLAYING);
    touch_at(170,177);assert(mock_volume==70);touch_at(240,177);assert(mock_volume==80);
    touch_at(174,152);assert(strstr(mock_path,"Track2.aac"));
    mock_state=DM_AUDIO_EOF;auto_advance();assert(strstr(mock_path,"Track10.m4a"));
    repeat_cycle();repeat_cycle();assert(playlist.repeat==DM_REPEAT_ONE);
    mock_state=DM_AUDIO_EOF;auto_advance();assert(strstr(mock_path,"Track10.m4a"));
    // Simulate runtime errors AFTER successful opens, which must not reset skip bound.
    playlist.repeat=DM_REPEAT_ALL;unsigned before=mock_opens;
    for(unsigned i=0;i<playlist.count;i++){mock_state=DM_AUDIO_ERROR;auto_advance();}
    assert(mock_state==DM_AUDIO_IDLE&&mock_opens-before==playlist.count-1);
    assert(strstr(message,"No more readable"));
    touch_at(96,14);assert(tab==MUSIC_SAVED);
    open_item(0);assert(mock_state==DM_AUDIO_PLAYING);
    touch_at(150,14);assert(tab==MUSIC_QUEUE);
    touch_at(110,56);assert(strstr(mock_path,"Track1.mp3"));
    draw_top();draw_bottom();ppm(TOP,argv[1],"music-top");ppm(BOT,argv[1],"music-bottom");
    touch_at(230,14);assert(tab==PHOTO&&mock_state==DM_AUDIO_IDLE);
    tap_entry("Pictures");tap_entry("Landscape.png");assert(preview_requested);
    process_photo_work();assert(preview_valid);
    for(unsigned i=0;i<ROWS;i++)process_photo_work();
    assert(thumb_status[0]==1);
    draw_top();draw_bottom();ppm(TOP,argv[1],"photos-top");ppm(BOT,argv[1],"photos-bottom");
    touch_at(74,34);assert(photo_nand);
    tap_entry("100NIN02");tap_entry("HNI_0001.JPG");process_photo_work();assert(preview_valid);
    go_up();assert(!strcmp(photo_dir,dm_gallery_nand_root()));
    touch_at(74,34);assert(!photo_nand&&!strcmp(photo_dir,sd_root));
    touch_at(96,14);assert(tab==MUSIC_SAVED&&folders.count==1);
    touch_at(150,34);assert(folders.count==0);
    assert(dm_folders_load(&saved,config)==DM_OK&&!saved.count);
    dm_audio_stop();dm_playlist_destroy(&playlist);dm_gallery_shutdown();
    puts("PASS: touch-driven folders, persistence, play/pause/volume, next, EOF/repeat, bounded runtime failures, queue, SD+NAND preview, thumbnails and remove without deleting media");
    return 0;
}
