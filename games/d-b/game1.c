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
    // Initialize the PMODE1 Screen buffer
    gPMode1Screen(Screen, 0);
    
    // Initialize all bricks to active
    for (int r = 0; r < NUM_ROWS; r++) {
        for (int c = 0; c < NUM_COLS; c++) {
            bricks[r][c] = 1;
        }
    }
    
    // Ball state (start in the lower middle, moving up towards bricks)
    int bx = SCREEN_W / 2;
    int by = SCREEN_H / 2 + 20;
    int bdx = 2;  // X velocity
    int bdy = -2; // Y velocity (negative moves UP the screen)
    
    byte last_decis = gMono.decis;
    
    // Run for ~60 seconds at 10 ticks per second (600 deciseconds)
    for (int frame = 0; frame < 600; frame++) {
        
        // Pace the game to 10 frames per second
        while (gMono.decis == last_decis) {
            // Wait for the decisecond timer to change
        }
        last_decis = gMono.decis;
        
        // 1. Clear the screen to Blue
        memset(Screen, BG_BLUE_PATTERN, 3072);
        
        // 2. Update ball physics
        bx += bdx;
        by += bdy;
        
        // 3. Wall Collisions (All 4 sides)
        // Left & Right walls (ball is 2x2, so check against SCREEN_W - 2)
        if (bx <= 0) {
            bx = 0;
            bdx = -bdx;
        } else if (bx >= SCREEN_W - 2) {
            bx = SCREEN_W - 2;
            bdx = -bdx;
        }
        
        // Top & Bottom walls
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
                    // Calculate brick boundaries
                    int brick_x = BRICK_START_X + c * (BRICK_W + BRICK_GAP_X);
                    int brick_y = BRICK_START_Y + r * (BRICK_H + BRICK_GAP_Y);
                    
                    // Simple AABB (Axis-Aligned Bounding Box) collision detection
                    // Ball is 2x2 pixels, brick is BRICK_W x BRICK_H
                    if (bx + 1 >= brick_x && bx <= brick_x + BRICK_W &&
                        by + 1 >= brick_y && by <= brick_y + BRICK_H) {
                        
                        // Destroy the brick
                        bricks[r][c] = 0;
                        
                        // Bounce the ball (simple Y-axis reflection for this demo)
                        bdy = -bdy;
                        
                        // Break out of loops to avoid multiple hits in a single frame
                        goto collision_handled;
                    }
                }
            }
        }
        collision_handled:
        
        // 5. Render Bricks
        for (int r = 0; r < NUM_ROWS; r++) {
            for (int c = 0; c < NUM_COLS; c++) {
                if (bricks[r][c]) {
                    int brick_x = BRICK_START_X + c * (BRICK_W + BRICK_GAP_X);
                    int brick_y = BRICK_START_Y + r * (BRICK_H + BRICK_GAP_Y);
                    
                    // Draw the brick by stacking horizontal lines
                    for (int y = 0; y < BRICK_H; y++) {
                        PMode1DrawHorz(Screen, PMode1DrawSpot, brick_x, brick_y + y, COLOR_RED, BRICK_W);
                    }
                }
            }
        }
                 
        // 6. Render Ball (2x2 square)
        PMode1DrawSpot(Screen, bx, by, COLOR_YELLOW);
        PMode1DrawSpot(Screen, bx + 1, by, COLOR_YELLOW);
        PMode1DrawSpot(Screen, bx, by + 1, COLOR_YELLOW);
        PMode1DrawSpot(Screen, bx + 1, by + 1, COLOR_YELLOW);
    }
}

void loop(void) {
    // Empty loop required by the NekotOS framework
}
