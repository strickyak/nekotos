#!/bin/sh
set -x

count=$(ls ../data/pmode1/*.png.h | wc -l)

this=1
for h in ../data/pmode1/*.png.h
do
    if [ $this = $count ]
    then
        next=1
    else
        next=$(expr 1 + $this)
    fi

    b=$(basename $h)
    z="z$this"
    mkdir -p "$z"

    cat  >"$z"/game.c  <<END
#include "kernel/public.h"

gSCREEN(G, 12);  // G for PMode1 Graphics (3K == 12 pages)

gbyte Image[] = {
#include "data/pmode1/$b"
};

#include "lib/format.h"
#include "lib/wait_for_tick.h"

void ToVdgText(char* s) {
    for ( ; *s ; s++ ) {
        if (96 <= *s && *s <= 127) {
            *s -= 32;  // Eliminate lowercase
        }
        #if 0
        if (32 <= *s && *s <= 63) {
            *s += 64;  // Not inverted
        }
        #endif
        *s &= 63;
    }
}

void loop() {}

char buf[60];
void setup() {
    gPMode1Screen(G, 0);
    gNetworkLog("oh hi hello $z $b");
    gNetworkLog("a $z $b");
    gNetworkLog("b $z $b");
    gNetworkLog("c $z $b");
    for (gword i = 0; i < 12 * 256; i++) {
        G[i] = Image[i];
    }
    // memcpy_words((void*)G, (void*)Image, 6 * 256);
    gNetworkLog("d $z $b");
    gNetworkLog("e $z $b");
    gNetworkLog("image $z $b");

    for (gword i = 0; i < 50; i++) {
        WaitFor10HzTick();
    }

    gNetworkLog("bye $z $b");

    //for (gword p = 0x420; p < 0x600; p++) {
        //gPoke1(p, 129);
    //}
    memset(0x420, 128, 0x600-0x420);
    Sprintf(buf, "  %s %s %d, %d  ",
        gWall.dow, gWall.moy, gWall.day, gWall.year2000 + 2000);
    ToVdgText(buf);
    memcpy(0x500, buf, strlen(buf));
    Sprintf(buf, "  %d:%d:%d  ",
        gWall.hour, gWall.minute, gWall.second);
    ToVdgText(buf);
    memcpy(0x520, buf, strlen(buf));


    gNetworkLog("chain z$next");
    gGameChain("z$next");
}
END

    this=$(expr 1 + $this)
done
