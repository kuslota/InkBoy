"""Exercise regional recovery with packed game images and the paired planner."""
from host_build import run

source = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "gray_regional.h"
#include "gray_plan.h"

static gray_groups_t state;
static void start(const uint8_t *image,unsigned groups,unsigned pulses)
{
    gray_regional_init(&state,image,&(recovery_tuning_t){.black_pulses=pulses,.groups=groups,.tile_edge=16,.keep_paths=true},false);
}

static uint8_t input[GROUP_BYTES], output[GROUP_BYTES];

static void pixel(unsigned x, unsigned y, unsigned value)
{
    unsigned j=y*160+x, shift=2*(j%4);
    input[j/4]=(input[j/4]&~(3u<<shift)) | (value<<shift);
}

static unsigned get(const uint8_t *image,unsigned x,unsigned y)
{
    unsigned j=y*160+x;
    return (image[j/4]>>(2*(j%4)))&3;
}

static bool frame(void)
{
    memcpy(output,input,sizeof output);
    return gray_regional_frame(&state,output);
}

static void sprite(unsigned x,unsigned tick)
{
    for(unsigned y=48;y<64;y++) for(unsigned dx=0;dx<16;dx++)
        pixel(x+dx,y, ((dx/4+y/4+tick/3)&1) ? 3 : 0);
}

static void walking(unsigned groups,unsigned pulses)
{
    memset(input,0x55,sizeof input);
    start(input,groups,pulses);
    /* A checkerboard sprite walks one pixel per sample across a gray road. */
    for(unsigned tick=0;tick<96;tick++) {
        memset(input,0x55,sizeof input);
        sprite(8+tick,tick);
        assert(!frame());
        assert(!memcmp(input,output,sizeof input));
    }
    unsigned starts=0, corrected=0;
    for(unsigned tick=0;tick<160;tick++) {
        memset(input,0x55,sizeof input);
        sprite(103,95);
        /* A distant animation never becomes quiet. */
        pixel(8,112,(tick&1) ? 1 : 2);
        starts+=frame();
        for(unsigned y=48;y<64;y++) for(unsigned x=8;x<103;x++)
            corrected+=get(input,x,y)!=get(output,x,y);
    }
    assert(starts && corrected==pulses/2*95*16);
    printf("%u pulses, %u groups: stopped trail corrected on %u pixel samples, %u starts\n",
           pulses,groups,corrected,starts);
}

static void interrupted(unsigned groups,unsigned pulses)
{
    memset(input,0xff,sizeof input);
    start(input,groups,pulses);
    memset(input,0x55,sizeof input);
    unsigned first=0;
    for(unsigned n=0;n<40 && !first;n++) first=frame();
    assert(first);
    unsigned chosen=0;
    while(chosen<160*144 && get(output,chosen%160,chosen/160)!=3) chosen++;
    assert(chosen<160*144);
    pixel(chosen%160,chosen/160,0);
    frame();
    assert(get(output,chosen%160,chosen/160)==0);
    for(unsigned n=0;n<100;n++) frame();
    assert(get(output,chosen%160,chosen/160)==0);
}

static void release_timing(unsigned groups,unsigned pulses)
{
    memset(input,0xff,sizeof input);
    start(input,groups,pulses);
    memset(input,0xaa,sizeof input);
    unsigned started=0;
    for(unsigned n=0;n<40 && !started;n++) started=frame();
    assert(started && !state.releasing);
    unsigned p=0;
    while(p<160*144 && get(output,p%160,p/160)!=3) p++;
    assert(p<160*144);
    for(unsigned held=2;held<pulses;held+=2) {
        frame();
        assert(!state.releasing && get(output,p%160,p/160)==3);
    }
    frame();
    assert(state.releasing && get(output,p%160,p/160)==2);
}

static void broad(unsigned groups,unsigned pulses)
{
    memset(input,0xff,sizeof input);
    start(input,groups,pulses);
    memset(input,0x55,sizeof input);
    for(unsigned n=0;n<40;n++) frame();
    assert(state.scenes==1 && state.starts==1);
    memset(input,0xff,sizeof input);
    start(input,groups,pulses);
    for(unsigned n=0;n<80;n++) {
        memset(input,(n&1) ? 0x55 : 0xaa,sizeof input);
        assert(!frame());
        assert(!memcmp(input,output,sizeof input));
    }
    assert(!state.starts);
    for(unsigned n=0;n<100;n++) frame();
    assert(state.starts && !state.scenes);
}

static void broad_with_distant_animation(unsigned groups,unsigned pulses)
{
    memset(input,0xff,sizeof input);
    start(input,groups,pulses);
    memset(input,0x55,sizeof input);
    frame();
    unsigned black_samples[16*16]={0};
    bool released[16*16]={0};
    for(unsigned n=0;n<160;n++) {
        /* No global quiet interval after the shift. The animation stays
         * far from the stable tile at (96,48). */
        pixel(8,112,(n&1) ? 1 : 2);
        frame();
        assert(get(output,8,112)==get(input,8,112));
        for(unsigned y=0;y<16;y++) for(unsigned x=0;x<16;x++) {
            unsigned i=y*16+x;
            unsigned value=get(output,96+x,48+y);
            if(value==3) {
                assert(!released[i]);
                ++black_samples[i];
            } else {
                assert(value==1);
                if(black_samples[i]) released[i]=true;
            }
        }
    }
    for(unsigned i=0;i<16*16;i++)
        assert(black_samples[i]==pulses/2 && released[i]);
    assert(!state.scenes);
    printf("%u groups: stable tile recovered during distant animation\n",groups);
}

/* Continued narrow movement makes a pan too long to repair in one flash. */
static void narrow_scroll_after_pan(unsigned groups,unsigned pulses)
{
    memset(input,0,sizeof input);
    start(input,groups,pulses);
    memset(input,0x55,sizeof input);
    frame();
    for(unsigned i=0;i<30;i++) {
        input[i]=0xaa;
        frame();
    }
    for(unsigned i=0;i<100;i++) frame();
    assert(!state.scenes && state.starts>=groups);
}

/* A long black screen already cleaned the grays that follow it. */
static void black_fade_skip(unsigned groups,unsigned pulses)
{
    memset(input,0xff,sizeof input);
    start(input,groups,pulses);
    for(unsigned i=0;i<10;i++) frame();
    memset(input,0x55,sizeof input);
    for(unsigned i=0;i<40;i++) assert(!frame());
    assert(!state.pending && !state.starts);
}

int main(void)
{
    for(unsigned pulses=2;pulses<=4;pulses+=2) for(unsigned groups=2;groups<=16;groups*=2) {
        walking(groups,pulses);
        interrupted(groups,pulses);
        release_timing(groups,pulses);
        broad(groups,pulses);
        broad_with_distant_animation(groups,pulses);
        narrow_scroll_after_pan(groups,pulses);
        black_fade_skip(groups,pulses);
    }
}
'''

run(source)
