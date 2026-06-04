#include <Simple2D.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>

#define WINDOW_WIDTH 1000
#define WINDOW_HEIGHT 700
#define MAX_BULLETS 100
#define BULLET_SPEED 5.0f
#define BULLET_OFFSET 40
#define GUN_LENGTH 100
#define MAX_TOTAL_ZOMBIES 50
#define INITIAL_ZOMBIE_COUNT 2
#define ZOMBIE_SPEED 1.5f
#define ZOMBIE_SIZE 64.0f
#define BULLET_SIZE 8.0f
#define RESPAWN_DELAY 120
#define SPEED_INCREMENT 0.5f
#define FLASH_DURATION 5
#define ZOMBIE_INCREMENT 3
#define FIRE_COOLDOWN 20
#define RAPID_FIRE_COOLDOWN 5
#define ABILITY_DURATION 600
#define ABILITY_COOLDOWN_MIN 600
#define ABILITY_COOLDOWN_MAX 1800

typedef enum { NONE, RAPID_FIRE} AbilityType;

typedef struct {
    float x;
    float y;
    float size;
    int direction;
    bool alive;
    S2D_Image *sprites[4];
} Player;

typedef struct {
    float x, y;
    int direction;
    bool active;
} Bullet;

typedef struct {
    float x, y;
    int direction;
    bool alive;
    int respawn_timer;
    S2D_Image *sprites[4];
} Zombie;

typedef struct {
    AbilityType type;
    int timer;
    int cooldown;
    bool active;
} AbilityState;

typedef struct {
    float x, y;
    int direction;
    int frames_remaining;
} MuzzleFlash;

S2D_Window *window;
S2D_Text *game_over_text;
S2D_Text *score_text;
S2D_Text *ability_text;

S2D_Sound *sound_shoot;
S2D_Sound *sound_zombie_die;
S2D_Sound *sound_game_over;

Player player;
Bullet bullets[MAX_BULLETS];
Zombie zombies[MAX_TOTAL_ZOMBIES];
MuzzleFlash gun_flash = {0};
S2D_Image *background;

int score = 0, kills = 0;
int current_zombie_count = INITIAL_ZOMBIE_COUNT;
float current_zombie_speed = ZOMBIE_SPEED;
int last_kill_threshold = 0;
int fire_cooldown_timer = 0;

AbilityState ability = { NONE, 0, 0, false };

float spawn_x[4] = { WINDOW_WIDTH / 2.0f + 20.0f, WINDOW_WIDTH / 2.0f - 20.0f, 0.0f, WINDOW_WIDTH };
float spawn_y[4] = { 0.0f, WINDOW_HEIGHT, WINDOW_HEIGHT / 2.0f - 20.0f, WINDOW_HEIGHT / 2.0f + 20.0f };

void spawn_zombie(Zombie *z) {
    int loc = rand() % 4;
    z->x = spawn_x[loc];
    z->y = spawn_y[loc];
    z->direction = 2;
    z->alive = true;
    z->respawn_timer = 0;
    z->sprites[0] = S2D_CreateImage("zombie_up.png");
    z->sprites[1] = S2D_CreateImage("zombie_right.png");
    z->sprites[2] = S2D_CreateImage("zombie_down.png");
    z->sprites[3] = S2D_CreateImage("zombie_left.png");
}

void fire_bullet() {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].active) {
            S2D_PlaySound(sound_shoot);
            gun_flash.frames_remaining = FLASH_DURATION;
            gun_flash.direction = player.direction;

            if(player.direction == 2)//down
            {
                bullets[i].x = player.x - BULLET_OFFSET;
                bullets[i].y = player.y + GUN_LENGTH;
            }
            else if(player.direction == 0)//up
            {
                bullets[i].x = player.x + BULLET_OFFSET;
                bullets[i].y = player.y - GUN_LENGTH;
            }
            else if(player.direction == 3)//left
            {
                bullets[i].x = player.x - GUN_LENGTH;
                bullets[i].y = player.y - BULLET_OFFSET;
            }
            else//right
            {
                bullets[i].x = player.x + GUN_LENGTH;
                bullets[i].y = player.y + BULLET_OFFSET;
            }
            bullets[i].direction = player.direction;
            bullets[i].active = true;
            fire_cooldown_timer = (ability.active && ability.type == RAPID_FIRE) ? RAPID_FIRE_COOLDOWN : FIRE_COOLDOWN;
            gun_flash.x = bullets[i].x;
            gun_flash.y = bullets[i].y;
            break;
        }
    }
}

