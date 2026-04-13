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

// Grid is 32 columns (128/4) by 24 rows (96/4)
// gZEROED moves this large array out of the tiny 128-byte .bss region!
gZEROED byte board[768]; 

// Global piece state
int cur_x, cur_y;
int cur_shape;
byte cur_color;
int cur_bias; // -1 (Left), 0 (Center), 1 (Right)

// 7 Standard shapes (4 blocks per shape, defined as X,Y offsets)
const byte shapes[7][8] = {
    {0,1, 1,1, 2,1, 3,1}, // I
    {1,1, 2,1, 1,2, 2,2}, // O
    {1,1, 0,2, 1,2, 2,2}, // T
    {1,1, 1,2, 1,3, 2,3}, // L
    {2,1, 2,2, 2,3, 1,3}, // J
    {1,1, 2,1, 0,2, 1,2}, // S
    {0,1, 1,1, 1,2, 2,2}  // Z
};

// ---------------------------------------------------------
// HELPER FUNCTIONS (Pinned to avoid inlining)
// ---------------------------------------------------------

// Draws a single 4x4 block at GRID coordinates cx, cy
void draw_block(int cx, int cy, byte color) {
    int sx = cx << 2; // Equivalent to cx * 4
    int sy = cy << 2; // Equivalent to cy * 4
    int y;
    for (y = 0; y < 4; y++) {
        PMode1DrawHorz(Screen, PMode1DrawSpot, sx, sy + y, color, 4);
    }
}

// Draws the current 4-block piece
void draw_piece(int x, int y, int shape, byte color) {
    int i, bx, by;
    for (i = 0; i < 8; i += 2) {
        bx = x + shapes[shape][i];
        by = y + shapes[shape][i+1];
        // Only draw if on screen
        if (by >= 0 && by < 24 && bx >= 0 && bx < 32) {
            draw_block(bx, by, color);
        }
    }
}

// Spawns a new piece at the top
void spawn_piece(void) {
    int rv;
    
    // Pick shape: bitwise AND 7 (values 0-7). Clamp 7 to 0.
    rv = (gMono.ticks + gMono.decis) & 7;
    if (rv == 7) rv = 0;
    cur_shape = rv;
    
    // Pick color: bitwise AND 3 (values 0-3). 
    // We want Green(0), Yellow(1), Red(3). If Blue(2), change to Red(3).
    rv = (gMono.ticks >> 1) & 3; 
    if (rv == 2) rv = 3; 
    cur_color = (byte)rv;
    
    // Pick bias using higher bits: bitwise AND 3
    rv = (gMono.ticks >> 2) & 3;
    if (rv == 0) cur_bias = -1;       // Left bias
    else if (rv == 1) cur_bias = 1;   // Right bias
    else cur_bias = 0;                // Center bias (2 and 3)
    
    cur_x = 14; // Middle of grid (32/2 - 2)
    cur_y = 0;
}

// Checks if the piece overlaps walls or static blocks
// Returns 1 if collision, 0 if clear
int check_collision(int try_x, int try_y, int shape) {
    int i, bx, by;
    for (i = 0; i < 8; i += 2) {
        bx = try_x + shapes[shape][i];
        by = try_y + shapes[shape][i+1];
        
        // Bounds checking: 4 steps away from the border
        if (bx < 4 || bx > 28 || by > 20) return 1;
        
        // Board collision. Shift Y by 5 to multiply by 32
        if (by >= 0) {
            if (board[(by << 5) + bx] != COLOR_BLUE) return 1;
        }
    }
    return 0;
}

// Locks the piece into the static board memory
void lock_piece(void) {
    int i, bx, by;
    for (i = 0; i < 8; i += 2) {
        bx = cur_x + shapes[cur_shape][i];
        by = cur_y + shapes[cur_shape][i+1];
        
        // Safe to write: check_collision ensures we stay within bounds
        if (by >= 0 && by < 24 && bx >= 0 && bx < 32) {
            board[(by << 5) + bx] = cur_color;
        }
    }
}

// ---------------------------------------------------------
// MAIN DEMO SETUP
// ---------------------------------------------------------

void setup(void) {
    // Escape hatch: Force GCC to separate these to save stack registers
    gPin(draw_block);
    gPin(draw_piece);
    gPin(check_collision);
    gPin(lock_piece);
    gPin(spawn_piece);

    // Keep variables at the top for strict C89
    int frame, action, rv, dx;
    byte last_tick;

    // Initialize PMODE1
    gPMode1Screen(Screen, 0);
    
    // Clear screen to Background Blue (Pattern 0xAA)
    memset(Screen, BG_BLUE_PATTERN, 3072);
    
    // Clear board memory to COLOR_BLUE (2)
    memset(board, COLOR_BLUE, 768);
    
    spawn_piece();
    
    // Safety check just in case the first piece somehow collides
    if (check_collision(cur_x, cur_y, cur_shape)) {
        return; 
    }
    draw_piece(cur_x, cur_y, cur_shape, cur_color);
    
    last_tick = gMono.ticks;
    
    // Play for 30 seconds (1800 frames at 60 FPS)
    for (frame = 0; frame < 1800; frame++) {
        
        // 60Hz Pacing Loop
        while (gMono.ticks == last_tick) {}
        last_tick = gMono.ticks;
        
        // AI acts every 4 frames (bitwise AND 3 == 0) to make it fall nicely
        action = (frame & 3) == 0; 
        
        if (action) {
            // Erase current piece
            draw_piece(cur_x, cur_y, cur_shape, COLOR_BLUE); 
            
            // AI horizontal drift using bitwise entropy + chosen bias
            rv = (gMono.ticks + gMono.decis) & 7;
            dx = 0;
            
            if (rv == 0) dx = -1;       // Random Left jitter
            else if (rv == 1) dx = 1;   // Random Right jitter
            else if (rv > 3) dx = cur_bias; // Apply the piece's designated bias 50% of the time
            
            if (dx != 0 && !check_collision(cur_x + dx, cur_y, cur_shape)) {
                cur_x += dx;
            }
            
            // Gravity
            if (!check_collision(cur_x, cur_y + 1, cur_shape)) {
                cur_y++;
                draw_piece(cur_x, cur_y, cur_shape, cur_color); // Redraw
            } else {
                // Ground / Stack collision
                draw_piece(cur_x, cur_y, cur_shape, cur_color); // Draw final position
                lock_piece();
                spawn_piece();
                
                // GAME OVER CHECK
                // If the new piece instantly collides, draw it so it's visible, then quit.
                if (check_collision(cur_x, cur_y, cur_shape)) {
                    draw_piece(cur_x, cur_y, cur_shape, cur_color);
                    return; 
                }
                
                draw_piece(cur_x, cur_y, cur_shape, cur_color); 
            }
        }
    }
}

void loop(void) {
    // Empty loop required by the NekotOS framework
}
