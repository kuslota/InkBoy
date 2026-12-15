#pragma once
#include "game_view.h"
#include "recovery_tuning.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Work on the actual 160x144 packed game image, before viewport scaling.
 * Low bit of each two-bit field means selected. The synthetic black image
 * never becomes the next input to change detection. */
enum { GROUP_BYTES = GAME_VIEW_PACKED_ROW * 144, GROUP_MAX = 16 };
enum { GROUP_REGION_ROWS = 9, GROUP_REGION_QUIET = 6 };
enum { GROUP_REGION_MAX_ROWS = 18, GROUP_REGION_MAX_COLS = 20, GROUP_REGION_EXPIRY = 30 };
typedef struct {
    uint32_t trail[GROUP_REGION_MAX_ROWS], pending[GROUP_REGION_MAX_ROWS], active[GROUP_REGION_MAX_ROWS];
    uint32_t recent[GROUP_REGION_QUIET][GROUP_REGION_MAX_ROWS];
    uint32_t born[GROUP_REGION_MAX_ROWS*GROUP_REGION_MAX_COLS];
    uint8_t pan_quiet;
    bool after_pan;
} gray_regions_t;

typedef struct {
    _Alignas(uint32_t) uint8_t previous[GROUP_BYTES], anchor[GROUP_BYTES], dirty[GROUP_BYTES];
    _Alignas(uint32_t) uint8_t masks[GROUP_MAX][GROUP_BYTES], black[4][GROUP_BYTES];
    unsigned groups, phase, slot, quiet, broad, tail;
    unsigned burst_start;
    unsigned passes, starts, scenes;
    bool pending, sweeping, from_black;
    bool releasing, returning[2];
    bool expire_paths, small_tiles, one_pass;
    unsigned black_samples;
    unsigned black_frames;
    gray_regions_t regions;
} gray_groups_t;

static inline unsigned gray_scramble(unsigned t)
{
    t=(t+1u)*0x9e3779b9u;
    t=(t^(t>>16))*0x85ebca6bu;
    return t^(t>>13);
}

/* Periodic, dispersed rank pattern. Vary phase and orientation by tile. */
static inline unsigned gray_rank(unsigned x,unsigned y)
{
    static const uint8_t ranks[64]={
        59,40, 2,20,43, 9,45,21,32,13,55,35,56,26, 0,52,
         7,48,28, 5,16,51,38,17,44,23,60,42,33, 8,30,63,
        36, 1,19,12,46,58,22,11,27,57,39,54,24, 3,41,53,
        49,15,31, 6,37,50,18, 4,10,25,47,61,14,29,62,34
    };
    unsigned salt=gray_scramble((y>>3)*25+(x>>3));
    return ranks[((y+salt)&7)*8+((x+(salt>>3))&7)];
}

static inline unsigned gray_flips(unsigned diff)
{
    return (diff | (diff >> 1)) & 0x55;
}

/* Only a short, widespread change to a substantially different image
 * qualifies for a simultaneous pass. A long scroll takes the grouped path. */
static inline bool gray_groups_scene(const gray_groups_t *s,const uint8_t *image)
{
    if (!s->broad || s->broad>24) return false;
    unsigned changed=0, regions=0;
    for (unsigned i=0;i<GROUP_BYTES;i++) {
        unsigned diff=gray_flips(image[i]^s->anchor[i]);
        if (!diff) continue;
        changed+=__builtin_popcount(diff);
        regions |= 1u << ((i/1440)*4 + (i%40)/10);
    }
    return changed>=GROUP_BYTES && __builtin_popcount(regions)>=10;
}

static inline void gray_groups_track_burst(gray_groups_t *s,unsigned changed)
{
    /* Count elapsed samples from the first broad change through
     * the last movement, including intervening narrow scrolls. */
    if (!s->broad && changed>=GROUP_BYTES/2) {
        s->burst_start=s->slot;
        s->broad=1;
    } else if (s->broad && s->broad<=24) {
        s->broad=s->slot-s->burst_start+1;
    }
}

