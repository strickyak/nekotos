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

// Global Game State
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

void update_projectiles(void) {
    int i, a;
    int ax, ay; // Local cache to save registers
    
    if (pm_active) {
        draw_rect(pm_x, pm_y, 2, 2, COLOR_BLUE); 
        pm_y -= 4; 
        
        if (pm_y < 0) {
            pm_active = 0; 
        } else {
            for (a = 0; a < NUM_ALIENS; a++) {
                if (alien_alive[a]) {
                    if (pm_x + 1 >= alien_x[a] && pm_x <= alien_x[a] + 3 &&
                        pm_y + 1 >= alien_y[a] && pm_y <= alien_y[a] + 3) {
                        
                        alien_alive[a] = 0;
                        pm_active = 0;
                        
                        // Register-safe draw call
                        ax = alien_x[a];
                        ay = alien_y[a];
                        draw_rect(ax, ay, 4, 4, COLOR_BLUE); 
                        break;
                    }
                }
            }
            if (pm_active) draw_rect(pm_x, pm_y, 2, 2, COLOR_YELLOW);
        }
    }
    
    for (i = 0; i < MAX_BOMBS; i++) {
        if (bomb_active[i]) {
            draw_rect(bomb_x[i], bomb_y[i], 2, 2, COLOR_BLUE);
            bomb_y[i] += 2; 
            
            if (bomb_y[i] > SCREEN_H) {
                bomb_active[i] = 0;
            } else {
                if (bomb_x[i] + 1 >= car_x && bomb_x[i] <= car_x + 3 &&
                    bomb_y[i] + 1 >= car_y && bomb_y[i] <= car_y + 3) {
                    game_over = 2; 
                } else {
                    draw_rect(bomb_x[i], bomb_y[i], 2, 2, COLOR_GREEN);
                }
            }
        }
    }
}

void update_car(void) {
    int i, danger_x, target_x;
    
    draw_rect(car_x, car_y, 4, 4, COLOR_BLUE);
    
    danger_x = -1;
    for (i = 0; i < MAX_BOMBS; i++) {
        if (bomb_active[i] && bomb_y[i] > 40) { 
            if (bomb_x[i] >= car_x - 6 && bomb_x[i] <= car_x + 6) {
                danger_x = bomb_x[i];
                break;
            }
        }
    }
    
    if (danger_x != -1) {
        if (car_x <= danger_x && car_x > 2) car_x -= 2;
        else if (car_x < 122) car_x += 2;
    } else {
        target_x = 64; 
        for (i = NUM_ALIENS - 1; i >= 0; i--) {
            if (alien_alive[i]) { 
                target_x = alien_x[i]; 
                break; 
            }
        }
        
        if (car_x < target_x) car_x += 2;
        else if (car_x > target_x) car_x -= 2;
        
        if (!pm_active && car_x >= target_x - 2 && car_x <= target_x + 2) {
            pm_active = 1;
            pm_x = car_x + 1;
            pm_y = car_y - 2;
        }
    }
    
    if (car_x < 2) car_x = 2;
    if (car_x > 122) car_x = 122;
    
    draw_rect(car_x, car_y, 4, 4, COLOR_YELLOW);
}

// ALIEN HELPER 1: Find next alive alien
// Returns 1 if all aliens are dead
int advance_alien_idx(void) {
    int a;
    int attempts = 0;
    for (a = 0; a < NUM_ALIENS; a++) {
        alien_idx++;
        
        if (alien_idx >= NUM_ALIENS) {
            alien_idx = 0;
            if (swarm_state == 0 && edge_hit) {
                swarm_state = 1; 
                edge_hit = 0;
            } else if (swarm_state == 1) {
                swarm_state = 0; 
                swarm_dir = -swarm_dir;
            }
        }
        
        if (alien_alive[alien_idx]) return 0; // Found one
        attempts++;
    }
    return 1; // Swarm eliminated
}

// ALIEN HELPER 2: Process movement logic
// Returns 1 if they reach the bottom
int move_current_alien(void) {
    if (swarm_state == 0) {
        alien_x[alien_idx] += (swarm_dir * 2);
        if (alien_x[alien_idx] < 2 || alien_x[alien_idx] > 122) {
            edge_hit = 1;
        }
    } else {
        alien_y[alien_idx] += 4;
        if (alien_y[alien_idx] >= car_y - 4) {
            return 1; // Loss condition met
        }
    }
    return 0;
}

// ALIEN HELPER 3: Bomb dropping logic
void try_drop_bomb(int ax, int ay) {
    int b;
    if ((gMono.ticks & 15) == 0) {
        for (b = 0; b < MAX_BOMBS; b++) {
            if (!bomb_active[b]) {
                bomb_active[b] = 1;
                bomb_x[b] = ax + 1;
                bomb_y[b] = ay + 4;
                break;
            }
        }
    }
}

// REFACTORED UPDATE ALIENS
void update_aliens(void) {
    int ax, ay;

    if (advance_alien_idx()) {
        game_over = 1; 
        return;
    }
    
    // FETCH variables strictly before calling the drawing subroutine
    ax = alien_x[alien_idx];
    ay = alien_y[alien_idx];
    draw_rect(ax, ay, 4, 4, COLOR_BLUE);
    
    if (move_current_alien()) {
        game_over = 2; 
        return;
    }
    
    // RE-FETCH updated variables
    ax = alien_x[alien_idx];
    ay = alien_y[alien_idx];
    draw_rect(ax, ay, 4, 4, COLOR_RED);
    
    // Passing the cached coordinates instead of doing the lookup twice
    try_drop_bomb(ax, ay);
}

// ---------------------------------------------------------
// MAIN DEMO SETUP
// ---------------------------------------------------------

void setup(void) {
    // Escape hatches
    gPin(draw_rect);
    gPin(update_projectiles);
    gPin(update_car);
    gPin(update_aliens);
    gPin(advance_alien_idx);
    gPin(move_current_alien);
    gPin(try_drop_bomb);

    int r, c, i;
    int ax, ay;
    int frame;
    byte last_tick;

    gPMode1Screen(Screen, 0);
    memset(Screen, BG_BLUE_PATTERN, 3072);
    
    i = 0;
    for (r = 0; r < 4; r++) {
        for (c = 0; c < 6; c++) {
            // Register-safe initialization
            ax = 10 + (c * 16);
            ay = 10 + (r * 12);
            alien_x[i] = ax;
            alien_y[i] = ay;
            alien_alive[i] = 1;
            
            draw_rect(ax, ay, 4, 4, COLOR_RED);
            i++;
        }
    }
    
    car_x = 64;
    car_y = 88;
    pm_active = 0;
    
    alien_idx = -1;
    swarm_dir = 1;
    swarm_state = 0;
    edge_hit = 0;
    game_over = 0;
    
    for (i = 0; i < MAX_BOMBS; i++) bomb_active[i] = 0;

    last_tick = gMono.ticks;
    
    for (frame = 0; frame < 3600; frame++) { 
        
        while (gMono.ticks == last_tick) {} 
        last_tick = gMono.ticks;
        
        update_projectiles();
        
        if ((frame & 1) == 0) {
            update_car();
        }
        
        update_aliens();
        
        if (game_over != 0) {
            draw_rect(car_x, car_y, 4, 4, COLOR_RED); 
            return;
        }
    }
}

void loop(void) {
    // Empty
}
