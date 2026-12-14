#!/usr/bin/env python3
"""Rotation is applied once at the source: packed frames, pixels, highlight bar, HUD, FPS strip, gray test image."""
from host_build import run
CODE=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "orientation.h"
#include "screen_draw.h"
#include "gray_motion.h"
static uint8_t a[5000], b[5000], pa[GB_PACKED_BYTES], pb[GB_PACKED_BYTES], pc[GB_PACKED_BYTES];
static unsigned white(const uint8_t *f,unsigned x,unsigned y){return (f[y*25+x/8]>>(7-x%8))&1;}
static unsigned shade(const uint8_t *p,unsigned x,unsigned y){return (p[y*40+x/4]>>((x%4)*2))&3;}
static uint64_t hash(uint64_t h,const uint8_t *d,size_t n){for(size_t i=0;i<n;++i)h=(h^d[i])*1099511628211ull;return h;}
static void mirror_check(const uint8_t *plain,const uint8_t *turned){
    for(unsigned y=0;y<200;++y)for(unsigned x=0;x<200;++x)assert(white(plain,x,y)==white(turned,199-x,199-y));
}
static void draw_all(uint64_t *h){
    const char *items[]={"DISPLAY","CONTROLLER","SOUND","FPS"},*two[]={"INCREASE","DECREASE"};
    uint8_t f[5000];
    screen_draw_message(f,"TITLE","LINE ONE 123","LINE/TWO.","FOOT");*h=hash(*h,f,5000);
    for(unsigned s=0;s<4;++s){screen_draw_menu(f,"","",items,4,s);*h=hash(*h,f,5000);}
    screen_draw_value_menu(f,"VALUE: 8",two,1);*h=hash(*h,f,5000);
    for(unsigned s=0;s<=CONTROLLER_USB_PC;++s){screen_draw_menu(f,"","",items,4,0);screen_draw_controller_status(f,(controller_status_t)s);*h=hash(*h,f,5000);}
    for(unsigned bd=0;bd<4;++bd){
        screen_draw_hud(f,(game_border_t)bd);*h=hash(*h,f,5000);
        screen_draw_fps(f,123,(game_border_t)bd);*h=hash(*h,f,5000);
    }
    for(unsigned s=0;s<3;++s){screen_draw_gray_motion_labels(f,s,s==1);*h=hash(*h,f,5000);}
    for(unsigned x=0;x<=GRAY_MOTION_MAX_X;x+=37){gray_motion_render(pa,x);*h=hash(*h,pa,GB_PACKED_BYTES);}
}
int main(int argc,char **argv){
    (void)argv;(void)argc;
    assert(!orientation_rotated());
    /* Golden value taken from the code before rotation existed. */
    uint64_t golden=1469598103934665603ull;draw_all(&golden);assert(golden==0xbdfde6318285f2dbull);
    orientation_set(true);assert(orientation_rotated());
    for(unsigned i=0;i<GB_PACKED_BYTES;++i)pa[i]=(uint8_t)(i*131u+7u);
    orientation_rotate_packed(pb,pa);orientation_rotate_packed(pc,pb);
    assert(!memcmp(pa,pc,GB_PACKED_BYTES));
    for(unsigned y=0;y<144;++y)for(unsigned x=0;x<160;++x)assert(shade(pb,159-x,143-y)==shade(pa,x,y));
    memset(pa,0,sizeof pa);pa[5*40+7]=2u<<4; /* pixel x=30 y=5 shade 2 */
    orientation_rotate_packed(pb,pa);assert(shade(pb,159-30,143-5)==2);
    unsigned lit=0;for(unsigned i=0;i<GB_PACKED_BYTES;++i)lit+=pb[i]!=0;assert(lit==1);
    orientation_set(false);
    /* Every drawing primitive, rotated, is the 180 degree turn of the plain drawing. */
    const char *items[]={"DISPLAY","CONTROLLER","SOUND","FPS"};
    for(unsigned bd=0;bd<4;++bd){
        screen_draw_hud(a,(game_border_t)bd);orientation_set(true);screen_draw_hud(b,(game_border_t)bd);orientation_set(false);mirror_check(a,b);
        screen_draw_fps(a,123,(game_border_t)bd);orientation_set(true);screen_draw_fps(b,123,(game_border_t)bd);orientation_set(false);mirror_check(a,b);
    }
    screen_draw_menu(a,"","",items,4,2);orientation_set(true);screen_draw_menu(b,"","",items,4,2);orientation_set(false);mirror_check(a,b);
    screen_draw_message(a,"T","ONE","TWO","FOOT");orientation_set(true);screen_draw_message(b,"T","ONE","TWO","FOOT");orientation_set(false);mirror_check(a,b);
    screen_draw_controller_status(a,CONTROLLER_USB_PC);orientation_set(true);screen_draw_controller_status(b,CONTROLLER_USB_PC);orientation_set(false);mirror_check(a,b);
    screen_draw_gray_motion_labels(a,1,false);orientation_set(true);screen_draw_gray_motion_labels(b,1,false);orientation_set(false);mirror_check(a,b);
    orientation_set(true);
    for(unsigned x=0;x<=GRAY_MOTION_MAX_X;x+=11){
        orientation_set(false);gray_motion_render(pa,x);orientation_set(true);gray_motion_render(pb,x);orientation_rotate_packed(pc,pa);
        assert(!memcmp(pb,pc,GB_PACKED_BYTES));
    }
    /* Highlight bar: bar rows 4..23 of the first row, mirrored to the opposite end. */
    orientation_set(false);screen_draw_menu(a,"","",items,4,0);screen_draw_menu(b,"","",items,4,1);
    orientation_set(true);uint8_t t[5000];screen_draw_menu(t,"","",items,4,0);
    unsigned top=(200-4*28)/2;
    for(unsigned x=5;x<195;++x)assert(white(a,x,top+8)!=white(b,x,top+8)&&white(t,199-x,199-(top+8))==white(a,x,top+8));
    assert(white(a,2,top+8)==1&&white(t,197,199-(top+8))==1);
    /* FPS strip lands in the top rows when rotated. */
    memset(t,0,sizeof t);screen_draw_fps(t,123,BORDER_WHITE_LOGO);
    for(unsigned x=0;x<200;++x){assert(white(t,x,0)==1);assert(white(t,x,199)==0);}
    orientation_set(false);
    return 0;
}
'''
run(CODE,modules=['screen_draw.c','gray_motion.c'])
print('PASS: rotated source drawing is the exact 180 degree turn; packed rotation is an involution; plain output matches the pre-rotation golden')
