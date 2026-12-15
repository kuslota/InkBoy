"""Recovery doses must reach only recovering pixels, even when the game moves in the same update."""
from host_build import run

source = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "display_preset.h"
#include "gray_doses.h"
#include "gray_regional.h"
#include "gray_plan_parallel.h"

unsigned __wrap_gray_plan_parallel_prepare_pair(gray_plan_t *, const uint8_t *, const uint8_t *,
    uint8_t *, uint8_t *, uint8_t *, uint8_t *, unsigned);
unsigned __real_gray_plan_parallel_prepare_pair(gray_plan_t *p, const uint8_t *b, const uint8_t *g,
    uint8_t *k, uint8_t *w, uint8_t *fk, uint8_t *fl, unsigned holds)
{
    return gray_plan_prepare_pair(p,b,g,k,w,fk,fl,holds);
}

typedef struct {
    gray_plan_t plan;
    gray_history_t history[GRAY_PIXELS];
    uint8_t k[GRAY_PIXELS/8], w[GRAY_PIXELS/8], fk[GRAY_PIXELS/8], fw[GRAY_PIXELS/8];
} side_t;
static side_t dosed, plain;
static gray_groups_t state;
static uint8_t binary[GRAY_PIXELS/8], game[GROUP_BYTES], shown[GROUP_BYTES];
static uint8_t view_image[GAME_VIEW_MAX_BYTES];
static bool recovering[GRAY_PIXELS];
static unsigned blacks[GRAY_PIXELS], whites[GRAY_PIXELS], late[GRAY_PIXELS];

static const uint8_t *scale(const uint8_t *image,game_view_t view)
{
    return view.width==160 ? image : game_view_scale(image);
}

static void seed(side_t *s,const gray_profile_t *profile,game_view_t view)
{
    memset(s,0,sizeof *s);
    s->plan.config=profile->tuning;
    s->plan.adaptive=profile->adaptive;
    s->plan.adaptive_configured=true;
    s->plan.history=s->history;
    s->plan.history_mode=profile->adaptive.history_mode;
    s->plan.view=view;
    gray_plan_seed(&s->plan,binary);
}

static void draw(unsigned tick)
{
    /* Light gray above, dark gray below, and a black sprite crossing both without a pause. */
    memset(game,0x55,GROUP_BYTES/2);
    memset(game+GROUP_BYTES/2,0xaa,GROUP_BYTES/2);
    for(unsigned y=0;y<16;y++) for(unsigned x=0;x<16;x++) {
        unsigned px=8+tick%24+x, py=64+y, shift=2*(px%4);
        game[(py*160+px)/4]|=3u<<shift;
    }
}

static bool bit(const uint8_t *mask,unsigned i) { return mask[i/8]&(128u>>(i%8)); }

