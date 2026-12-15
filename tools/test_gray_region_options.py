"""Regional options: expiring motion paths, 8x8 tiles and the one-sample pulse."""
from host_build import run

source = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "gray_regional.h"
#include "gray_plan.h"

typedef struct {
    uint8_t before[256];
    gray_groups_t state;
    uint8_t after[256];
} guarded_t;

static guarded_t guarded;
#define state guarded.state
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
    bool started=gray_regional_frame(&state,output);
    for(unsigned i=0;i<sizeof guarded.before;i++)
        assert(guarded.before[i]==0xa5 && guarded.after[i]==0x5a);
    return started;
}

static bool one_pass;

static void start(unsigned fill,unsigned groups,unsigned pulses,bool expire,bool small)
{
    memset(guarded.before,0xa5,sizeof guarded.before);
    memset(guarded.after,0x5a,sizeof guarded.after);
    memset(input,fill,sizeof input);
    gray_regional_init(&state,input,&(recovery_tuning_t){.black_pulses=pulses,.groups=groups,
        .tile_edge=small ? 8 : 16,.keep_paths=!expire},one_pass);
}

static void sprite(unsigned x,unsigned tick)
{
    for(unsigned y=48;y<64;y++) for(unsigned dx=0;dx<16;dx++)
        pixel(x+dx,y, ((dx/4+y/4+tick/3)&1) ? 3 : 0);
}

static unsigned black_pixels(unsigned x0,unsigned x1,unsigned y0,unsigned y1)
{
    unsigned n=0;
    for(unsigned y=y0;y<y1;y++) for(unsigned x=x0;x<x1;x++)
        n+=get(output,x,y)!=get(input,x,y);
    return n;
}

static void walk(unsigned length)
{
    unsigned old_recovered=0;
    for(unsigned tick=0;tick<length;tick++) {
        memset(input,0x55,sizeof input);
        sprite(8+tick,tick);
        bool started=frame();
        if(tick<30) {
            assert(!started);
            assert(!memcmp(input,output,sizeof input));
        }
        unsigned x=8+tick;
        if(tick>50) for(unsigned y=48;y<64;y++) for(unsigned xx=8;xx<24;xx++)
            old_recovered+=get(output,xx,y)==3 && get(input,xx,y)==1;
        for(unsigned y=40;y<72;y++)
            for(unsigned xx=x>8 ? x-8 : 0;xx<160 && xx<x+24;xx++)
                assert(get(output,xx,y)==get(input,xx,y));
    }
    if(state.expire_paths && length>60) assert(old_recovered);
}

/* Walking stays protected near the sprite; old path can recover. */
static void walking(unsigned groups,unsigned pulses,bool expire,bool small)
{
    unsigned length=expire ? 130 : 96, held=(pulses+1)/2;
    start(0x55,groups,pulses,expire,small);
    walk(length);
    unsigned last=8+length-1, starts=0, corrected=0;
    for(unsigned tick=0;tick<160;tick++) {
        memset(input,0x55,sizeof input);
        sprite(last,length-1);
        pixel(8,112,(tick&1) ? 1 : 2);
        starts+=frame();
        assert(get(output,8,112)==get(input,8,112));
        corrected+=black_pixels(8,last,48,64);
    }
    if (expire) assert(corrected<=held*(last-8)*16);
    else assert(starts && corrected==held*(last-8)*16);
}

/* An animation inside the footprint holds the old path in default mode,
 * and releases it after a second when expiry is on. */
static void expired_path(unsigned groups,unsigned pulses,bool expire,bool small)
{
    start(0x55,groups,pulses,expire,small);
    walk(96);
    unsigned old_path=0, near_animation=0;
    for(unsigned tick=0;tick<200;tick++) {
        memset(input,0x55,sizeof input);
        sprite(103,95);
        pixel(110,50,(tick&1) ? 1 : 2);
        frame();
        assert(get(output,110,50)==get(input,110,50));
        old_path+=black_pixels(8,61,48,64);
        near_animation+=black_pixels(96,103,48,64);
    }
    assert(!near_animation);
    if(expire) {
        /* The old path may already have recovered during the walk. */
        assert(!black_pixels(8,61,48,64));
    } else assert(!old_path);
}

/* Stationary tiles at every grid corner still recover exactly once. */
static void grid_bounds(unsigned groups,unsigned pulses,bool expire,bool small)
{
    static const unsigned zones[4][2]={{0,0},{152,0},{0,136},{152,136}};
    static uint8_t count[160*144];
    unsigned held=(pulses+1)/2;
    start(0,groups,pulses,expire,small);
    memset(count,0,sizeof count);
    for(unsigned z=0;z<4;z++)
        for(unsigned y=0;y<8;y++) for(unsigned x=0;x<8;x++)
            pixel(zones[z][0]+x,zones[z][1]+y,1);
    for(unsigned n=0;n<200;n++) {
        frame();
        for(unsigned y=0;y<144;y++) for(unsigned x=0;x<160;x++) {
            unsigned v=get(output,x,y);
            if(get(input,x,y)) { assert(v==1 || v==3); count[y*160+x]+=v==3; }
            else assert(!v);
        }
    }
    for(unsigned y=0;y<144;y++) for(unsigned x=0;x<160;x++)
        assert(count[y*160+x]==(get(input,x,y) ? held : 0));
    assert(!memcmp(input,output,sizeof input));
}

