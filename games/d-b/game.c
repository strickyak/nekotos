// https://gemini.google.com/share/acaa6a69e4ba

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

// Global array for brick state
byte bricks[NUM_ROWS][NUM_COLS];

// ---------------------------------------------------------
// HELPER FUNCTIONS 
// ---------------------------------------------------------

void init_and_draw_bricks(void) {
    int r, c, y;
    int brick_x, brick_y;
    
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
}

// Returns 1 if a collision happened, 0 if not.
// Takes a pointer to bdy so it can reverse the ball's Y velocity.
int check_and_handle_brick_collisions(int bx, int by, int *bdy) {
    int r, c, y;
    int brick_x, brick_y;
    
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
                    
                    // Bounce the ball by dereferencing and negating the velocity pointer
                    *bdy = -(*bdy);
                    
                    // Return immediately to avoid multiple hits in one frame
                    return 1; 
                }
            }
        }
    }
    return 0;
}

// Convenience function to draw or erase the 2x2 ball
void draw_ball(int bx, int by, byte color) {
    PMode1DrawSpot(Screen, bx, by, color);
    PMode1DrawSpot(Screen, bx + 1, by, color);
    PMode1DrawSpot(Screen, bx, by + 1, color);
    PMode1DrawSpot(Screen, bx + 1, by + 1, color);
}

// ---------------------------------------------------------
// MAIN DEMO SETUP
// ---------------------------------------------------------

void setup(void) {
    // Force the compiler to NOT inline these functions to save registers
    gPin(init_and_draw_bricks);
    gPin(check_and_handle_brick_collisions);

    // Keep local variables to an absolute minimum in the main function
    int frame;
    int bx, by, old_bx, old_by;
    int bdx, bdy;
    byte last_tick; // Changed to track the 60Hz tick

    // Explicitly initialize ball state
    bx = 64;           // SCREEN_W / 2
    by = 68;           // SCREEN_H / 2 + 20
    old_bx = 64;
    old_by = 68;
    
    // Kept velocity at 2 for speed, but change to 1 if it is too fast at 60fps!
    bdx = 2;  
    bdy = -2; 
    
    // Initialize the PMODE1 Screen buffer
    gPMode1Screen(Screen, 0);
    
    // Initial Static Render
    memset(Screen, BG_BLUE_PATTERN, 3072);
    init_and_draw_bricks();
    
    // Draw ball initially so it is visible before the physics loop starts
    draw_ball(bx, by, COLOR_YELLOW);
    
    // Capture the initial 60Hz timer tick
    last_tick = gMono.ticks;
    
    // Run for ~20 seconds at 60 ticks per second (1200 frames)
    for (frame = 0; frame < 1200; frame++) {
        
        // Pace the game to 60 frames per second
        while (gMono.ticks == last_tick) {}
        last_tick = gMono.ticks;
        
        // Save the old position before updating
        old_bx = bx;
        old_by = by;
        
        // Update ball physics
        bx += bdx;
        by += bdy;
        
        // Wall Collisions (Strict canvas clamping)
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
        
        // Brick Collisions
        // We pass the address of bdy (&bdy) so the function can alter the Y velocity
        check_and_handle_brick_collisions(bx, by, &bdy);
                 
        // Differential Ball Rendering
        draw_ball(old_bx, old_by, COLOR_BLUE);     // Erase old position
        draw_ball(bx, by, COLOR_YELLOW);           // Draw new position
    }
}

void loop(void) {
    // Empty loop required by the NekotOS framework
}