void update_bullets() {
    if (fire_cooldown_timer > 0) fire_cooldown_timer--;

    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].active) {
            switch (bullets[i].direction) {
                case 0: bullets[i].y -= BULLET_SPEED; break;
                case 1: bullets[i].x += BULLET_SPEED; break;
                case 2: bullets[i].y += BULLET_SPEED; break;
                case 3: bullets[i].x -= BULLET_SPEED; break;
            }
            if (bullets[i].x < 0 || bullets[i].x > WINDOW_WIDTH || bullets[i].y < 0 || bullets[i].y > WINDOW_HEIGHT) {
                bullets[i].active = false;
            }
        }
    }
}

bool bullet_hits_zombie(Bullet *b, Zombie *z) {
    return !(b->x + BULLET_SIZE/2 < z->x - ZOMBIE_SIZE/2 ||
             b->x - BULLET_SIZE/2 > z->x + ZOMBIE_SIZE/2 ||
             b->y + BULLET_SIZE/2 < z->y - ZOMBIE_SIZE/2 ||
             b->y - BULLET_SIZE/2 > z->y + ZOMBIE_SIZE/2);
}

void check_bullet_zombie_collision() {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].active) {
            for (int j = 0; j < current_zombie_count; j++) {
                if (zombies[j].alive && bullet_hits_zombie(&bullets[i], &zombies[j])) {
                    zombies[j].alive = false;
                    zombies[j].respawn_timer = RESPAWN_DELAY;
                    bullets[i].active = false;
                    score += 10;
                    kills += 1;
                    S2D_PlaySound(sound_zombie_die);
                }
            }
        }
    }
}

bool zombie_hits_player(Zombie *z) {
    return !(z->x + ZOMBIE_SIZE/2 < player.x - player.size/2 ||
             z->x - ZOMBIE_SIZE/2 > player.x + player.size/2 ||
             z->y + ZOMBIE_SIZE/2 < player.y - player.size/2 ||
             z->y - ZOMBIE_SIZE/2 > player.y + player.size/2);
}

void check_zombie_player_collision() {
    if (!player.alive) return;
    for (int i = 0; i < current_zombie_count; i++) {
        if (zombies[i].alive && zombie_hits_player(&zombies[i])) {
            player.alive = false;
            S2D_PlaySound(sound_game_over);
            break;
        }
    }
}

void draw_background() {
    if (background) {
        background->x = 0; background->y = 0;
        background->width = WINDOW_WIDTH; background->height = WINDOW_HEIGHT;
        S2D_DrawImage(background);
    }
}
void draw_flash() {
    if (gun_flash.frames_remaining > 0) {
        float x = gun_flash.x;
        float y = gun_flash.y;
        float r = 1.0, g = 0.8, b = 0.2;

        S2D_DrawQuad(
            x - 8, y - 8, r, g, b, 1.0,
            x + 8, y - 8, r, g, b, 1.0,
            x + 8, y + 8, r, g, b, 1.0,
            x - 8, y + 8, r, g, b, 1.0
        );
        S2D_DrawQuad(
            x - 18, y - 3, r, g, b, 0.6,
            x + 18, y - 3, r, g, b, 0.6,
            x + 18, y + 3, r, g, b, 0.6,
            x - 18, y + 3, r, g, b, 0.6
        );
        S2D_DrawQuad(
            x - 3, y - 18, r, g, b, 0.6,
            x + 3, y - 18, r, g, b, 0.6,
            x + 3, y + 18, r, g, b, 0.6,
            x - 3, y + 18, r, g, b, 0.6
        );
        S2D_DrawQuad(
            x - 14, y - 14, r, g, b, 0.3,
            x + 14, y - 14, r, g, b, 0.3,
            x + 14, y - 10, r, g, b, 0.3,
            x - 14, y - 10, r, g, b, 0.3
        );
        S2D_DrawQuad(
            x - 14, y + 10, r, g, b, 0.3,
            x + 14, y + 10, r, g, b, 0.3,
            x + 14, y + 14, r, g, b, 0.3,
            x - 14, y + 14, r, g, b, 0.3
        );
    }
}