static inline bool gray_groups_track_fade(gray_groups_t *s,const uint8_t *image,
                                          bool changed,bool black)
{
    /* A sustained all-black fade already supplied our reference. Skip
     * only its first direct return. Subsequent changes qualify normally. */
    bool returned=s->from_black && changed;
    if (returned) {
        memset(s->dirty,0,GROUP_BYTES);
        memcpy(s->anchor,image,GROUP_BYTES);
        s->pending=false;
        s->broad=0;
        s->from_black=false;
    }
    if (black) {
        if (s->black_frames<8) ++s->black_frames;
        s->from_black=s->black_frames>=8;
    } else s->black_frames=0;
    return returned;
}

/* Each activity bit is a native 16x16 tile, or 8x8 when small tiles are on.
 * Either way a tile row is covered by one packed word per line; an 8x8 tile
 * owns one half of that word. */
enum {
    REGION_EDGE=16,
    REGION_SMALL_EDGE=8,
    REGION_COLS=GAME_VIEW_PACKED_ROW/sizeof(uint32_t),
    REGION_BITS=(1u<<REGION_COLS)-1,
    REGION_SMALL_BITS=(1u<<(2*REGION_COLS))-1,
};

static inline unsigned gray_regional_rows(const gray_groups_t *s)
{
    return s->small_tiles ? GROUP_REGION_MAX_ROWS : GROUP_REGION_ROWS;
}

static inline unsigned gray_regional_edge(const gray_groups_t *s)
{
    return s->small_tiles ? REGION_SMALL_EDGE : REGION_EDGE;
}

static inline unsigned gray_regional_per_word(const gray_groups_t *s)
{
    return s->small_tiles ? 2 : 1;
}

static inline unsigned gray_regional_all_tiles(const gray_groups_t *s)
{
    return s->small_tiles ? REGION_SMALL_BITS : REGION_BITS;
}

static inline void gray_regional_init(gray_groups_t *s,const uint8_t *image,
                                      const recovery_tuning_t *tuning,bool one_pass)
{
    memset(s,0,sizeof *s);
    s->groups=tuning->groups;
    s->black_samples=(tuning->black_pulses+1)/2; /* Paired scans deliver two pulses per sample. */
    s->expire_paths=!tuning->keep_paths;
    s->small_tiles=tuning->tile_edge==REGION_SMALL_EDGE;
    s->one_pass=one_pass;
    s->quiet=GROUP_REGION_QUIET;
    memcpy(s->previous,image,GROUP_BYTES);
    memcpy(s->anchor,image,GROUP_BYTES);
    for (unsigned j=0;j<GROUP_BYTES*4;j++) {
        unsigned rank=gray_rank(j%160,j/160);
        s->masks[rank*s->groups/64][j/4] |= 1u << (2*(j%4));
    }
}

static inline uint32_t gray_regional_read(const uint8_t *p)
{
    uint32_t word;
    memcpy(&word,p,sizeof word);
    return word;
}

static inline void gray_regional_write(uint8_t *p,uint32_t word)
{
    memcpy(p,&word,sizeof word);
}

static inline uint32_t gray_regional_state_read(const uint8_t *p)
{
    return gray_regional_read(__builtin_assume_aligned(p,sizeof(uint32_t)));
}

static inline void gray_regional_state_write(uint8_t *p,uint32_t word)
{
    gray_regional_write(__builtin_assume_aligned(p,sizeof(uint32_t)),word);
}

static inline void gray_regional_drop(uint8_t *mask,uint32_t flips)
{
    gray_regional_state_write(mask,gray_regional_state_read(mask)&~flips);
}

static inline unsigned gray_regional_flips(uint32_t diff)
{
    /* Each changed pixel has its low bit set. Sum those bits in parallel. */
    uint32_t pairs=(diff+(diff>>2))&UINT32_C(0x33333333);
    uint32_t quads=(pairs+(pairs>>4))&UINT32_C(0x0f0f0f0f);
    return (quads*UINT32_C(0x01010101))>>24;
}

/* Tile bits touched within one packed word: bit 0 for the first 8 pixels
 * of an 8x8 pair, bit 1 for the rest. */
