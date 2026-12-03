#!/usr/bin/env python3
"""Stock rendering: skip identical images, clean after 30 partials, switch safely."""
from host_build import DISPLAY_MODULES, run

run(r'''
#include "fast_display.h"
#include "display_config.h"
#include "screen.h"
#include "host_panel.h"
#include "host_fakes.h"
#include <assert.h>
#include <string.h>
int main(void) {
    host_fakes_reset(); host_panel_reset();
    display_config_t config={.mode=DISPLAY_STANDARD}; display_config_set(&config);
    uint8_t *p=screen_panel(); memset(p,255,5000);
    assert(screen_present(true));
    assert(host_panel.fulls==1 && !host_panel.explicit_masks && !host_panel.fast_transport);
    assert(!screen_pending());
    assert(screen_present(false) && !screen_partial_activations() && !host_panel.stock_partials);
    for(unsigned i=0;i<30;++i) {
        p[i]^=255;
        assert(screen_present(true));
        assert(host_panel.stock_partials==i+1 && host_panel.fulls==1);
        assert(screen_partial_activations()==1 && !screen_pending() && !host_panel.analog);
    }
    assert(screen_present(false) && host_panel.fulls==1);
    p[30]^=255; assert(screen_present(true));
    assert(host_panel.fulls==2 && host_panel.stock_partials==30);
    assert(!memcmp(p,host_panel.physical,5000));
    host_clock_us+=1000000;
    assert(screen_service()==0 && !host_panel.analog_offs); /* CF already powered down. */
    config.mode=DISPLAY_GRAYSCALE; display_config_set(&config);
    assert(screen_present(true) && host_panel.explicit_masks && host_panel.fast_transport);
    config.mode=DISPLAY_STANDARD; display_config_set(&config);
    assert(screen_present(true) && !host_panel.explicit_masks && !host_panel.fast_transport);
    p[40]^=255; host_panel.scan_fails=true;
    assert(!screen_present(true) && screen_failed());
    assert(host_panel.stock_partials==30);
    return 0;
}
''', modules=DISPLAY_MODULES, fakes=['host_panel.c'])
print('PASS: stock partials, unchanged frames, 30-partial cleanup, mode switching and failures')
