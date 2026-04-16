#include <kernel/public.h>
#include <lib/drawspot.h>
#include <lib/drawline.h>

typedef gbyte byte;

// Allocate 3072 bytes (12 pages * 256 bytes) for the PMODE1 screen buffer
gSCREEN(Screen, 12);

// PMODE1 128x96 resolution constants
#define SCREEN_W 128
#define SCREEN_H 96

// CoCo Color Set 1 Constants
#define COLOR_YELLOW 1
#define COLOR_BLUE   2
#define COLOR_RED    3

// 0xAA is the byte pattern for 4 blue pixels (binary 10101010)
#define BG_BLUE_PATTERN 0xAA 

// Brick layout configuration
#define NUM_ROWS 4
#define NUM_COLS 8
#define BRICK_W  12
#define BRICK_H  4
#define BRICK_GAP_X 4
#define BRICK_GAP_Y 4
#define BRICK_START_X 2
#define BRICK_START_Y 10

// Array to track which bricks are still active (1) or destroyed (0)
byte bricks[NUM_ROWS][NUM_COLS];

void setup(void) {
    // ---------------------------------------------------------
    // DECLARE ALL VARIABLES AT THE TOP (Retro Compiler Safe)
    // ---------------------------------------------------------
    int r, c, y, frame;
    int bx, by, old_bx, old_by;
    int bdx, bdy;
    int brick_x, brick_y;
    byte last_decis;

    // Explicitly initialize ball state
    bx = 64;           // SCREEN_W / 2
    by = 68;           // SCREEN_H / 2 + 20
    old_bx = 64;
    old_by = 68;
    bdx = 2;  
    bdy = -2; 
    
    // Initialize the PMODE1 Screen buffer
    gPMode1Screen(Screen, 0);
    
    // 1. Initial Static Render (Done once!)
    memset(Screen, BG_BLUE_PATTERN, 3072);
    
    for (r = 0; r < NUM_ROWS; r++) {
        for (c = 0; c < NUM_COLS; c++) {
            bricks[r][c] = 1;
            
            brick_x = BRICK_START_X + c * (BRICK_W + BRICK_GAP_X);
            brick_y = BRICK_START_Y + r * (BRICK_H + BRICK_GAP_Y);
            
            for (y = 0; y < BRICK_H; y++) {
                PMode1DrawHorz(Screen, PMode1DrawSpot, brick_x, brick_y + y, COLOR_RED, BRICK_W);
            }
        }
    }
    
    // Draw ball initially so it is visible before the physics loop starts
    PMode1DrawSpot(Screen, bx, by, COLOR_YELLOW);
    PMode1DrawSpot(Screen, bx + 1, by, COLOR_YELLOW);
    PMode1DrawSpot(Screen, bx, by + 1, COLOR_YELLOW);
    PMode1DrawSpot(Screen, bx + 1, by + 1, COLOR_YELLOW);
    
    // Capture the initial timer tick
    last_decis = gMono.decis;
    
    // Run for ~60 seconds at 10 ticks per second (600 deciseconds)
    for (frame = 0; frame < 600; frame++) {
        
        // Pace the game to 10 frames per second
        while (gMono.decis == last_decis) {
            // Wait for the decisecond timer to change
        }
        last_decis = gMono.decis;
        
        // Save the old position before updating
        old_bx = bx;
        old_by = by;
        
        // 2. Update ball physics
        bx += bdx;
        by += bdy;
        
        // 3. Wall Collisions (Strict canvas clamping)
        if (bx < 0) {
            bx = 0;
            bdx = -bdx;
        } else if (bx > SCREEN_W - 2) {
            bx = SCREEN_W - 2;
            bdx = -bdx;
        }
        
        if (by < 0) {
            by = 0;
            bdy = -bdy;
        } else if (by > SCREEN_H - 2) {
            by = SCREEN_H - 2;
            bdy = -bdy;
        }
        
        // 4. Brick Collisions
        for (r = 0; r < NUM_ROWS; r++) {
            for (c = 0; c < NUM_COLS; c++) {
                if (bricks[r][c]) {
                    brick_x = BRICK_START_X + c * (BRICK_W + BRICK_GAP_X);
                    brick_y = BRICK_START_Y + r * (BRICK_H + BRICK_GAP_Y);
                    
                    // Precise AABB collision checking
                    if (bx + 1 >= brick_x && bx <= brick_x + BRICK_W - 1 &&
                        by + 1 >= brick_y && by <= brick_y + BRICK_H - 1) {
                        
                        // Mark as destroyed
                        bricks[r][c] = 0;
                        
                        // Erase the brick by drawing over it in background Blue
                        for (y = 0; y < BRICK_H; y++) {
                            PMode1DrawHorz(Screen, PMode1DrawSpot, brick_x, brick_y + y, COLOR_BLUE, BRICK_W);
                        }
                        
                        // Bounce the ball
                        bdy = -bdy;
                        goto collision_handled;
                    }
                }
            }
        }
        collision_handled:
                 
        // 5. Differential Ball Rendering
        // Erase old ball (Draw over with Blue)
        PMode1DrawSpot(Screen, old_bx, old_by, COLOR_BLUE);
        PMode1DrawSpot(Screen, old_bx + 1, old_by, COLOR_BLUE);
        PMode1DrawSpot(Screen, old_bx, old_by + 1, COLOR_BLUE);
        PMode1DrawSpot(Screen, old_bx + 1, old_by + 1, COLOR_BLUE);
        
        // Draw new ball (Draw with Yellow)
        PMode1DrawSpot(Screen, bx, by, COLOR_YELLOW);
        PMode1DrawSpot(Screen, bx + 1, by, COLOR_YELLOW);
        PMode1DrawSpot(Screen, bx, by + 1, COLOR_YELLOW);
        PMode1DrawSpot(Screen, bx + 1, by + 1, COLOR_YELLOW);
    }
}

void loop(void) {
    // Empty loop required by the NekotOS framework
}
