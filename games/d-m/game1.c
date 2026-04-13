// https://gemini.google.com/share/fd8486fca65e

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

// Grid elements
#define CELL_EMPTY  0
#define CELL_WALL   1
#define CELL_PELLET 2

// 32x24 flat array for the maze state
gZEROED byte maze[768];

// Map layout (C automatically concatenates adjacent string literals into ROM)
const char *map_data =
    "################################"
    "#..............##..............#"
    "#.####.#######.##.#######.####.#"
    "#.####.#######.##.#######.####.#"
    "#..............................#"
    "#.####.##.############.##.####.#"
    "#......##......##......##......#"
    "######.####### ## #######.######"
    "      .##              ##.      "
    "######.## ####    #### ##.######"
    ".......   #          #   ......."
    "######.## #          # ##.######"
    "      .## ############ ##.      "
    "######.##              ##.######"
    "#..............##..............#"
    "#.####.#######.##.#######.####.#"
    "#...##....................##...#"
    "###.##.##.############.##.##.###"
    "#......##......##......##......#"
    "#.############.##.############.#"
    "#..............................#"
    "################################"
    "################################"
    "################################";

// Direction vectors (0=Up, 1=Right, 2=Down, 3=Left)
const int dir_x[4] = {0, 1, 0, -1};
const int dir_y[4] = {-1, 0, 1, 0};

// Game State
int total_pellets;

// ---------------------------------------------------------
// HELPER FUNCTIONS (Pinned to avoid inlining limits)
// ---------------------------------------------------------

// A master drawing function that handles Walls, Pellets, Ghosts, and Pacman
void draw_cell(int x, int y, byte color, int size, int offset) {
    int sx = (x << 2) + offset;
    int sy = (y << 2) + offset;
    int i;
    for (i = 0; i < size; i++) {
        PMode1DrawHorz(Screen, PMode1DrawSpot, sx, sy + i, color, size);
    }
}

// Clears an entity and redraws a pellet if one was under it
void erase_entity(int x, int y) {
    int idx = (y << 5) + x; // y * 32 + x
    draw_cell(x, y, COLOR_BLUE, 4, 0); 
    if (maze[idx] == CELL_PELLET) {
        // Redraw pellet
        draw_cell(x, y, COLOR_GREEN, 2, 1);
    }
}

// Bitwise-safe random selection from an array
int get_random_dir(int* arr, int count) {
    int r = (gMono.ticks + gMono.decis);
    if (count == 0) return 0; // Fallback
    if (count == 1) return arr[0];
    if (count == 2) return arr[r & 1];
    if (count == 3) {
        r = r & 3;
        if (r == 3) r = 0; // Clamp to 0-2 safely
        return arr[r];
    }
    // For 4 valid dirs (rare, open space)
    return arr[r & 3]; 
}

// AI logic to pick the next cell at intersections
int pick_dir(int x, int y, int cur_dir, int is_pacman) {
    int d, nx, ny, idx;
    int valid_dirs[4];
    int num_valid = 0;
    int pellet_dirs[4];
    int num_pellet = 0;

    for (d = 0; d < 4; d++) {
        // Prevent instant reversing unless it's a dead end
        if (d == ((cur_dir + 2) & 3)) continue;

        nx = x + dir_x[d];
        ny = y + dir_y[d];

        // Tunnel wrapping
        if (nx < 0) nx = 31;
        if (nx > 31) nx = 0;

        idx = (ny << 5) + nx;
        
        // Safety bounds for vertical
        if (ny >= 0 && ny < 24) {
            if (maze[idx] != CELL_WALL) {
                valid_dirs[num_valid++] = d;
                if (is_pacman && maze[idx] == CELL_PELLET) {
                    pellet_dirs[num_pellet++] = d;
                }
            }
        }
    }

    // Pac-Man strongly prefers routes with pellets
    if (is_pacman && num_pellet > 0) {
        return get_random_dir(pellet_dirs, num_pellet);
    }

    // Otherwise pick a random open corridor
    if (num_valid > 0) {
        return get_random_dir(valid_dirs, num_valid);
    }

    // Dead end: force reverse
    return (cur_dir + 2) & 3;
}