/* A stable tile far from animation recovers with the configured hold. */
static void distant_animation(unsigned groups,unsigned pulses,bool expire,bool small)
{
    unsigned held=(pulses+1)/2;
    start(0xff,groups,pulses,expire,small);
    memset(input,0x55,sizeof input);
    frame();
    unsigned samples[16*16]={0};
    for(unsigned n=0;n<160;n++) {
        pixel(8,112,(n&1) ? 1 : 2);
        frame();
        assert(get(output,8,112)==get(input,8,112));
        for(unsigned y=0;y<16;y++) for(unsigned x=0;x<16;x++)
            samples[y*16+x]+=get(output,96+x,48+y)==3;
    }
    for(unsigned i=0;i<16*16;i++) assert(samples[i]==held);
    assert(!state.scenes);
}

/* A pixel change cancels its override at once. */
static void interrupted(unsigned groups,unsigned pulses,bool expire,bool small)
{
    start(0xff,groups,pulses,expire,small);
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

static bool selected(const uint8_t *mask,unsigned i) { return (mask[i/4]>>(2*(i%4)))&1; }

/* A pixel that leaves and comes back during its return owes no half step. */
static void changed_return(unsigned groups,unsigned pulses,bool expire,bool small,unsigned after)
{
    start(0xff,groups,pulses,expire,small);
    memset(input,0xaa,sizeof input);
    for(unsigned n=0;n<40 && !state.releasing;n++) frame();
    assert(state.releasing);
    unsigned i=0;
    while(!selected(state.black[1],i)) ++i;
    unsigned chosen=i, kept=i+1;
    while(!selected(state.black[1],kept)) ++kept;
    if(after) { frame(); assert(state.returning[0] && selected(state.black[2],chosen)); }
    pixel(chosen%160,chosen/160,0);
    frame();
    assert(!selected(state.black[2+after],chosen) && selected(state.black[2+after],kept));
    pixel(chosen%160,chosen/160,2);
    frame();
    assert(after || (state.returning[1] && !selected(state.black[3],chosen) && selected(state.black[3],kept)));
}

/* A long pan with a sprite that never stops. Still areas recover once each, in a
 * single launch when one pass is on. Held-back tiles keep their groups. */
static void pan(unsigned groups,unsigned pulses,bool expire,bool small)
{
    static uint8_t count[160*144];
    unsigned held=(pulses+1)/2, launches=0, biggest=0, finished=0;
    start(0x55,groups,pulses,expire,small);
    memset(count,0,sizeof count);
    for(unsigned n=0;n<30;n++) {
        for(unsigned y=0;y<144;y++) for(unsigned x=0;x<160;x++) pixel(x,y,((x+n*8)/16+y/16)&1 ? 1 : 2);
        assert(!frame());
    }
    for(unsigned n=0;n<120;n++) {
        for(unsigned y=64;y<80;y++) for(unsigned x=64;x<80;x++) pixel(x,y,(n&1) ? 3 : 0);
        launches+=frame();
        unsigned now=0;
        for(unsigned y=0;y<144;y++) for(unsigned x=0;x<160;x++) {
            bool black=get(output,x,y)!=get(input,x,y);
            count[y*160+x]+=black;
            now+=black;
        }
        if(now) finished=n;
        if(now>biggest) biggest=now;
    }
    unsigned recovered=0;
    for(unsigned i=0;i<160*144;i++) { assert(count[i]==0 || count[i]==held); recovered+=count[i]!=0; }
    assert(recovered>=160*144*9/10);
    if(one_pass) assert(launches==1 && biggest==recovered && finished<=GROUP_REGION_QUIET+held);
    else assert(launches==groups && biggest<recovered*3/2/groups);
}

int main(void)
{
    for(unsigned pulses=1;pulses<=4;pulses*=2) {
        start(0x55,8,pulses,false,false);
        assert(state.black_samples==(pulses+1)/2);
    }
    start(0x55,8,1,false,false);
    unsigned one=state.black_samples;
    start(0x55,8,2,false,false);
    assert(one==state.black_samples && one==1);

    for(unsigned pass=0;pass<2;pass++)
    for(unsigned pulses=1;pulses<=4;pulses*=2)
        for(unsigned groups=2;groups<=16;groups*=2)
            for(unsigned mode=0;mode<4;mode++) {
                bool expire=mode&1, small=mode&2;
                one_pass=pass;
                walking(groups,pulses,expire,small);
                expired_path(groups,pulses,expire,small);
                grid_bounds(groups,pulses,expire,small);
                distant_animation(groups,pulses,expire,small);
                interrupted(groups,pulses,expire,small);
                pan(groups,pulses,expire,small);
                for(unsigned after=0;after<2;after++) changed_return(groups,pulses,expire,small,after);
            }
    printf("region options ok\n");
}
'''

run(source)
