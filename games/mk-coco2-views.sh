#!/bin/sh
set -x

count=$(ls ../data/coco2/*.png.h | wc -l)

this=1
for h in ../data/coco2/*.png.h
do
    if [ test -s "$h" ]
    then
        : good
    else
        continue
    fi

    if [ $this = $count ]
    then
        next=1
    else
        next=$(expr 1 + $this)
    fi

    b=$(basename $h .h)
    s=$(echo $b | dd bs=1 count=30)
    y="_y$this"
    mkdir -p "$y"

    cat  >"$y"/game.c  <<END
#include "kernel/public.h"

gLOADSCREEN(G, 24, "coco2/$b.bin");

struct image_data {
    gbyte pmode;
    gbyte colorset;
    gword width;
    gbyte height;
    gword framebuffer_size;
} ImageMeta =
#include "data/coco2/$b.h"
;

#include "lib/format.h"
#include "lib/wait_for_tick.h"

void ToVdgText(char* s) {
    for ( ; *s ; s++ ) {
        if (96 <= *s && *s <= 127) {
            *s -= 32;  // Eliminate lowercase
        }
        *s &= 63;
    }
}

void loop() {}

char buf[60];

void setup() {
    gNetworkLog("hello $y $s");

    switch (ImageMeta.pmode) {
    case 1:
        gPMode1Screen(G, ImageMeta.colorset);
    break;
    case 3:
        gPMode3Screen(G, ImageMeta.colorset);
    break;
    case 4:
        gPMode4Screen(G, ImageMeta.colorset);
    break;
    default:
      gFatal("bad pmode", ImageMeta.pmode);
    }

    for (gword i = 0; i < 50; i++) {
        WaitFor10HzTick();
    }

    gNetworkLog("bye $y $s");

    memset(0x420, 128, 0x600-0x420);

    Sprintf(buf, "  %s %s %d, %d  ",
        gWall.dow, gWall.moy, gWall.day, gWall.year2000 + 2000);
    ToVdgText(buf);
    memcpy(0x500, buf, strlen(buf));

    Sprintf(buf, "  %d:%d:%d  ",
        gWall.hour, gWall.minute, gWall.second);
    ToVdgText(buf);
    memcpy(0x520, buf, strlen(buf));

    Sprintf(buf, "Up Next: .y$next");
    ToVdgText(buf);
    memcpy(0x5A0, buf, strlen(buf));

    for (gword i = 0; i < 10; i++) {
        WaitFor10HzTick();
    }

    gNetworkLog("chain .y$next");
    gGameChain(".y$next");
}
END

    this=$(expr 1 + $this)
done
