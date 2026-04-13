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
#define NUM_ALIENS 24
#define MAX_BOMBS 3

// Global Game State (gZEROED prevents overflowing the .bss section)
gZEROED byte alien_x[NUM_ALIENS];
gZEROED byte alien_y[NUM_ALIENS];
gZEROED byte alien_alive[NUM_ALIENS];

gZEROED byte bomb_x[MAX_BOMBS];
gZEROED byte bomb_y[MAX_BOMBS];
gZEROED byte bomb_active[MAX_BOMBS];

// Player state
int car_x;
int car_y;
int pm_x, pm_y, pm_active; // Player Missile

// Swarm State Machine
int alien_idx;
int swarm_dir;   // 1 (Right) or -1 (Left)
int swarm_state; // 0 (Horizontal) or 1 (Dropping Down)
int edge_hit;    // Flag tripped when an alien touches the border
int game_over;   // 0 (Playing), 1 (Win), 2 (Lose)

// ---------------------------------------------------------
// HELPER FUNCTIONS (Pinned to avoid inlining limits)
// ---------------------------------------------------------

// Universal drawing helper for 4x4 and 2x2 blocks
void draw_rect(int x, int y, int w, int h, byte color) {
    int i;
    for (i = 0; i < h; i++) {
        // Bounds checking to prevent drawing off-screen memory corruption
        if (y + i >= 0 && y + i < SCREEN_H && x >= 0 && x + w <= SCREEN_W) {
            PMode1DrawHorz(Screen, PMode1DrawSpot, x, y + i, color, w);
        }
    }
}

// 1. Update Projectiles (Player Missiles and Alien Bombs)
void update_projectiles(void) {
    int i, a;
    
    // Player Missile Logic (Moves UP)
    if (pm_active) {
        draw_rect(pm_x, pm_y, 2, 2, COLOR_BLUE); // Erase old
        pm_y -= 4; // Move up fast
        
        if (pm_y < 0) {
            pm_active = 0; // Missed, off screen
        } else {
            // Check collision with all alive aliens
            for (a = 0; a < NUM_ALIENS; a++) {
                if (alien_alive[a]) {
                    // Simple AABB (Axis-Aligned Bounding Box) collision
                    if (pm_x + 1 >= alien_x[a] && pm_x <= alien_x[a] + 3 &&
                        pm_y + 1 >= alien_y[a] && pm_y <= alien_y[a] + 3) {
                        
                        alien_alive[a] = 0;
                        pm_active = 0;
                        // Erase the destroyed alien
                        draw_rect(alien_x[a], alien_y[a], 4, 4, COLOR_BLUE); 
                        break;
                    }
                }
            }
            if (pm_active) draw_rect(pm_x, pm_y, 2, 2, COLOR_YELLOW); // Draw new
        }
    }
    
    // Alien Bombs Logic (Move DOWN)
    for (i = 0; i < MAX_BOMBS; i++) {
        if (bomb_active[i]) {
            draw_rect(bomb_x[i], bomb_y[i], 2, 2, COLOR_BLUE); // Erase
            bomb_y[i] += 2; // Move down
            
            if (bomb_y[i] > SCREEN_H) {
                bomb_active[i] = 0; // Off screen
            } else {
                // Check collision with Car
                if (bomb_x[i] + 1 >= car_x && bomb_x[i] <= car_x + 3 &&
                    bomb_y[i] + 1 >= car_y && bomb_y[i] <= car_y + 3) {
                    game_over = 2; // Car destroyed!
                } else {
                    draw_rect(bomb_x[i], bomb_y[i], 2, 2, COLOR_GREEN); // Draw
                }
            }
        }
    }
}

// 2. AI Car Logic (Evade and Shoot)
void update_car(void) {
    int i, danger_x, target_x;
    
    draw_rect(car_x, car_y, 4, 4, COLOR_BLUE); // Erase Car
    
    // Step A: Evade Incoming Bombs
    danger_x = -1;
    for (i = 0; i < MAX_BOMBS; i++) {
        if (bomb_active[i] && bomb_y[i] > 40) { // If bomb is getting close
            // Check if it's falling in our X vicinity
            if (bomb_x[i] >= car_x - 6 && bomb_x[i] <= car_x + 6) {
                danger_x = bomb_x[i];
                break;
            }
        }
    }
    
    if (danger_x != -1) {
        // Move away from danger
        if (car_x <= danger_x && car_x > 2) car_x -= 2;
        else if (car_x < 122) car_x += 2;
    } else {
        // Step B: Seek nearest alien to shoot
        target_x = 64; 
        for (i = NUM_ALIENS - 1; i >= 0; i--) { // Bottom-up scan
            if (alien_alive[i]) { 
                target_x = alien_x[i]; 
                break; 
            }
        }
        
        // Move towards target column
        if (car_x < target_x) car_x += 2;
        else if (car_x > target_x) car_x -= 2;
        
        // Step C: Fire Missile if aligned and reloaded
        if (!pm_active && car_x >= target_x - 2 && car_x <= target_x + 2) {
            pm_active = 1;
            pm_x = car_x + 1;
            pm_y = car_y - 2;
        }
    }
    
    // Clamp to screen
    if (car_x < 2) car_x = 2;
    if (car_x > 122) car_x = 122;
    
    draw_rect(car_x, car_y, 4, 4, COLOR_YELLOW); // Draw Car
}