static inline unsigned gray_regional_word_tiles(uint32_t word,bool small)
{
    if (!small) return word!=0;
    return (unsigned)((word&UINT32_C(0xffff))!=0) | ((unsigned)((word>>16)!=0)<<1);
}

static inline unsigned gray_regional_sample(gray_groups_t *s,const uint8_t *image,
                                            uint32_t *activity,bool *black)
{
    const bool small=s->small_tiles;
    const unsigned rows=gray_regional_rows(s), edge=gray_regional_edge(s);
    const unsigned per=gray_regional_per_word(s), word_mask=(1u<<per)-1;
    unsigned changed=0;
    uint32_t all=UINT32_MAX;
    for (unsigned row=0;row<rows;++row) {
        uint32_t touched=0, pending=0;
        unsigned end=(row+1)*edge*GAME_VIEW_PACKED_ROW;
        for (unsigned base=row*edge*GAME_VIEW_PACKED_ROW;base<end;base+=GAME_VIEW_PACKED_ROW) {
            for (unsigned col=0;col<REGION_COLS;++col) {
                unsigned i=base+col*sizeof(uint32_t);
                uint32_t now=gray_regional_read(image+i);
                uint32_t diff=now^gray_regional_state_read(s->previous+i);
                all&=now;
                if (!diff) continue;
                unsigned shift=col*per;
                uint32_t flips=(diff|(diff>>1))&UINT32_C(0x55555555);
                uint32_t gray=(now^(now>>1))&UINT32_C(0x55555555);
                uint32_t dirty=(gray_regional_state_read(s->dirty+i)|flips)&gray;
                gray_regional_state_write(s->previous+i,now);
                gray_regional_state_write(s->dirty+i,dirty);
                touched|=(uint32_t)gray_regional_word_tiles(diff,small)<<shift;
                pending|=(uint32_t)gray_regional_word_tiles(dirty,small)<<shift;
                changed+=gray_regional_flips(flips);
                /* A pixel that changes mid-return no longer owes its half step. */
                if (s->releasing) gray_regional_drop(s->black[1]+i,flips);
                if (s->returning[0]) gray_regional_drop(s->black[2]+i,flips);
                if (s->tail && ((s->regions.active[row]>>shift)&word_mask)) {
                    gray_regional_drop(s->black[0]+i,flips);
                }
            }
        }
        activity[row]=touched;
        s->regions.pending[row]|=pending;
        s->pending|=pending!=0;
    }
    *black=all==UINT32_MAX;
    return changed;
}

static inline unsigned gray_regional_neighbors(unsigned bits,unsigned all_tiles)
{
    return (bits|(bits<<1)|(bits>>1))&all_tiles;
}

static inline unsigned gray_regional_spread(const uint32_t *rows_bits,unsigned row,
                                            unsigned rows)
{
    unsigned bits=rows_bits[row];
    if (row) bits|=rows_bits[row-1];
    if (row+1<rows) bits|=rows_bits[row+1];
    return bits;
}

/* Expire each tile independently after its last movement. The recent
 * activity ring still protects the moving object and its one-tile halo. */
static inline void gray_regional_expire(gray_groups_t *s)
{
    gray_regions_t *r=&s->regions;
    for (unsigned row=0;row<gray_regional_rows(s);++row)
        for (uint32_t tiles=r->trail[row];tiles;tiles&=tiles-1) {
            unsigned col=__builtin_ctz(tiles);
            if (s->slot-r->born[row*GROUP_REGION_MAX_COLS+col]>=GROUP_REGION_EXPIRY)
                r->trail[row]&=~(1u<<col);
        }
}

/* Keep a whole connected footprint blocked while any part of it is still
 * moving. A walking sprite extends the footprint as it moves. Activity in
 * a disjoint footprint can't hold up a repair here. */
