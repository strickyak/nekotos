#include <kernel/public.h>
#include <lib/drawspot.h>
#include <lib/drawline.h>
// #include <string.h>

// Allocate 3072 bytes (12 pages * 256 bytes) for the PMODE1 screen buffer
gSCREEN(Screen, 12);

// PMODE1 128x96 resolution constants
#define SCREEN_W 128
#define SCREEN_H 96

// CoCo Color Set 1 Constants
#define COLOR_YELLOW 1
#define COLOR_BLUE   2

// 0xAA is the byte pattern for 4 blue pixels (binary 10101010)
#define BG_BLUE_PATTERN 0xAA 

#define PADDLE_H 16
#define PADDLE_OFFSET 4

void setup(void) {
    // Standard initialization to set the hardware VDG to our screen buffer 
    // and set it to PMODE 1 (assuming a typical NekotOS setup function here).
    // SysSetVdgPmode1(Screen); 
    
    // Ball state
    int bx = SCREEN_W / 2;
    int by = SCREEN_H / 2;
    int bdx = 3;  // X velocity
    int bdy = 2;  // Y velocity
    
    // Paddle states (Y center)
    int left_py = SCREEN_H / 2;
    int right_py = SCREEN_H / 2;
    
    byte last_decis = gMono.decis;
    
    // Run for ~15 seconds at 10 ticks per second (150 frames)
    for (int frame = 0; frame < 150; frame++) {
        
        // Pace the game to 10 frames per second
        while (gMono.decis == last_decis) {
            // Spin-wait for the next decisecond. 
            // If NekotOS has a SysYield(), it would be ideal to call it here.
        }
        last_decis = gMono.decis;
        
        // 1. Clear the screen to Blue1
        // 12 pages * 256 = 3072 bytes
        memset(Screen, BG_BLUE_PATTERN, 3072);
        
        // 2. Update ball physics
        bx += bdx;
        by += bdy;
        
        // Top and bottom screen bounds checking
        if (by <= 0) {
            by = 0;
            bdy = -bdy;
        } else if (by >= SCREEN_H - 1) {
            by = SCREEN_H - 1;
            bdy = -bdy;
        }
        
        // 3. Update Paddles (Simple AI tracking the ball's Y axis)
        left_py = by; 
        right_py = by;
        
        // Clamp paddles to screen edges
        if (left_py < PADDLE_H / 2) left_py = PADDLE_H / 2;
        if (left_py > SCREEN_H - 1 - PADDLE_H / 2) left_py = SCREEN_H - 1 - PADDLE_H / 2;
        
        if (right_py < PADDLE_H / 2) right_py = PADDLE_H / 2;
        if (right_py > SCREEN_H - 1 - PADDLE_H / 2) right_py = SCREEN_H - 1 - PADDLE_H / 2;
        
        // 4. Ball & Paddle Collision
        // Left Paddle
        if (bx <= PADDLE_OFFSET && bx > 0) {
            if (by >= left_py - PADDLE_H/2 && by <= left_py + PADDLE_H/2) {
                bx = PADDLE_OFFSET + 1; // Prevent getting stuck inside paddle
                bdx = -bdx;
            }
        }
        // Right Paddle
        if (bx >= SCREEN_W - 1 - PADDLE_OFFSET && bx < SCREEN_W - 1) {
            if (by >= right_py - PADDLE_H/2 && by <= right_py + PADDLE_H/2) {
                bx = SCREEN_W - 2 - PADDLE_OFFSET; // Prevent getting stuck
                bdx = -bdx;
            }
        }
        
        // If ball passes paddles (score), reset it to center
        if (bx < 0 || bx >= SCREEN_W) {
            bx = SCREEN_W / 2;
            by = SCREEN_H / 2;
        }

        // 5. Render
        // Draw the left paddle
        DrawLine(Screen, PADDLE_OFFSET, left_py - PADDLE_H/2, 
                 PADDLE_OFFSET, left_py + PADDLE_H/2, COLOR_YELLOW);
                 
        // Draw the right paddle
        DrawLine(Screen, SCREEN_W - 1 - PADDLE_OFFSET, right_py - PADDLE_H/2, 
                 SCREEN_W - 1 - PADDLE_OFFSET, right_py + PADDLE_H/2, COLOR_YELLOW);
                 
        // Draw the ball (using DrawSpot for a single pixel)
        DrawSpot(Screen, bx, by, COLOR_YELLOW);
        
        // Optional: Make the ball a 2x2 square so it's easier to see on a CRT
        DrawSpot(Screen, bx + 1, by, COLOR_YELLOW);
        DrawSpot(Screen, bx, by + 1, COLOR_YELLOW);
        DrawSpot(Screen, bx + 1, by + 1, COLOR_YELLOW);
    }
}
