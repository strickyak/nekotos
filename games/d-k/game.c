#include <kernel/public.h>
#include <lib/drawspot.h>
#include <lib/drawline.h>

typedef gbyte byte;

// Screen allocation
gSCREEN(Screen, 12);

// PMODE1 Constants
#define SCREEN_W 128
#define SCREEN_H 96

// CoCo Color Set 1
#define COLOR_GREEN  0
#define COLOR_YELLOW 1
#define COLOR_BLUE   2
#define COLOR_RED    3

#define BG_BLUE_PATTERN 0xAA 

// Game Configuration
#define MAX_BARRELS 6

// Global Barrel State
gZEROED int b_x[MAX_BARRELS];
gZEROED int b_y[MAX_BARRELS];
gZEROED byte b_state[MAX_BARRELS]; 
// States: 0=Inactive, 1=Roll Right, 2=Roll Left, 3=Falling

// Hero State
int h_x, h_y;
int h_dir;     // 1 (Right) or -1 (Left)
int h_state;   // 0=Walk, 1=Climb, 2=Jump
int h_jticks;  // Jump timer

int game_over; // 0=Play, 1=Win (Princess), 2=Lose (Barrel)

// ---------------------------------------------------------
// HELPER FUNCTIONS 
// ---------------------------------------------------------

void draw_rect(int x, int y, int w, int h, byte color) {
    int i;
    for (i = 0; i < h; i++) {
        if (y + i >= 0 && y + i < SCREEN_H && x >= 0 && x + w <= SCREEN_W) {
            PMode1DrawHorz(Screen, PMode1DrawSpot, x, y + i, color, w);
        }
    }
}

// 1. FIXED PLATFORM ALIGNMENT
// Adjusted the widths so barrels cleanly fall off the edge of one 
// platform and perfectly land on the protruding platform below it.
void draw_map(void) {
    // 4 Girders (Platforms)
    draw_rect(0, 88, 128, 4, COLOR_RED);  // Plat 0 (Bottom - full width)
    draw_rect(0, 68, 110, 4, COLOR_RED);  // Plat 1 (Left-aligned)
    draw_rect(18, 48, 110, 4, COLOR_RED); // Plat 2 (Right-aligned)
    draw_rect(0, 28, 110, 4, COLOR_RED);  // Plat 3 (Left-aligned)

    // Ladders (Green rails)
    // Ladder 0: Plat 0 to 1
    draw_rect(100, 72, 2, 16, COLOR_GREEN); 
    draw_rect(104, 72, 2, 16, COLOR_GREEN); 
    // Ladder 1: Plat 1 to 2
    draw_rect(28, 52, 2, 16, COLOR_GREEN);
    draw_rect(32, 52, 2, 16, COLOR_GREEN);
    // Ladder 2: Plat 2 to 3
    draw_rect(100, 32, 2, 16, COLOR_GREEN);
    draw_rect(104, 32, 2, 16, COLOR_GREEN);

    // Donkey Kong (Top Left)
    draw_rect(4, 16, 12, 12, COLOR_RED);
    // Princess (Top Right Goal)
    draw_rect(50, 16, 8, 12, COLOR_GREEN);
}

void spawn_barrel(void) {
    int i;
    for (i = 0; i < MAX_BARRELS; i++) {
        if (b_state[i] == 0) {
            b_x[i] = 18;
            b_y[i] = 24; // Start on Top Plat right next to DK
            b_state[i] = 1; // Roll Right
            break;
        }
    }
}

void update_barrels(void) {
    int i, bx, by;
    byte bs;

    for (i = 0; i < MAX_BARRELS; i++) {
        bs = b_state[i];
        if (bs == 0) continue;

        bx = b_x[i];
        by = b_y[i];

        draw_rect(bx, by, 4, 4, COLOR_BLUE); // Erase old

        // 2. FIXED BARREL DROP LOGIC
        // Coordinates now perfectly match the aligned map edges
        if (bs == 1) { // Rolling Right
            bx += 2;
            if (by == 24 && bx >= 108) bs = 3; // Drop from Plat 3 to Plat 2
            else if (by == 64 && bx >= 108) bs = 3; // Drop from Plat 1 to Plat 0
        } 
        else if (bs == 2) { // Rolling Left
            bx -= 2;
            if (by == 44 && bx <= 16) bs = 3; // Drop from Plat 2 to Plat 1
            else if (by == 84 && bx <= 4) bs = 0; // Fall into oil drum (destroy)
        } 
        else if (bs == 3) { // Falling Down
            by += 2;
            if (by == 44) bs = 2; // Land on Plat 2, roll Left
            else if (by == 64) bs = 1; // Land on Plat 1, roll Right
            else if (by == 84) bs = 2; // Land on Plat 0, roll Left
        }

        b_x[i] = bx;
        b_y[i] = by;
        b_state[i] = bs;

        if (bs != 0) {
            draw_rect(bx, by, 4, 4, COLOR_GREEN); // Draw new
            
            // Collision Detection with Hero
            if (h_x + 3 >= bx && h_x <= bx + 3 && h_y + 3 >= by && h_y <= by + 3) {
                game_over = 2; // Squashed!
            }
        }
    }
}