static inline void gray_regional_block(gray_groups_t *s,const uint32_t *activity,
                                       uint32_t *blocked,unsigned changed)
{
    gray_regions_t *r=&s->regions;
    const unsigned rows=gray_regional_rows(s), all_tiles=gray_regional_all_tiles(s);
    unsigned breadth=0;
    for (unsigned row=0;row<rows;++row) {
        if (s->expire_paths)
            for (uint32_t added=activity[row];added;added&=added-1)
                r->born[row*GROUP_REGION_MAX_COLS+__builtin_ctz(added)]=s->slot;
        r->trail[row]|=activity[row];
        uint32_t recent=0;
        for (unsigned t=0;t<GROUP_REGION_QUIET;++t) recent|=r->recent[t][row];
        blocked[row]=recent;
        if (recent) breadth+=__builtin_popcount(recent);
    }
    /* A pan can touch every tile. Keep its quiet period global so residual
     * local animation cannot keep the entire pan footprint alive. */
    if (changed>=GROUP_BYTES/2 || breadth>=rows*gray_regional_per_word(s)*REGION_COLS/3) {
        memset(r->trail,0,sizeof r->trail);
        memset(r->recent,0,sizeof r->recent);
        r->pan_quiet=GROUP_REGION_QUIET;
        r->after_pan=true;
        return;
    }
    if (r->pan_quiet) --r->pan_quiet;
    if (s->expire_paths) gray_regional_expire(s);
    bool grew;
    do {
        grew=false;
        for (unsigned row=0;row<rows;++row) {
            unsigned next=gray_regional_neighbors(gray_regional_spread(blocked,row,rows),all_tiles)&r->trail[row];
            grew|=next!=blocked[row];
            blocked[row]=next;
        }
    } while (grew);
    memcpy(r->trail,blocked,rows*sizeof *blocked);
}

/* Half of a packed word that belongs to a tile. */
static inline uint32_t gray_regional_half(bool small,unsigned tile)
{
    if (!small) return UINT32_MAX;
    return (tile&1) ? UINT32_C(0xffff0000) : UINT32_C(0x0000ffff);
}

/* Visit only tiles with a dose to hold or release. The sample scan has
 * already removed overrides for pixels whose real target changed.
 * A release moves its mask from black[0] to black[1]. */
static inline bool gray_regional_tail(gray_groups_t *s,uint8_t *image,bool hold)
{
    const bool small=s->small_tiles;
    const unsigned rows=gray_regional_rows(s), edge=gray_regional_edge(s);
    const unsigned word_shift=small ? 1 : 0;
    uint32_t selected=0;
    for (unsigned row=0;row<rows;++row) {
        for (uint32_t tiles=s->regions.active[row];tiles;tiles&=tiles-1) {
            unsigned tile=__builtin_ctz(tiles);
            uint32_t half=gray_regional_half(small,tile);
            unsigned start=row*edge*GAME_VIEW_PACKED_ROW+(tile>>word_shift)*sizeof(uint32_t);
            unsigned end=start+edge*GAME_VIEW_PACKED_ROW;
            for (unsigned i=start;i<end;i+=GAME_VIEW_PACKED_ROW) {
                uint32_t mask=gray_regional_state_read(s->black[0]+i)&half;
                selected|=mask;
                if (hold) {
                    if (mask) gray_regional_write(image+i,gray_regional_read(image+i)|mask*3);
                } else {
                    gray_regional_state_write(s->black[1]+i,(gray_regional_state_read(s->black[1]+i)&~half)|mask);
                    gray_regional_state_write(s->black[0]+i,gray_regional_state_read(s->black[0]+i)&~half);
                }
            }
        }
    }
    return selected!=0;
}

