// SPDX-License-Identifier: MIT
#include "../src/gallery.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint16_t frame[256*192+32];
static void guard(void){for(unsigned i=0;i<sizeof frame/sizeof frame[0];i++)frame[i]=0x5abc;}
static void verify(unsigned w,unsigned h,bool want_content){
    unsigned changed=0;
    for(unsigned i=0;i<16;i++)assert(frame[i]==0x5abc);
    for(unsigned i=16+w*h;i<sizeof frame/sizeof frame[0];i++)assert(frame[i]==0x5abc);
    for(unsigned i=16;i<16+w*h;i++){assert(frame[i]&0x8000);if(frame[i]!=0x8000)changed++;}
    assert((changed>0)==want_content);
}
static void render(const char *path,unsigned w,unsigned h,bool success){
    guard();assert(dm_gallery_read_image(path,frame+16,w,h)==success);verify(w,h,success);
}
static void assert_rgb(unsigned w,unsigned x,unsigned y,unsigned r,unsigned g,unsigned b){
    uint16_t v=frame[16+y*w+x];
    int dr=(int)(v&31)-(int)r,dg=(int)((v>>5)&31)-(int)g,db=(int)((v>>10)&31)-(int)b;
    assert(dr>=-3&&dr<=3&&dg>=-3&&dg<=3&&db>=-3&&db<=3);
}
static void quadrants(unsigned w,unsigned h){
    assert_rgb(w,w/4,h/4,31,0,0);
    assert_rgb(w,w*3/4,h/4,0,31,0);
    assert_rgb(w,w/4,h*3/4,0,0,31);
    assert_rgb(w,w*3/4,h*3/4,31,31,0);
}
static int stop(void *ctx){(*(int *)ctx)++;return 1;}
int main(void){
    assert(!dm_gallery_nand_available());
    assert(dm_gallery_init());
    assert(dm_gallery_nand_available());
    assert(!strcmp(dm_gallery_nand_root(),"nand2:/photo/DCIM"));
    dm_gallery_entry list[32];bool truncated=false;
    int n=dm_gallery_list("sd:/pictures",list,32,&truncated);
    assert(!truncated&&n==9);
    assert(list[0].directory&&!strcmp(list[0].name,"nested"));
    assert(!list[1].directory&&!strcmp(list[1].name,"4032x3024.jpg"));
    assert(dm_gallery_list("sd:/pictures",list,1,&truncated)==1&&truncated);
    assert(dm_gallery_list("sd:/pictures/..",list,32,&truncated)<0);
    assert(dm_gallery_list("nand:/",list,32,&truncated)<0);
    assert(dm_gallery_list("nand2:/photo",list,32,&truncated)<0);
    assert(dm_gallery_list("nand2:/photo/DCIM_unsafe",list,32,&truncated)<0);
    n=dm_gallery_list(dm_gallery_nand_root(),list,32,&truncated);
    assert(n==1&&list[0].directory&&!strcmp(list[0].name,"100NIN02"));
    char p[DM_GALLERY_PATH_MAX];
    assert(dm_gallery_join(dm_gallery_nand_root(),list[0].name,p,sizeof p));
    n=dm_gallery_list(p,list,32,&truncated);assert(n==1);
    assert(dm_gallery_join(p,list[0].name,p,sizeof p));
    assert(!strcmp(p,"nand2:/photo/DCIM/100NIN02/HNI_0001.JPG"));
    assert(!dm_gallery_join("sd:/pictures","../anything",p,sizeof p));
    assert(!dm_gallery_join("sd:/pictures","..",p,sizeof p));
    assert(!dm_gallery_join("sd:/pictures","a.jpg",p,4));
    render("sd:/pictures/640x480.jpg",256,192,true);quadrants(256,192);
    render("sd:/pictures/480x640.jpg",256,192,true);
    // Portrait photograph letterboxing should not fill the left edge.
    assert(frame[16]==0x8000);
    render("sd:/pictures/641x481.jpg",80,60,true);quadrants(80,60);
    render("sd:/pictures/4032x3024.jpg",80,60,true);quadrants(80,60);
    render("sd:/pictures/alpha.png",256,192,true);
    for(unsigned i=16;i<16+256*192;i++)assert(frame[i]==0x8010);
    render("sd:/pictures/progressive.jpg",256,192,false);
    render("sd:/pictures/damaged.jpg",256,192,false);
    render("sd:/pictures/truncated.png",80,60,false);
    render("sd:/pictures/missing.png",256,192,false);
    render("sd:/pictures/../escape.jpg",80,60,false);
    render("sd:/pictures/symlink.jpg",80,60,false);
    render("nand2:/photo/DCIM/100NIN02/HNI_0001.JPG",256,192,true);
    int polls=0;dm_gallery_set_poll(stop,&polls);
    render("sd:/pictures/4032x3024.jpg",80,60,false);assert(polls>0);
    dm_gallery_set_poll(NULL,NULL);
    dm_gallery_shutdown();
    assert(!dm_gallery_nand_available());
    render("nand2:/photo/DCIM/100NIN02/HNI_0001.JPG",256,192,false);
    puts("Gallery host: JPEG/PNG image/thumbnail decode, bounds, corrupt rejection, RO camera paths, list/truncate/cancel passed.");
    return 0;
}