void update_hero(void) {
    int i, bx, dist;
    
    draw_rect(h_x, h_y, 4, 4, COLOR_BLUE); // Erase Mario
    
    if (h_state == 0) { // WALKING STATE
        // AI: Check for approaching barrels to jump over
        for (i = 0; i < MAX_BARRELS; i++) {
            if (b_state[i] != 0 && b_y[i] == h_y) {
                bx = b_x[i];
                dist = bx - h_x;
                if (h_dir == 1 && dist > 0 && dist < 20 && b_state[i] == 2) {
                    h_state = 2; h_jticks = 12; break;
                }
                if (h_dir == -1 && dist < 0 && dist > -20 && b_state[i] == 1) {
                    h_state = 2; h_jticks = 12; break;
                }
            }
        }
        
        if (h_state == 0) {
            h_x += h_dir;
            
            // Grab ladders automatically
            if (h_y == 84 && h_x >= 100) { h_x = 100; h_state = 1; }
            else if (h_y == 64 && h_x <= 28) { h_x = 28; h_state = 1; }
            else if (h_y == 44 && h_x >= 100) { h_x = 100; h_state = 1; }
            else if (h_y == 24 && h_x <= 54) { game_over = 1; } // Reached Princess!
        }
    } 
    else if (h_state == 1) { // CLIMBING STATE
        h_y -= 1;
        
        // 3. THE "ERASED LADDER" FIX
        // Repaint the green ladder rails immediately below his feet
        draw_rect(h_x, h_y + 4, 2, 2, COLOR_GREEN);
        draw_rect(h_x + 4, h_y + 4, 2, 2, COLOR_GREEN);
        
        // Check if reached the top of a ladder
        if (h_y == 64) { h_state = 0; h_dir = -1; }      // Now on Plat 1
        else if (h_y == 44) { h_state = 0; h_dir = 1; }  // Now on Plat 2
        else if (h_y == 24) { h_state = 0; h_dir = -1; } // Now on Plat 3
    } 
    else if (h_state == 2) { // JUMPING STATE
        h_jticks--;
        
        // 4. THE OFF-BY-ONE FIX
        // Using >= 6 guarantees exactly 6 frames up, and 6 frames down.
        // Net Y displacement is exactly 0, so he lands cleanly on the platform!
        if (h_jticks >= 6) h_y -= 2;
        else h_y += 2;
        
        h_x += h_dir; 
        
        if (h_jticks == 0) {
            h_state = 0; // Landed safely
        }
    }
    
    draw_rect(h_x, h_y, 4, 4, COLOR_YELLOW); // Draw Mario
}

// ---------------------------------------------------------
// MAIN DEMO SETUP
// ---------------------------------------------------------

void setup(void) {
    gPin(draw_rect);
    gPin(draw_map);
    gPin(spawn_barrel);
    gPin(update_barrels);
    gPin(update_hero);

    int i, frame;
    byte last_tick;

    gPMode1Screen(Screen, 0);
    memset(Screen, BG_BLUE_PATTERN, 3072);
    
    draw_map();
    
    for (i = 0; i < MAX_BARRELS; i++) {
        b_state[i] = 0;
    }
    
    // Init Mario at the bottom left
    h_x = 4;
    h_y = 84;
    h_dir = 1;
    h_state = 0;
    game_over = 0;

    last_tick = gMono.ticks;
    
    for (frame = 0; frame < 3600; frame++) { // Run up to 60 seconds
        
        while (gMono.ticks == last_tick) {} // 60Hz Pace
        last_tick = gMono.ticks;
        
        // Using Bitwise AND 63 instead of expensive Modulo 60
        if ((frame & 63) == 0) {
            spawn_barrel();
        }
        
        update_barrels();
        update_hero();
        
        if (game_over == 1) {
            // WIN: Draw Hero Red to celebrate
            draw_rect(h_x, h_y, 4, 4, COLOR_RED);
            return;
        } else if (game_over == 2) {
            // LOSE: Draw Hero Blue (disappear) 
            draw_rect(h_x, h_y, 4, 4, COLOR_BLUE);
            return;
        }
    }
}

void loop(void) {
    // Empty
}