static inline bool gray_regional_launch(gray_groups_t *s,uint8_t *image,
                                        const uint32_t *ready,bool whole)
{
    const bool small=s->small_tiles;
    const unsigned rows=gray_regional_rows(s), edge=gray_regional_edge(s);
    const unsigned word_shift=small ? 1 : 0;
    unsigned started=0, pending=0;
    for (unsigned row=0;row<rows;++row) {
        uint32_t active=0, queued=s->regions.pending[row];
        for (uint32_t tiles=ready[row];tiles;tiles&=tiles-1) {
            unsigned tile=__builtin_ctz(tiles);
            uint32_t half=gray_regional_half(small,tile);
            unsigned start=row*edge*GAME_VIEW_PACKED_ROW+(tile>>word_shift)*sizeof(uint32_t);
            unsigned end=start+edge*GAME_VIEW_PACKED_ROW;
            uint32_t selected=0, remaining=0;
            for (unsigned i=start;i<end;i+=GAME_VIEW_PACKED_ROW) {
                uint32_t dirty=gray_regional_state_read(s->dirty+i)&half;
                uint32_t groups=whole ? UINT32_MAX : gray_regional_state_read(s->masks[s->phase]+i);
                uint32_t add=dirty&groups;
                remaining|=dirty&~add;
                selected|=add;
                gray_regional_state_write(s->black[0]+i,(gray_regional_state_read(s->black[0]+i)&~half)|add);
                if (!add) continue;
                gray_regional_state_write(s->dirty+i,gray_regional_state_read(s->dirty+i)&~add);
                gray_regional_write(image+i,gray_regional_read(image+i)|add*3);
            }
            if (selected) active|=1u<<tile;
            if (!remaining) queued&=~(1u<<tile);
        }
        s->regions.active[row]=active;
        s->regions.pending[row]=queued;
        started|=active;
        pending|=queued;
    }
    s->pending=pending!=0;
    if (!started) return false;
    ++s->starts;
    s->tail=s->black_samples;
    return true;
}

/* Returns true on the first sample of a new black dose. */
static inline bool gray_regional_frame(gray_groups_t *s,uint8_t *image)
{
    gray_regions_t *r=&s->regions;
    const unsigned rows=gray_regional_rows(s), all_tiles=gray_regional_all_tiles(s);
    uint32_t *activity=r->recent[s->slot++%GROUP_REGION_QUIET];
    bool black;
    unsigned changed=gray_regional_sample(s,image,activity,&black);
    if (changed) {
        s->quiet=0;
        gray_groups_track_burst(s,changed);
    }
    if (gray_groups_track_fade(s,image,changed!=0,black)) memset(r,0,sizeof *r);

    bool scene=false;
    if (!changed && s->quiet<GROUP_REGION_QUIET && ++s->quiet==GROUP_REGION_QUIET) {
        scene=gray_groups_scene(s,image);
        memcpy(s->anchor,image,GROUP_BYTES);
        s->broad=0;
    }
    uint32_t blocked[GROUP_REGION_MAX_ROWS];
    gray_regional_block(s,activity,blocked,changed);

    s->returning[1]=s->returning[0];
    s->returning[0]=s->releasing;
    if (s->returning[1]) memcpy(s->black[3],s->black[2],GROUP_BYTES);
    if (s->releasing) {
        memcpy(s->black[2],s->black[1],GROUP_BYTES);
        memset(s->black[1],0,GROUP_BYTES);
    }
    s->releasing=false;
    if (s->tail) {
        bool hold=--s->tail!=0;
        bool selected=gray_regional_tail(s,image,hold);
        if (hold) return false;
        s->releasing=selected;
    }

    /* Give a short broad burst first refusal at the global quiet point.
     * A long scroll can't start a scene-wide dose. */
    if (r->pan_quiet || (s->broad && s->broad<=24)) {
        s->sweeping=false;
        return false;
    }
    uint32_t queued=0, eligible=0;
    uint32_t ready[GROUP_REGION_MAX_ROWS];
    for (unsigned row=0;row<rows;++row) {
        unsigned nearby=gray_regional_spread(blocked,row,rows);
        queued|=r->pending[row];
        ready[row]=r->pending[row]&~gray_regional_neighbors(nearby,all_tiles);
        eligible|=ready[row];
    }
    s->pending=queued!=0;
    if (!eligible) {
        s->sweeping=false;
        return false;
    }
    if (!s->sweeping) {
        s->sweeping=true;
        s->phase=0;
        ++s->passes;
    }
    if (scene) ++s->scenes;
    /* Tiles still held back by a mover keep their groups when they free up. */
    const bool whole=scene || (s->one_pass && r->after_pan);
    r->after_pan=false;
    bool started=gray_regional_launch(s,image,ready,whole);
    s->phase=(s->phase+1)%s->groups;
    if (!s->pending || whole) s->sweeping=false;
    return started;
}