// ---------------------------------------------------------
// MAIN DEMO SETUP
// ---------------------------------------------------------

void setup(void) {
    // Escape hatch for the compiler
    gPin(draw_cell);
    gPin(erase_entity);
    gPin(get_random_dir);
    gPin(pick_dir);

    // Strict C89 declarations
    int i, x, y, idx;
    int px, py, pdir;
    int gx[4], gy[4], gdir[4];
    int frame;
    byte last_tick;

    // Initialize PMODE1
    gPMode1Screen(Screen, 0);
    memset(Screen, BG_BLUE_PATTERN, 3072);
    
    total_pellets = 0;

    // 1. Build the Maze and Render Static Elements
    for (i = 0; i < 768; i++) {
        x = i & 31;         // i % 32
        y = i >> 5;         // i / 32
        
        if (map_data[i] == '#') {
            maze[i] = CELL_WALL;
            draw_cell(x, y, COLOR_RED, 4, 0);
        } else if (map_data[i] == '.') {
            maze[i] = CELL_PELLET;
            draw_cell(x, y, COLOR_GREEN, 2, 1);
            total_pellets++;
        } else {
            maze[i] = CELL_EMPTY;
        }
    }

    // 2. Initialize Entities
    px = 15; py = 18; pdir = 1; // Pacman starts near bottom, moving right
    
    // Ghosts start in the central box
    gx[0] = 14; gy[0] = 10; gdir[0] = 0;
    gx[1] = 15; gy[1] = 10; gdir[1] = 0;
    gx[2] = 16; gy[2] = 10; gdir[2] = 1;
    gx[3] = 17; gy[3] = 10; gdir[3] = 3;

    last_tick = gMono.ticks;
    
    // Play for up to 60 seconds (3600 frames)
    for (frame = 0; frame < 3600; frame++) {
        
        // 60Hz Pacing
        while (gMono.ticks == last_tick) {}
        last_tick = gMono.ticks;
        
        // Game Logic updates every 8 ticks (7.5 FPS movement)
        if ((frame & 7) == 0) {
            
            // A. Erase old positions
            erase_entity(px, py);
            for (i = 0; i < 4; i++) erase_entity(gx[i], gy[i]);

            // B. Update Pac-Man
            pdir = pick_dir(px, py, pdir, 1);
            px += dir_x[pdir];
            py += dir_y[pdir];
            
            // Tunnel wrap
            if (px < 0) px = 31;
            if (px > 31) px = 0;

            // Eat Pellet Check
            idx = (py << 5) + px;
            if (maze[idx] == CELL_PELLET) {
                maze[idx] = CELL_EMPTY;
                total_pellets--;
                if (total_pellets == 0) {
                    // YOU WIN! Fill Pacman with Red to celebrate and exit
                    draw_cell(px, py, COLOR_RED, 4, 0);
                    return;
                }
            }

            // C. Update Ghosts
            for (i = 0; i < 4; i++) {
                gdir[i] = pick_dir(gx[i], gy[i], gdir[i], 0);
                gx[i] += dir_x[gdir[i]];
                gy[i] += dir_y[gdir[i]];
                
                // Tunnel wrap
                if (gx[i] < 0) gx[i] = 31;
                if (gx[i] > 31) gx[i] = 0;

                // Ghost-on-Pacman Collision Detection
                if (gx[i] == px && gy[i] == py) {
                    // GAME OVER! Draw Pacman as a Red blood spot and exit
                    draw_cell(px, py, COLOR_RED, 4, 0); 
                    return;
                }
            }

            // D. Draw New Positions
            for (i = 0; i < 4; i++) {
                // Ghosts are Green full 4x4 blocks
                draw_cell(gx[i], gy[i], COLOR_GREEN, 4, 0); 
            }
            // Pacman is Yellow full 4x4 block
            draw_cell(px, py, COLOR_YELLOW, 4, 0); 
        }
    }
}

void loop(void) {
    // Empty
}