void draw_bullets() {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].active) {
            S2D_DrawQuad(
                bullets[i].x - 4, bullets[i].y - 4, 0.2, 0.2, 0.2, 1.0,
                bullets[i].x + 4, bullets[i].y - 4, 0.2, 0.2, 0.2, 1.0,
                bullets[i].x + 4, bullets[i].y + 4, 0.1, 0.1, 0.1, 1.0,
                bullets[i].x - 4, bullets[i].y + 4, 0.1, 0.1, 0.1, 1.0
            );
        }
    }
}

void draw_player() {
    if (!player.alive) return;
    S2D_Image *sprite = player.sprites[player.direction];
    sprite->x = player.x - sprite->width / 2;
    sprite->y = player.y - sprite->height / 2;
    S2D_DrawImage(sprite);
}

void update_zombies() {
    for (int i = 0; i < current_zombie_count; i++) {
        if (!zombies[i].alive) {
            if (--zombies[i].respawn_timer <= 0) spawn_zombie(&zombies[i]);
            continue;
        }
        float dx = player.x - zombies[i].x;
        float dy = player.y - zombies[i].y;
        float dist = sqrtf(dx * dx + dy * dy);
        if (dist > 0.5f) {
            float vx = dx / dist * current_zombie_speed;
            float vy = dy / dist * current_zombie_speed;
            zombies[i].x += vx;
            zombies[i].y += vy;
            zombies[i].direction = fabsf(dx) > fabsf(dy) ? (dx > 0 ? 1 : 3) : (dy > 0 ? 2 : 0);
        }
    }
}

void draw_zombies() {
    for (int i = 0; i < current_zombie_count; i++) {
        if (zombies[i].alive) {
            S2D_Image *sprite = zombies[i].sprites[zombies[i].direction];
            sprite->x = zombies[i].x - sprite->width / 2;
            sprite->y = zombies[i].y - sprite->height / 2;
            S2D_DrawImage(sprite);
        }
    }
}

void draw_score() {
    char buffer[128];
    snprintf(buffer, sizeof(buffer), "Score: %d  Kills: %d", score, kills);
    S2D_SetText(score_text, buffer);
    score_text->x = 20;
    score_text->y = 20;
    S2D_DrawText(score_text);
}

void draw_ability_status() {
    if (!ability.active) return;

    const char *name = "Rapid Fire";
    char buffer[64];
    snprintf(buffer, sizeof(buffer), "Ability: %s (%.1fs)", name, ability.timer / 60.0f);
    S2D_SetText(ability_text, buffer);
    ability_text->x = 20;
    ability_text->y = 50;
    S2D_DrawText(ability_text);
}

void increase_difficulty() {
    if (kills >= last_kill_threshold + 25 && current_zombie_count < MAX_TOTAL_ZOMBIES) {
        last_kill_threshold += 25;
        current_zombie_speed += SPEED_INCREMENT;
        int new_count = current_zombie_count + ZOMBIE_INCREMENT;
        if (new_count > MAX_TOTAL_ZOMBIES) new_count = MAX_TOTAL_ZOMBIES;
        for (int i = current_zombie_count; i < new_count; i++) spawn_zombie(&zombies[i]);
        current_zombie_count = new_count;
    }
}

