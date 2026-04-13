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
#define COLOR_WHITE  1 // Using Yellow (1) as the brightest color for "White"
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
    // Initialize the PMODE1 Screen buffer
    gPMode1Screen(Screen, 0);
    
    // 1. Initial Static Render (Done once!)
    // Clear the screen to Blue
    memset(Screen, BG_BLUE_PATTERN, 3072);
    
    // Initialize and draw all bricks initially
    for (int r = 0; r < NUM_ROWS; r++) {
        for (int c = 0; c < NUM_COLS; c++) {
            bricks[r][c] = 1;
            
            int brick_x = BRICK_START_X + c * (BRICK_W + BRICK_GAP_X);
            int brick_y = BRICK_START_Y + r * (BRICK_H + BRICK_GAP_Y);
            
            // Draw the red brick
            for (int y = 0; y < BRICK_H; y++) {
                PMode1DrawHorz(Screen, PMode1DrawSpot, brick_x, brick_y + y, COLOR_RED, BRICK_W);
            }
        }
    }
    
    // Ball state
    int bx = SCREEN_W / 2;
    int by = SCREEN_H / 2 + 20;
    int old_bx = bx;
    int old_by = by;
    int bdx = 2;  
    int bdy = -2; 
    
    byte last_decis = gMono.decis;
    
    // Run for ~60 seconds at 10 ticks per second (600 deciseconds)
    for (int frame = 0; frame < 600; frame++) {
        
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
        
        // 3. Wall Collisions
        if (bx <= 0) {
            bx = 0;
            bdx = -bdx;
        } else if (bx >= SCREEN_W - 2) {
            bx = SCREEN_W - 2;
            bdx = -bdx;
        }
        
        if (by <= 0) {
            by = 0;
            bdy = -bdy;
        } else if (by >= SCREEN_H - 2) {
            by = SCREEN_H - 2;
            bdy = -bdy;
        }
        
        // 4. Brick Collisions
        for (int r = 0; r < NUM_ROWS; r++) {
            for (int c = 0; c < NUM_COLS; c++) {
                if (bricks[r][c]) {
                    int brick_x = BRICK_START_X + c * (BRICK_W + BRICK_GAP_X);
                    int brick_y = BRICK_START_Y + r * (BRICK_H + BRICK_GAP_Y);
                    
                    if (bx + 1 >= brick_x && bx <= brick_x + BRICK_W &&
                        by + 1 >= brick_y && by <= brick_y + BRICK_H) {
                        
                        // Mark as destroyed
                        bricks[r][c] = 0;
                        
                        // Erase the brick by drawing over it in background Blue
                        for (int y = 0; y < BRICK_H; y++) {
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
        
        // Draw new ball (Draw with White/Yellow)
        PMode1DrawSpot(Screen, bx, by, COLOR_WHITE);
        PMode1DrawSpot(Screen, bx + 1, by, COLOR_WHITE);
        PMode1DrawSpot(Screen, bx, by + 1, COLOR_WHITE);
        PMode1DrawSpot(Screen, bx + 1, by + 1, COLOR_WHITE);
    }
}

void loop(void) {
    // Empty loop required by the NekotOS framework
}