static void follow(game_view_t view,unsigned pulses,unsigned light,unsigned dark,unsigned holds_cleared)
{
    gray_profile_t profile=recovery_panel_profile(display_preset_default(DISPLAY_GRAYSCALE)->gray);
    unsigned holds=gray_profile_holds(&profile)&~holds_cleared;
    memset(binary,0xff,sizeof binary);
    memset(recovering,0,sizeof recovering);
    memset(blacks,0,sizeof blacks);
    memset(whites,0,sizeof whites);
    memset(late,0,sizeof late);
    seed(&dosed,&profile,view); seed(&plain,&profile,view);
    memset(game,0,sizeof game);
    gray_regional_init(&state,game,&(recovery_tuning_t){.black_pulses=pulses,.groups=8,.tile_edge=16,.keep_paths=true},false);
    unsigned checked[4]={0}, moving_into_black=0, launches=0;
    for(unsigned t=0;t<160;t++) {
        draw(t);
        memcpy(shown,game,sizeof shown);
        bool launch=gray_regional_frame(&state,shown);
        launches+=launch;
        gray_doses_use_once((gray_doses_t){
            .launched=launch ? state.black[0] : NULL, .released=state.releasing ? state.black[1] : NULL,
            .returning={state.returning[0] ? state.black[2] : NULL, state.returning[1] ? state.black[3] : NULL},
            .black=pulses, .light_halves=light, .dark_halves=dark});
        if(launch) {
            memcpy(view_image,scale(state.black[0],view),view.width*view.height/4);
            for(unsigned j=0;j<view.width*view.height;j++) {
                unsigned i=(view.y+j/view.width)*200+view.x+j%view.width;
                if(!((view_image[j/4]>>(2*(j%4)))&1)) continue;
                assert(!recovering[i] && !dosed.plan.pixel[i].remaining);
                recovering[i]=true;
                blacks[i]=whites[i]=late[i]=0;
            }
        }
        memcpy(view_image,scale(shown,view),view.width*view.height/4);
        __wrap_gray_plan_parallel_prepare_pair(&dosed.plan,binary,view_image,dosed.k,dosed.w,dosed.fk,dosed.fw,holds);
        __real_gray_plan_parallel_prepare_pair(&plain.plan,binary,view_image,plain.k,plain.w,plain.fk,plain.fw,holds);
        for(unsigned i=0;i<GRAY_PIXELS;i++) {
            if(recovering[i]) {
                if(pulses==1 && dosed.plan.pixel[i].target==0)
                    assert(!bit(dosed.fk,i));
                assert(!(bit(dosed.k,i) && bit(dosed.w,i)) && !(bit(dosed.fk,i) && bit(dosed.fw,i)));
                if(dosed.plan.pixel[i].target==0) blacks[i]+=bit(dosed.k,i)+bit(dosed.fk,i);
                else if(bit(dosed.k,i)) {
                    /* Black first, white second, and only as the last pulse. */
                    assert(bit(dosed.fw,i) && dosed.plan.pixel[i].remaining==1);
                    assert(whites[i]==(dosed.plan.pixel[i].target==1 ? dark : light)/2-1);
                    ++late[i];
                } else assert(!bit(dosed.fk,i));
                whites[i]+=bit(dosed.w,i)+bit(dosed.fw,i);
                continue;
            }
            gray_pixel_t a=dosed.plan.pixel[i], b=plain.plan.pixel[i];
            assert(a.target==b.target && a.remaining==b.remaining && a.level==b.level);
            assert(bit(dosed.fk,i)==bit(plain.fk,i) && bit(dosed.fw,i)==bit(plain.fw,i));
            moving_into_black+=launch && a.target==0 && a.remaining==4;
        }
        gray_plan_complete_pair(&dosed.plan,dosed.k,dosed.w,dosed.fk,dosed.fw);
        gray_plan_complete_pair(&plain.plan,plain.k,plain.w,plain.fk,plain.fw);
        for(unsigned i=0;i<GRAY_PIXELS;i++) {
            gray_pixel_t v=dosed.plan.pixel[i];
            if(!recovering[i] || v.target==0 || v.remaining) continue;
            assert(v.target==1 || v.target==2);
            assert(v.level==v.target*64 && blacks[i]==pulses);
            const unsigned halves=v.target==2 ? light : dark;
            assert(whites[i]==halves/2 && late[i]==(halves&1));
            ++checked[v.target];
            recovering[i]=false;
            /* History differs after the custom dose. Compare from a common state again. */
            dosed.plan.pixel[i]=plain.plan.pixel[i]=v;
            dosed.history[i]=plain.history[i];
            plain.plan.active[i/8]&=~(128u>>(i%8));
        }
    }
    assert(launches && checked[1] && checked[2] && moving_into_black);
    printf("%ux%u, %u black, return %g light / %g dark: %u + %u pixels recovered, %u sprite pixels kept 4 pulses\n",
           view.width,view.height,pulses,light/2.0,dark/2.0,checked[2],checked[1],moving_into_black);
}

static void paired_scans(void)
{
    gray_profile_t custom=display_preset_default(DISPLAY_GRAYSCALE)->gray;
    custom.immediate=0;
    custom.holds_hi=custom.holds_lo=255;
    const gray_profile_t paired=recovery_panel_profile(custom);
    assert(paired.immediate && gray_profile_holds(&paired)==(0xffffu & ~0x110u));
}

int main(void)
{
    paired_scans();
    const game_view_t views[]={GAME_VIEW_CLASSIC,GAME_VIEW_FILL};
    const unsigned resets[]={1,2,4};
    for(unsigned v=0;v<2;v++) for(unsigned b=0;b<3;b++)
        for(unsigned light=4;light<=8;light++) for(unsigned dark=2;dark<=4;dark++)
            for(unsigned paired=0;paired<2;paired++) /* Paired return: K>D and K>L without HOLD. */
                follow(views[v],resets[b],light,dark,paired ? (1u<<1)|(1u<<2) : 0);
}
'''

run(source, modules=['gray_plan.c', 'gray_doses.c', 'game_view.c', 'display_preset.c', 'gray_profile_store.c'])