void update_ability() {
    if (ability.active) {
        if (--ability.timer <= 0) {
            ability.active = false;
            ability.type = NONE;
            ability.cooldown = ABILITY_COOLDOWN_MIN + rand() % (ABILITY_COOLDOWN_MAX - ABILITY_COOLDOWN_MIN);
        }
    } else {
        if (--ability.cooldown <= 0) {
            ability.active = true;
            ability.timer = ABILITY_DURATION;
            ability.type = RAPID_FIRE;
        }
    }
}

void update() {
    if (!player.alive) return;
    update_bullets();
    update_zombies();
    check_bullet_zombie_collision();
    check_zombie_player_collision();
    increase_difficulty();
    update_ability();
    if (gun_flash.frames_remaining > 0) gun_flash.frames_remaining--;
}

void render() {
    draw_background();
    draw_player();
    draw_bullets();
    draw_zombies();
    draw_score();
    draw_flash();
    draw_ability_status();
    if (!player.alive) S2D_DrawText(game_over_text);
}

void on_key(S2D_Event e) {
    if (e.type != S2D_KEY_DOWN || !player.alive) return;
    if (strcmp(e.key, "Escape") == 0) S2D_Close(window);
    else if (strcmp(e.key, "Up") == 0) player.direction = 0;
    else if (strcmp(e.key, "Right") == 0) player.direction = 1;
    else if (strcmp(e.key, "Down") == 0) player.direction = 2;
    else if (strcmp(e.key, "Left") == 0) player.direction = 3;
    else if (strcmp(e.key, "Space") == 0) fire_bullet();
}

int main() {
    srand((unsigned int)time(NULL));
    player.alive = true;

    window = S2D_CreateWindow("Zombie Chasing You", WINDOW_WIDTH, WINDOW_HEIGHT, update, render, 0);
    window->on_key = on_key;

    player.x = WINDOW_WIDTH / 2.0f;
    player.y = WINDOW_HEIGHT / 2.0f;
    player.size = 64.0f;
    player.direction = 0;
    player.sprites[0] = S2D_CreateImage("player_up.png");
    player.sprites[1] = S2D_CreateImage("player_right.png");
    player.sprites[2] = S2D_CreateImage("player_down.png");
    player.sprites[3] = S2D_CreateImage("player_left.png");

    background = S2D_CreateImage("background.png");

    for (int i = 0; i < MAX_BULLETS; i++) bullets[i].active = false;
    for (int i = 0; i < current_zombie_count; i++) spawn_zombie(&zombies[i]);

    game_over_text = S2D_CreateText("gamefont.ttf", "Game Over", 64);
    game_over_text->x = WINDOW_WIDTH / 2.0f - 160;
    game_over_text->y = WINDOW_HEIGHT / 2.0f - 32;
    game_over_text->color.r = 1.0; game_over_text->color.g = 0.0; game_over_text->color.b = 0.0; game_over_text->color.a = 1.0;

    score_text = S2D_CreateText("arial.ttf", "", 24);
    score_text->color.r = score_text->color.g = score_text->color.b = score_text->color.a = 1.0;

    ability_text = S2D_CreateText("arial.ttf", "", 20);
    ability_text->color.r = ability_text->color.g = ability_text->color.b =ability_text->color.a = 1.0;

    window->background.r = 0.0; window->background.g = 0.0; window->background.b = 0.0; window->background.a = 1.0;
    
    sound_shoot = S2D_CreateSound("shoot.wav");
    sound_zombie_die = S2D_CreateSound("zombiedeath.wav");
    sound_game_over = S2D_CreateSound("gameover.wav");

    S2D_Show(window);

    for (int i = 0; i < 4; i++) S2D_FreeImage(player.sprites[i]);
    for (int i = 0; i < MAX_TOTAL_ZOMBIES; i++) for (int j = 0; j < 4; j++) S2D_FreeImage(zombies[i].sprites[j]);
    S2D_FreeImage(background);
    S2D_FreeText(game_over_text);
    S2D_FreeText(score_text);
    S2D_FreeText(ability_text);
    S2D_FreeSound(sound_shoot);
    S2D_FreeSound(sound_zombie_die);
    S2D_FreeSound(sound_game_over);
    return 0;
}
