#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <psprtc.h>
#include <pspdebug.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

PSP_MODULE_INFO("MrRonald", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define BUF_WIDTH   (512)
#define SCR_WIDTH   (480)
#define SCR_HEIGHT  (272)
#define FRAME_SIZE  (BUF_WIDTH * SCR_HEIGHT * 4)

#define PI 3.14159265f

static unsigned int __attribute__((aligned(16))) list[262144];
static int running = 1;

// Exit callback
int exit_callback(int arg1, int arg2, void *common) {
    running = 0;
    return 0;
}

int callback_thread(SceSize args, void *argp) {
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

void setup_callbacks(void) {
    int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);
    if (thid >= 0) sceKernelStartThread(thid, 0, 0);
}

// Vertex format with normals for lighting
struct VertexN {
    unsigned int color;
    float nx, ny, nz;
    float x, y, z;
};

// Unit cube centered at (0,0,0) with normals
static struct VertexN __attribute__((aligned(16))) unit_cube[36] = {
    // Front (+Z)
    {0xffffffff,  0, 0, 1, -0.5f,-0.5f, 0.5f}, {0xffffffff,  0, 0, 1,  0.5f,-0.5f, 0.5f}, {0xffffffff,  0, 0, 1,  0.5f, 0.5f, 0.5f},
    {0xffffffff,  0, 0, 1, -0.5f,-0.5f, 0.5f}, {0xffffffff,  0, 0, 1,  0.5f, 0.5f, 0.5f}, {0xffffffff,  0, 0, 1, -0.5f, 0.5f, 0.5f},
    // Back (-Z)
    {0xffffffff,  0, 0,-1, -0.5f,-0.5f,-0.5f}, {0xffffffff,  0, 0,-1, -0.5f, 0.5f,-0.5f}, {0xffffffff,  0, 0,-1,  0.5f, 0.5f,-0.5f},
    {0xffffffff,  0, 0,-1, -0.5f,-0.5f,-0.5f}, {0xffffffff,  0, 0,-1,  0.5f, 0.5f,-0.5f}, {0xffffffff,  0, 0,-1,  0.5f,-0.5f,-0.5f},
    // Top (+Y)
    {0xffffffff,  0, 1, 0, -0.5f, 0.5f,-0.5f}, {0xffffffff,  0, 1, 0, -0.5f, 0.5f, 0.5f}, {0xffffffff,  0, 1, 0,  0.5f, 0.5f, 0.5f},
    {0xffffffff,  0, 1, 0, -0.5f, 0.5f,-0.5f}, {0xffffffff,  0, 1, 0,  0.5f, 0.5f, 0.5f}, {0xffffffff,  0, 1, 0,  0.5f, 0.5f,-0.5f},
    // Bottom (-Y)
    {0xffffffff,  0,-1, 0, -0.5f,-0.5f,-0.5f}, {0xffffffff,  0,-1, 0,  0.5f,-0.5f,-0.5f}, {0xffffffff,  0,-1, 0,  0.5f,-0.5f, 0.5f},
    {0xffffffff,  0,-1, 0, -0.5f,-0.5f,-0.5f}, {0xffffffff,  0,-1, 0,  0.5f,-0.5f, 0.5f}, {0xffffffff,  0,-1, 0, -0.5f,-0.5f, 0.5f},
    // Right (+X)
    {0xffffffff,  1, 0, 0,  0.5f,-0.5f,-0.5f}, {0xffffffff,  1, 0, 0,  0.5f, 0.5f,-0.5f}, {0xffffffff,  1, 0, 0,  0.5f, 0.5f, 0.5f},
    {0xffffffff,  1, 0, 0,  0.5f,-0.5f,-0.5f}, {0xffffffff,  1, 0, 0,  0.5f, 0.5f, 0.5f}, {0xffffffff,  1, 0, 0,  0.5f,-0.5f, 0.5f},
    // Left (-X)
    {0xffffffff, -1, 0, 0, -0.5f,-0.5f,-0.5f}, {0xffffffff, -1, 0, 0, -0.5f,-0.5f, 0.5f}, {0xffffffff, -1, 0, 0, -0.5f, 0.5f, 0.5f},
    {0xffffffff, -1, 0, 0, -0.5f,-0.5f,-0.5f}, {0xffffffff, -1, 0, 0, -0.5f, 0.5f, 0.5f}, {0xffffffff, -1, 0, 0, -0.5f, 0.5f,-0.5f},
};

void draw_box(float x, float y, float z, float sx, float sy, float sz, unsigned int abgr) {
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 pos = { x, y, z };
    ScePspFVector3 scl = { sx, sy, sz };
    sceGumTranslate(&pos);
    sceGumScale(&scl);

    sceGuColor(abgr);
    sceGumDrawArray(
        GU_TRIANGLES,
        GU_COLOR_8888 | GU_NORMAL_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
        36, 0, unit_cube
    );
}

// Game definitions
typedef enum {
    TARGET_NONE = 0,
    TARGET_RADIO_BTN,
    TARGET_RED_BTN,
    TARGET_BLUE_BTN,
    TARGET_PC
} LookTarget;

typedef enum {
    COUNTRY_NONE = -1,
    COUNTRY_IRAQ = 0,
    COUNTRY_IRAN = 1,
    COUNTRY_CHINA = 2,
    COUNTRY_RUSSIA = 3
} Country;

static const char *country_names[4] = { "Iraq", "Iran", "China", "Russia" };

typedef enum {
    EVENT_NONE = 0,
    EVENT_ELON_MONEY,
    EVENT_BILL_CHINA,
    EVENT_PADINGTON_TEA,
    EVENT_AARON_SUGGEST,
    EVENT_AARON_ANGRY_CALL
} ActiveEvent;

// Simple game state
typedef struct {
    float yaw;   // Left/right look (radians)
    float pitch; // Up/down look (radians)

    int selected_country;
    int money;
    int income_per_min;
    int bomb_cost;
    int free_bombs;
    int upgraded_gear; // 1 after Bill rewards you

    int elon_anger;
    int bill_happy;
    int aaron_happy;
    int aaron_angry;

    float game_time;
    float income_timer;
    float bomb_lock_timer;    // Elon blocks bombs for 60s
    float tea_chat_timer;     // Padington 30s lockout
    float event_cooldown;
    float aaron_call_timer;   // Every 30s if angry
    float status_msg_timer;

    int game_over;
    int elmo_deported;
    int bombs_sent;
    ActiveEvent active_event;
    char status_msg[96];
    char event_msg[128];
} GameState;

// Check if camera center ray points roughly at a 3D point
int is_looking_at(float yaw, float pitch, float tx, float ty, float tz, float min_dot) {
    // Camera is at (0, 1.35, 1.2)
    float cx = 0.0f, cy = 1.35f, cz = 1.2f;
    float dx = tx - cx;
    float dy = ty - cy;
    float dz = tz - cz;
    float len = sqrtf(dx*dx + dy*dy + dz*dz);
    if (len < 0.001f) return 0;
    dx /= len; dy /= len; dz /= len;

    // Forward direction from yaw & pitch (looking down -Z when yaw=0, pitch=0)
    float fx = sinf(yaw) * cosf(pitch);
    float fy = sinf(pitch);
    float fz = -cosf(yaw) * cosf(pitch);

    float dot = dx*fx + dy*fy + dz*fz;
    return dot >= min_dot;
}

void set_status(GameState *g, const char *msg, float duration) {
    strncpy(g->status_msg, msg, sizeof(g->status_msg) - 1);
    g->status_msg[sizeof(g->status_msg) - 1] = '\0';
    g->status_msg_timer = duration;
}

void trigger_event(GameState *g, ActiveEvent ev) {
    g->active_event = ev;
    switch (ev) {
        case EVENT_ELON_MONEY:
            strcpy(g->event_msg, "[TEXT - Elon] Bro I need $500! (X=Give, bombs locked 60s | O=Ignore)");
            break;
        case EVENT_BILL_CHINA:
            strcpy(g->event_msg, "[TEXT - Bill] Send bombs to China! (X=OK | O=No, -20% income/min)");
            break;
        case EVENT_PADINGTON_TEA:
            strcpy(g->event_msg, "[TEXT - Padington] Fancy some tea? (X=Accept 30s chat | O=Skip)");
            break;
        case EVENT_AARON_SUGGEST:
            strcpy(g->event_msg, "[TEXT - Aaron] Psst! Target Iran on the radio! NOT Iraq. (O=OK)");
            break;
        case EVENT_AARON_ANGRY_CALL:
            strcpy(g->event_msg, "[CALL - Aaron] YOU BOMBED IRAQ INSTEAD OF IRAN!! (O=Hang up)");
            break;
        default:
            g->event_msg[0] = '\0';
            break;
    }
}

void init_game(GameState *g) {
    memset(g, 0, sizeof(GameState));
    g->yaw = 0.0f;
    g->pitch = -0.22f;
    g->selected_country = COUNTRY_NONE;
    g->money = 600;
    g->income_per_min = 300;
    g->bomb_cost = 150;
    g->event_cooldown = 8.0f;
    g->aaron_call_timer = 30.0f;
    set_status(g, "Welcome, Mr. Ronald! President of USB.", 4.0f);
}

int main(void) {
    setup_callbacks();
    pspDebugScreenInit();

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    // Init GU
    sceGuInit();
    sceGuStart(GU_DIRECT, list);

    sceGuDrawBuffer(GU_PSM_8888, (void*)0, BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, (void*)FRAME_SIZE, BUF_WIDTH);
    sceGuDepthBuffer((void*)(FRAME_SIZE * 2), BUF_WIDTH);

    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuFrontFace(GU_CW);
    sceGuShadeModel(GU_SMOOTH);
    sceGuEnable(GU_CULL_FACE);
    sceGuEnable(GU_CLIP_PLANES);

    // Enable hardware lighting for the office
    sceGuEnable(GU_LIGHTING);
    sceGuEnable(GU_LIGHT0);
    ScePspFVector3 light_pos = { 0.0f, 3.0f, 0.5f };
    sceGuLight(0, GU_POINTLIGHT, GU_DIFFUSE_AND_SPECULAR, &light_pos);
    sceGuLightColor(0, GU_DIFFUSE, 0xfff5efe6);
    sceGuLightColor(0, GU_SPECULAR, 0xffffffff);
    sceGuAmbient(0xff444855);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    GameState g;
    init_game(&g);

    SceCtrlData pad;
    unsigned int prev_buttons = 0;
    int buf_idx = 0;
    const float dt = 1.0f / 60.0f;

    while (running) {
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int pressed = pad.Buttons & ~prev_buttons;
        prev_buttons = pad.Buttons;

        // Analog stick look-around (deadzone around 128)
        float ax = (pad.Lx - 128) / 128.0f;
        float ay = (pad.Ly - 128) / 128.0f;
        if (fabsf(ax) < 0.15f) ax = 0.0f;
        if (fabsf(ay) < 0.15f) ay = 0.0f;

        if (!g.game_over) {
            g.yaw   += ax * 2.1f * dt;
            g.pitch -= ay * 1.6f * dt;
            if (g.yaw < -1.1f) g.yaw = -1.1f;
            if (g.yaw >  1.1f) g.yaw =  1.1f;
            if (g.pitch < -0.85f) g.pitch = -0.85f;
            if (g.pitch >  0.55f) g.pitch =  0.55f;

            g.game_time += dt;
            g.income_timer += dt;
            if (g.income_timer >= 60.0f) {
                g.income_timer -= 60.0f;
                g.money += g.income_per_min;
                set_status(&g, "Income received!", 2.5f);
            }

            if (g.bomb_lock_timer > 0.0f) g.bomb_lock_timer -= dt;
            if (g.tea_chat_timer  > 0.0f) g.tea_chat_timer  -= dt;
            if (g.status_msg_timer > 0.0f) g.status_msg_timer -= dt;

            // Angry Aaron calls every 30 seconds
            if (g.aaron_angry && g.active_event == EVENT_NONE && g.tea_chat_timer <= 0.0f) {
                g.aaron_call_timer -= dt;
                if (g.aaron_call_timer <= 0.0f) {
                    g.aaron_call_timer = 30.0f;
                    trigger_event(&g, EVENT_AARON_ANGRY_CALL);
                }
            }

            // Story/progress events
            if (g.active_event == EVENT_NONE && g.tea_chat_timer <= 0.0f) {
                g.event_cooldown -= dt;
                if (g.event_cooldown <= 0.0f) {
                    g.event_cooldown = 22.0f;
                    int r = rand() % 4;
                    if (r == 0) trigger_event(&g, EVENT_ELON_MONEY);
                    else if (r == 1) trigger_event(&g, EVENT_BILL_CHINA);
                    else if (r == 2) trigger_event(&g, EVENT_AARON_SUGGEST);
                    else trigger_event(&g, EVENT_PADINGTON_TEA);
                }
            }
        } else {
            if (pressed & PSP_CTRL_START) {
                init_game(&g);
            }
        }

        // Desk object positions in 3D space
        // Desk top surface is at y = 0.72, centered around z = -0.35
        const float red_x   = -0.95f, red_y   = 0.79f, red_z   = -0.25f;
        const float radio_x = -0.50f, radio_y = 0.82f, radio_z = -0.45f;
        const float blue_x  =  0.00f, blue_y  = 0.78f, blue_z  = -0.15f;
        const float pc_x    =  0.60f, pc_y    = 1.05f, pc_z    = -0.50f;

        LookTarget target = TARGET_NONE;
        if (is_looking_at(g.yaw, g.pitch, radio_x, radio_y, radio_z, 0.96f)) target = TARGET_RADIO_BTN;
        else if (is_looking_at(g.yaw, g.pitch, red_x, red_y, red_z, 0.965f)) target = TARGET_RED_BTN;
        else if (is_looking_at(g.yaw, g.pitch, blue_x, blue_y, blue_z, 0.965f)) target = TARGET_BLUE_BTN;
        else if (is_looking_at(g.yaw, g.pitch, pc_x, pc_y, pc_z, 0.93f)) target = TARGET_PC;

        // Handle input (locked during Padington's 30s tea chat)
        if (!g.game_over && g.tea_chat_timer <= 0.0f) {
            if (g.active_event != EVENT_NONE) {
                if (pressed & PSP_CTRL_CROSS) {
                    switch (g.active_event) {
                        case EVENT_ELON_MONEY:
                            g.money -= 500;
                            if (g.money < 0) g.money = 0;
                            g.bomb_lock_timer = 60.0f;
                            set_status(&g, "Gave Elon money! Bombs locked for 1 min.", 3.5f);
                            break;
                        case EVENT_BILL_CHINA:
                            g.elon_anger++;
                            set_status(&g, "Bill pleased. Elon is slightly angry.", 3.5f);
                            break;
                        case EVENT_PADINGTON_TEA:
                            g.tea_chat_timer = 30.0f;
                            set_status(&g, "Padington is here for tea! Friendly chitchat...", 30.0f);
                            break;
                        default:
                            break;
                    }
                    g.active_event = EVENT_NONE;
                } else if (pressed & PSP_CTRL_CIRCLE) {
                    if (g.active_event == EVENT_BILL_CHINA) {
                        g.income_per_min = (int)(g.income_per_min * 0.8f);
                        set_status(&g, "Ignored Bill! Income/min cut by 20%.", 3.5f);
                    }
                    g.active_event = EVENT_NONE;
                }
            } else if (pressed & PSP_CTRL_CROSS) {
                if (target == TARGET_RADIO_BTN) {
                    g.selected_country = (g.selected_country + 1) % 4;
                    char buf[64];
                    sprintf(buf, "Radio selected: %s", country_names[g.selected_country]);
                    set_status(&g, buf, 2.5f);
                } else if (target == TARGET_BLUE_BTN) {
                    g.elmo_deported = !g.elmo_deported;
                    set_status(&g, g.elmo_deported ? "Blue Elmo has been deported!" : "Blue Elmo pardoned.", 3.0f);
                } else if (target == TARGET_RED_BTN) {
                    if (g.bomb_lock_timer > 0.0f) {
                        set_status(&g, "Bombs locked! Wait for Elon cooldown.", 2.5f);
                    } else if (g.selected_country == COUNTRY_NONE) {
                        set_status(&g, "Select a country on the radio first!", 2.5f);
                    } else if (g.free_bombs <= 0 && g.money < g.bomb_cost) {
                        set_status(&g, "Not enough money for a bomb!", 2.5f);
                    } else {
                        if (g.free_bombs > 0) g.free_bombs--;
                        else g.money -= g.bomb_cost;
                        g.bombs_sent++;

                        if (g.selected_country == COUNTRY_RUSSIA) {
                            g.game_over = 1;
                            set_status(&g, "You bombed Russia... GAME OVER!", 999.0f);
                        } else if (g.selected_country == COUNTRY_CHINA) {
                            g.bill_happy = 1;
                            g.free_bombs += 3;
                            g.upgraded_gear = 1;
                            set_status(&g, "Bill happy! +3 free bombs & upgraded PC/radio!", 4.0f);
                        } else if (g.selected_country == COUNTRY_IRAN) {
                            g.aaron_happy = 1;
                            g.aaron_angry = 0;
                            set_status(&g, "Sent bombs to Iran. Aaron is very happy!", 3.5f);
                        } else if (g.selected_country == COUNTRY_IRAQ) {
                            g.aaron_angry = 1;
                            g.aaron_call_timer = 5.0f;
                            set_status(&g, "WRONG COUNTRY! Aaron is furious!", 3.5f);
                        }
                    }
                }
            }
        }

        // --- 3D RENDER ---
        sceGuStart(GU_DIRECT, list);

        sceGuClearColor(0xff1e222e);
        sceGuClearDepth(0);
        sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

        // Projection
        sceGumMatrixMode(GU_PROJECTION);
        sceGumLoadIdentity();
        sceGumPerspective(70.0f, 16.0f / 9.0f, 0.1f, 50.0f);

        // View (first-person camera at desk chair)
        sceGumMatrixMode(GU_VIEW);
        sceGumLoadIdentity();
        sceGumRotateX(-g.pitch);
        sceGumRotateY(g.yaw);
        {
            ScePspFVector3 cam_inv = { 0.0f, -1.35f, -1.2f };
            sceGumTranslate(&cam_inv);
        }

        // Office room (floor, walls, ceiling)
        draw_box(0.0f, -0.05f, -1.5f, 8.0f, 0.1f, 8.0f, 0xff2b3344); // Carpet floor
        draw_box(0.0f,  1.8f,  -4.2f, 8.0f, 3.8f, 0.2f, 0xff5a6678); // Back wall
        draw_box(-3.8f, 1.8f,  -1.0f, 0.2f, 3.8f, 8.0f, 0xff4b5666); // Left wall
        draw_box( 3.8f, 1.8f,  -1.0f, 0.2f, 3.8f, 8.0f, 0xff4b5666); // Right wall
        draw_box(0.0f,  3.6f,  -1.5f, 8.0f, 0.2f, 8.0f, 0xffd0d5dd); // Ceiling

        // Desk
        draw_box( 0.0f, 0.68f, -0.45f, 2.7f, 0.08f, 1.15f, 0xff2a3f5f); // Wooden desktop
        draw_box(-1.2f, 0.34f, -0.45f, 0.15f, 0.68f, 1.0f, 0xff1e2d45); // Left leg
        draw_box( 1.2f, 0.34f, -0.45f, 0.15f, 0.68f, 1.0f, 0xff1e2d45); // Right leg

        // PC monitor (upgrades to sleek gold trim after Bill's reward)
        unsigned int pc_frame = g.upgraded_gear ? 0xff44ccee : 0xff222226;
        draw_box(pc_x, 0.78f, pc_z, 0.28f, 0.12f, 0.20f, pc_frame); // Stand
        draw_box(pc_x, pc_y,  pc_z, 0.68f, 0.44f, 0.06f, pc_frame); // Bezel
        draw_box(pc_x, pc_y,  pc_z + 0.032f, 0.60f, 0.36f, 0.01f, 0xff884422); // Screen

        // Radio + pulsing green button
        unsigned int radio_col = g.upgraded_gear ? 0xff66ccdd : 0xff333d33;
        float pulse = 0.5f + 0.5f * sinf(g.game_time * 6.0f);
        unsigned int green_btn = 0xff000000 | (((int)(120 + 135 * pulse)) << 8);
        draw_box(radio_x, radio_y, radio_z, 0.42f, 0.20f, 0.22f, radio_col);
        draw_box(radio_x, radio_y + 0.02f, radio_z + 0.115f, 0.14f, 0.10f, 0.04f, green_btn);

        // Big red button (left side of desk near radio)
        draw_box(red_x, 0.74f, red_z, 0.26f, 0.04f, 0.26f, 0xff333333);
        draw_box(red_x, red_y, red_z, 0.18f, 0.09f, 0.18f, 0xff2222ee); // ABGR red

        // Middle blue button ("Deport blue Elmo?")
        draw_box(blue_x, 0.74f, blue_z, 0.22f, 0.04f, 0.22f, 0xff333333);
        draw_box(blue_x, blue_y, blue_z, 0.16f, 0.08f, 0.16f, 0xffee6622); // ABGR blue

        sceGuFinish();
        sceGuSync(0, 0);

        // --- 2D TEXT / HUD OVERLAY ---
        pspDebugScreenSetOffset(buf_idx * FRAME_SIZE);
        pspDebugScreenEnableBackColor(0);

        pspTime rtc;
        sceRtcGetCurrentClockLocalTime(&rtc);

        // Top HUD bar
        pspDebugScreenSetTextColor(0xffffffff);
        pspDebugScreenSetXY(1, 1);
        pspDebugScreenPrintf("USB: $%d (+%d/m) | Bombs Free:%d | Target: %s",
            g.money, g.income_per_min, g.free_bombs,
            (g.selected_country == COUNTRY_NONE) ? "NONE" : country_names[g.selected_country]);

        if (g.bomb_lock_timer > 0.0f) {
            pspDebugScreenSetTextColor(0xff44aaff);
            pspDebugScreenSetXY(1, 2);
            pspDebugScreenPrintf("Elon Lock: %.0fs", g.bomb_lock_timer);
        }

        // Crosshair
        pspDebugScreenSetTextColor(0xff00ff88);
        pspDebugScreenSetXY(33, 17);
        pspDebugScreenPrintf("+");

        // Context prompt based on what you look at
        pspDebugScreenSetTextColor(0xff00ffcc);
        if (target == TARGET_BLUE_BTN) {
            pspDebugScreenSetXY(20, 20);
            pspDebugScreenPrintf("Deport blue Elmo?  [X]");
        } else if (target == TARGET_RED_BTN) {
            pspDebugScreenSetXY(20, 20);
            pspDebugScreenPrintf("SEND BOMBS to %s? [X]",
                (g.selected_country == COUNTRY_NONE) ? "(select first)" : country_names[g.selected_country]);
        } else if (target == TARGET_RADIO_BTN) {
            pspDebugScreenSetXY(17, 20);
            pspDebugScreenPrintf("Radio [X]: Iraq / Iran / China / Russia");
        } else if (target == TARGET_PC) {
            pspDebugScreenSetTextColor(0xffffdd55);
            pspDebugScreenSetXY(19, 19);
            pspDebugScreenPrintf("Make Amerika great again");
            pspDebugScreenSetXY(26, 20);
            pspDebugScreenPrintf("%02d:%02d:%02d", rtc.hour, rtc.minutes, rtc.seconds);
        }

        // Padington tea chat overlay
        if (g.tea_chat_timer > 0.0f) {
            pspDebugScreenSetTextColor(0xff88ddff);
            pspDebugScreenSetXY(10, 12);
            pspDebugScreenPrintf("Padington: Lovely tea, Mr. Ronald! (%.0fs left)", g.tea_chat_timer);
        }

        // Active text/call popup
        if (g.active_event != EVENT_NONE) {
            pspDebugScreenSetTextColor(0xff00ffff);
            pspDebugScreenSetXY(2, 29);
            pspDebugScreenPrintf("%s", g.event_msg);
        } else if (g.status_msg_timer > 0.0f) {
            pspDebugScreenSetTextColor(0xffffffff);
            pspDebugScreenSetXY(2, 31);
            pspDebugScreenPrintf("%s", g.status_msg);
        }

        if (g.game_over) {
            pspDebugScreenSetTextColor(0xff2222ff);
            pspDebugScreenSetXY(18, 14);
            pspDebugScreenPrintf("YOU BOMBED RUSSIA - GAME OVER");
            pspDebugScreenSetXY(21, 16);
            pspDebugScreenPrintf("Press START to restart");
        }

        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
        buf_idx = 1 - buf_idx;
    }

    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
