#define _POSIX_C_SOURCE 200809L
#include "../src/playlist.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static int cancel_scan(void *ctx){(*(int*)ctx)++;return 1;}
static void touch(const char *folder,const char*name){
    char full[1024];snprintf(full,sizeof full,"%s/%s",folder,name);
    FILE *f=fopen(full,"wb");assert(f);fclose(f);
}
int main(void){
    char dir[]="/tmp/dm-playlist-XXXXXX";assert(mkdtemp(dir));
    touch(dir,"track10.MP3");touch(dir,"track2.aac");touch(dir,"track1.mp3");
    touch(dir,"track3.m4a");touch(dir,"cover.jpg");touch(dir,".hidden.mp3");
    char nested[1024];snprintf(nested,sizeof nested,"%s/album.mp3",dir);assert(mkdir(nested,0700)==0);
    dm_playlist p;dm_playlist_init(&p,42);
    assert(dm_playlist_scan(&p,dir,DM_MP3|DM_AAC|DM_M4A)==DM_OK);
    assert(p.count==4);assert(!strcmp(dm_playlist_track(&p),"track1.mp3"));
    assert(dm_playlist_next(&p,true));assert(!strcmp(dm_playlist_track(&p),"track2.aac"));
    assert(dm_playlist_next(&p,true));assert(!strcmp(dm_playlist_track(&p),"track3.m4a"));
    assert(dm_playlist_next(&p,true));assert(!strcmp(dm_playlist_track(&p),"track10.MP3"));
    assert(!dm_playlist_next(&p,true));p.repeat=DM_REPEAT_ALL;
    assert(dm_playlist_next(&p,true));assert(!strcmp(dm_playlist_track(&p),"track1.mp3"));
    p.repeat=DM_REPEAT_ONE;assert(dm_playlist_next(&p,true));assert(!strcmp(dm_playlist_track(&p),"track1.mp3"));
    assert(dm_playlist_next(&p,false));assert(!strcmp(dm_playlist_track(&p),"track2.aac"));
    assert(dm_playlist_previous(&p));assert(!strcmp(dm_playlist_track(&p),"track1.mp3"));
    assert(dm_playlist_select(&p,2));assert(!strcmp(dm_playlist_track(&p),"track3.m4a"));
    dm_playlist_shuffle(&p,true);assert(!strcmp(dm_playlist_track(&p),"track3.m4a"));
    unsigned visited=1u<<p.order[0];
    while(dm_playlist_next(&p,false)){unsigned bit=1u<<p.order[p.position];assert(!(visited&bit));visited|=bit;}
    assert(visited==15u);dm_playlist_shuffle(&p,false);assert(dm_playlist_scan(&p,"/missing/directory",DM_MP3)==DM_IO);assert(p.count==4);
    int cancels=0;dm_playlist_set_poll(cancel_scan,&cancels);assert(dm_playlist_scan(&p,dir,DM_MP3)==DM_IO);assert(cancels==1&&p.count==4);dm_playlist_set_poll(NULL,NULL);
    assert(dm_playlist_scan(&p,dir,DM_MP3)==DM_OK);assert(p.count==2);
    char buf[1024];assert(dm_playlist_path(&p,buf,sizeof buf));assert(strstr(buf,"track1.mp3"));assert(!dm_playlist_path(&p,buf,3));
    dm_playlist_destroy(&p);
    dm_folders f={0},g={0};assert(dm_folders_add(&f,"sd:/Music/Album/"));assert(dm_folders_add(&f,"sd:/Music/Album"));assert(dm_folders_add(&f,"sd:/music/album"));
    assert(f.count==1);assert(dm_folders_add(&f,"fat:/Music/Another"));assert(!dm_folders_add(&f,"nand:/photos"));
    assert(!dm_folders_add(&f,"sd:/Music/../private"));assert(!dm_folders_add(&f,"sd:/bad\n/path"));
    snprintf(buf,sizeof buf,"%s/folders.txt",dir);assert(dm_folders_save(&f,buf)==DM_OK);assert(dm_folders_load(&g,buf)==DM_OK);
    assert(g.count==2&&!strcmp(g.path[0],"sd:/Music/Album"));assert(dm_folders_remove(&g,0));assert(dm_folders_save(&g,buf)==DM_OK);
    assert(dm_folders_load(&f,buf)==DM_OK);assert(f.count==1&&!strcmp(f.path[0],"fat:/Music/Another"));
    char backup[1100];snprintf(backup,sizeof backup,"%s.bak",buf);assert(rename(buf,backup)==0);
    memset(&f,0,sizeof f);assert(dm_folders_load(&f,buf)==DM_OK&&f.count==1);
    assert(dm_folders_save(&f,buf)==DM_OK);assert(access(backup,F_OK)!=0);
    // Exercise bounded large folders and repeat-one/explicit skip.
    char many[1024];snprintf(many,sizeof many,"%s/many",dir);assert(mkdir(many,0700)==0);
    for(unsigned i=0;i<DM_MAX_TRACKS+10;i++){char n[64];snprintf(n,sizeof n,"track%u.mp3",i);touch(many,n);}
    dm_playlist_init(&p,9876);assert(dm_playlist_scan(&p,many,DM_MP3)==DM_OK);assert(p.count==DM_MAX_TRACKS&&p.truncated);
    dm_playlist_shuffle(&p,true);bool seen[DM_MAX_TRACKS]={0};unsigned total=0;
    do{assert(!seen[p.order[p.position]]);seen[p.order[p.position]]=true;total++;}while(dm_playlist_next(&p,false));
    assert(total==DM_MAX_TRACKS);dm_playlist_destroy(&p);
    printf("Folder playlist tests passed (filter, natural order, repeat/shuffle, traversal, scan failure, storage)\n");
    return 0;
}