// 3. Move EXACTLY ONE Alien per tick
void update_aliens(void) {
    int attempts = 0;
    int a;
    
    // Find the next ALIVE alien. (If many are dead, this loop skips them, 
    // effectively speeding up the game just like the arcade original!)
    for (a = 0; a < NUM_ALIENS; a++) {
        alien_idx++;
        
        // Handle swarm state transitions at the end of the array scan
        if (alien_idx >= NUM_ALIENS) {
            alien_idx = 0;
            if (swarm_state == 0 && edge_hit) {
                swarm_state = 1; // Drop down
                edge_hit = 0;
            } else if (swarm_state == 1) {
                swarm_state = 0; // Resume horizontal
                swarm_dir = -swarm_dir; // Reverse direction
            }
        }
        
        if (alien_alive[alien_idx]) break;
        attempts++;
    }
    
    if (attempts == NUM_ALIENS) {
        game_over = 1; // All aliens dead. You win!
        return;
    }
    
    // Erase current alien
    draw_rect(alien_x[alien_idx], alien_y[alien_idx], 4, 4, COLOR_BLUE);
    
    // Move current alien
    if (swarm_state == 0) {
        alien_x[alien_idx] += (swarm_dir * 2);
        // Did it hit the edge? Set the global flag.
        if (alien_x[alien_idx] < 2 || alien_x[alien_idx] > 122) {
            edge_hit = 1;
        }
    } else {
        alien_y[alien_idx] += 4;
        if (alien_y[alien_idx] >= car_y - 4) {
            game_over = 2; // Aliens reached the bottom! You lose.
            return;
        }
    }
    
    // Redraw current alien
    draw_rect(alien_x[alien_idx], alien_y[alien_idx], 4, 4, COLOR_RED);
    
    // Random chance to drop a bomb (using fast bitwise &)
    if ((gMono.ticks & 15) == 0) {
        int b;
        for (b = 0; b < MAX_BOMBS; b++) {
            if (!bomb_active[b]) {
                bomb_active[b] = 1;
                bomb_x[b] = alien_x[alien_idx] + 1;
                bomb_y[b] = alien_y[alien_idx] + 4;
                break;
            }
        }
    }
}

// ---------------------------------------------------------
// MAIN DEMO SETUP
// ---------------------------------------------------------

void setup(void) {
    // Compiler safety pins
    gPin(draw_rect);
    gPin(update_projectiles);
    gPin(update_car);
    gPin(update_aliens);

    int r, c, i;
    int frame;
    byte last_tick;

    // Initialize PMODE1
    gPMode1Screen(Screen, 0);
    memset(Screen, BG_BLUE_PATTERN, 3072);
    
    // 1. Initialize Aliens (4 rows, 6 columns)
    i = 0;
    for (r = 0; r < 4; r++) {
        for (c = 0; c < 6; c++) {
            alien_x[i] = 10 + (c * 16);
            alien_y[i] = 10 + (r * 12);
            alien_alive[i] = 1;
            draw_rect(alien_x[i], alien_y[i], 4, 4, COLOR_RED);
            i++;
        }
    }
    
    // Initialize Game State
    car_x = 64;
    car_y = 88;
    pm_active = 0;
    
    alien_idx = -1;
    swarm_dir = 1;
    swarm_state = 0;
    edge_hit = 0;
    game_over = 0;
    
    // Initialize Bombs
    for (i = 0; i < MAX_BOMBS; i++) bomb_active[i] = 0;

    last_tick = gMono.ticks;
    
    // Run loop 
    for (frame = 0; frame < 3600; frame++) { // Run up to 60 seconds
        
        while (gMono.ticks == last_tick) {} // 60Hz Pace
        last_tick = gMono.ticks;
        
        // Sequence of events
        update_projectiles();
        
        // AI acts every other frame to keep car speed reasonable
        if ((frame & 1) == 0) {
            update_car();
        }
        
        // Process exactly ONE alien per frame!
        update_aliens();
        
        // Check win/loss conditions
        if (game_over != 0) {
            // Draw a final red block over the car to signal the end
            draw_rect(car_x, car_y, 4, 4, COLOR_RED); 
            return;
        }
    }
}

void loop(void) {
    // Empty
}
