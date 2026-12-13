/* gp_leds.c: see gp_leds.h. */
#include "system/includes.h"
#include "gp_leds.h"
#include "gp_settings.h"

u8 gp_led_rgb[GP_LEDS_MAX][3];

static u8 gp_player;                    /* 0 = unassigned, 1..4 */
/* The host's colour (SInput 03 04, the DS4 lightbar; 0..255), forgotten
 * when the host goes (gp_host_set, gp_leds_host_gone), shown as it comes.
 * The settings say where (gp_leds_update); by default everywhere, as before
 * there were settings: on Home (home_led_source = mode: the mode's colour
 * instead, so the mode shows) and on the grips and the dock
 * (grip_led_override: their own colours instead). Until a host sends one,
 * Home is in the mode's colour and the grips in Home's (grip_leds_host_only:
 * dark). */
static u8 gp_host_rgb[3];
static u8 gp_host_set;
static u8 gp_err_rgb[3], gp_err;          /* gp_leds_set_error_colour: Home in this, not the mode's */

/* The input mode's colour at full (gp_settings.mode_rgb). */
static const u8 *mode_rgb(void)
{
    return gp_settings.mode_rgb[gp_settings.mode <= GP_MODE_LAST ? gp_settings.mode : GP_MODE_STEAM];
}

/* Home's colour: the mode's at gp_settings.home_led_level % of full, where
 * 6 % is stock's level (16 of 255); times peak (in 1/1024) for the breathing
 * and the flash. An error colour (gp_leds_set_error_colour) as it is. */
static void home_rgb(u8 out[3], u32 peak)
{
    const u8 *m = mode_rgb();
    for (int k = 0; k < 3; k++) {
        u32 v = gp_err ? gp_err_rgb[k] * peak / 1024 : (m[k] * gp_settings.home_led_level * peak / 1024 + 50) / 100;
        out[k] = v > 255 ? 255 : v;
    }
}

static u8 gp_per_led[GP_LEDS_MAX][3];
enum { PER_LED_OFF, PER_LED_BUT_PLAYERS, PER_LED_ALL };   /* the host's per-LED colours cover ... */
static u8 gp_per_led_on;
static u8 gp_link_rgb[3] = {0, 0, 16};  /* lit player LEDs: the link (Bluetooth blue, USB white, receiver purple) */
#define PROFILE_SHOW_MS     1000
static volatile u8 gp_prof_on;
static volatile u32 gp_prof_t0;         /* showing the profile number (purple, the profile's LED) */
static u8 gp_searching;                 /* receiver link, not connected: all player LEDs purple */
static const u8 gp_receiver_rgb[3] = {10, 0, 16};

/* Low battery: Home flashes red, LOWBAT_ON_MS every LOWBAT_PERIOD_MS, over
 * whatever it shows otherwise (the host's colour, or the breathing). On a
 * red mode colour (Switch's) a red flash wouldn't show: Home goes dark for
 * it instead. */
#define LOWBAT_PERIOD_MS    2000
#define LOWBAT_ON_MS        300
static const u8 *lowbat_rgb(void)
{
    static const u8 red[3] = {40, 0, 0}, dark[3] = {0, 0, 0};
    const u8 *m = mode_rgb();
    return m[0] > 2 * m[1] && m[0] > 2 * m[2] ? dark : red;
}
static u8 gp_lowbat, gp_lowbat_lit;
static u32 gp_lowbat_t0;               /* gp_ms() when low started: the flash's phase */

/* Powering off: dark until charging takes the LEDs (gp_leds_release). The
 * host's LED commands still came while Home was held and the link closed,
 * and lit the LEDs again for a moment between dark and off. */
static volatile u8 gp_leds_held;

void gp_leds_send(void)
{
    if (gp_leds_held) {
        return;
    }
    gp_board_led_send((const u8 (*)[3])gp_led_rgb, gp_board_info.leds.count);
}

void gp_leds_dark(void)
{
    memset(gp_led_rgb, 0, sizeof(gp_led_rgb));
    gp_board_led_send((const u8 (*)[3])gp_led_rgb, gp_board_info.leds.count);   /* held or not */
}

void gp_leds_hold_dark(void)
{
    gp_leds_held = 1;
    gp_leds_dark();
}

void gp_leds_release(void)
{
    gp_leds_held = 0;
}

/* Player LED k (0..3) lit for player numbers above k; -1 if the slot isn't one. */
static int player_index(int slot)
{
    for (int k = 0; k < 4; k++) {
        if (gp_board_info.leds.player[k] == slot) {
            return k;
        }
    }
    return -1;
}

/* The player LEDs show the player number in the link's colour; with no
 * number from the host (Windows over Bluetooth never sends one) player 1,
 * so the link always shows. Home, the grips: the comment at gp_host_rgb.
 * The dock's LED follows the left grip. */
void gp_leds_update(void)
{
    static const u8 off[3] = {0, 0, 0}, prof_rgb[3] = {12, 0, 16};
    u8 player = gp_player ? gp_player : 1;
    int home_host = gp_settings.home_led_source == GP_HOME_HOST, grip_own = gp_settings.grip_led_override;
    u8 home[3], grip[2][3];
    if (home_host && gp_host_set) {
        memcpy(home, gp_host_rgb, 3);
    } else {
        home_rgb(home, 1024);
    }
    for (int s = 0; s < 2; s++) {
        const u8 *g = off;
        if (grip_own) {
            g = gp_settings.grip_rgb[s];
        } else if (gp_host_set) {
            g = gp_host_rgb;
        } else if (!gp_settings.grip_leds_host_only) {
            g = home;
        }
        memcpy(grip[s], g, 3);
    }
    for (int i = 0; i < gp_board_info.leds.count; i++) {
        int k = player_index(i);
        int is_home = i == gp_board_info.leds.home;
        const u8 *c = is_home ? home : i == gp_board_info.leds.grip[1] ? grip[1] : grip[0];
        if (k >= 0) {
            c = (k < player) ? gp_link_rgb : off;
        }
        /* The host's per-LED colours (03 80): not on Home in the mode's
         * colour, nor on grips in their own. */
        if ((gp_per_led_on == PER_LED_ALL || (gp_per_led_on == PER_LED_BUT_PLAYERS && k < 0)) &&
            !(is_home && !home_host) && !(k < 0 && !is_home && grip_own)) {
            c = gp_per_led[i];
        }
        if (k >= 0 && gp_searching) {
            c = gp_receiver_rgb;                         /* receiver link, not connected */
        }
        if (k >= 0 && gp_prof_on) {
            c = k == gp_settings.profile ? prof_rgb : off;   /* the profile number, for a moment */
        }
        if (i == gp_board_info.leds.home && gp_lowbat_lit) {
            c = lowbat_rgb();
        }
        memcpy(gp_led_rgb[i], c, 3);
    }
    gp_leds_send();
}

void gp_leds_low_battery(int low, int connected)
{
    u8 lit = 0;
    if (low) {
        if (!gp_lowbat) {
            gp_lowbat_t0 = gp_ms();
        }
        lit = (gp_ms() - gp_lowbat_t0) % LOWBAT_PERIOD_MS < LOWBAT_ON_MS;
    }
    gp_lowbat = low;
    if (lit != gp_lowbat_lit) {
        gp_lowbat_lit = lit;
        if (connected) {
            gp_leds_update();                            /* not connected: gp_leds_home_anim draws it */
        }
    }
}

void gp_leds_set_searching(int on)
{
    if (on != gp_searching) {
        gp_searching = on;
        gp_leds_update();
    }
}

void gp_leds_show_profile(void)
{
    gp_prof_t0 = gp_ms();                                /* before the flag: the poll reads the flag first */
    gp_prof_on = 1;
    gp_leds_update();
}

void gp_leds_poll(void)
{
    if (gp_prof_on && gp_ms() - gp_prof_t0 >= PROFILE_SHOW_MS) {
        gp_prof_on = 0;
        gp_leds_update();                                /* back to the player number */
    }
}

void gp_leds_set_link(int link)
{
    static const u8 rgb[3][3] = {
        {0, 0, 16},                                      /* GP_LEDS_LINK_BT: blue */
        {16, 16, 16},                                    /* GP_LEDS_LINK_USB: white */
        {10, 0, 16},                                     /* GP_LEDS_LINK_RECEIVER: purple (gp_receiver_rgb) */
    };
    memcpy(gp_link_rgb, rgb[link < 3 ? link : 0], 3);
    gp_leds_update();
}

void gp_leds_set_player(u8 player)
{
    gp_player = player;
    gp_leds_update();
}

void gp_leds_set_host_rgb(const u8 *rgb)
{
    memcpy(gp_host_rgb, rgb, 3);
    gp_host_set = 1;
    gp_per_led_on = PER_LED_OFF;
    gp_leds_update();
}

void gp_leds_host_gone(void)
{
    gp_host_set = 0;
    gp_per_led_on = PER_LED_OFF;
    gp_leds_update();
}

void gp_leds_set_per_led(const u8 *rgb8, u8 incl_players)
{
    memcpy(gp_per_led, rgb8, sizeof(gp_per_led));
    gp_per_led_on = incl_players ? PER_LED_ALL : PER_LED_BUT_PLAYERS;
    gp_leds_update();
}

/* Home LED while no host is connected, as stock: it breathes slowly while
 * reconnecting / waiting and flashes in pairing mode, in the colour of the
 * input mode (gp_settings.mode_rgb: Steam yellow, Xbox green, DS4 blue, Switch red). Only the Home slot changes; the host's LED
 * commands only come while connected, so the two never send at once. */
#define HOME_PEAK           3               /* the top of a breath / a flash: 3 x Home's colour, as stock */
#define BREATH_MS           3000            /* one breath, in and out */
#define FLASH_MS            400             /* one flash period (on half, off half) */

void gp_leds_mode_changed(void)
{
    gp_host_set = 0;                                     /* a new mode: the host's colour comes again */
}

void gp_leds_set_error_colour(const u8 *rgb)
{
    memcpy(gp_err_rgb, rgb, 3);
    gp_err = 1;
}

void gp_leds_home_anim(int pairing)
{
    u32 level, t;                                        /* 0 .. 1024 * HOME_PEAK */
    if (pairing) {
        t = gp_ms() % FLASH_MS;                          /* the phase by the clock */
        level = t < FLASH_MS / 2 ? 1024 * HOME_PEAK : 0;
    } else {
        t = gp_ms() % BREATH_MS;
        u32 x = t < BREATH_MS / 2 ? t : BREATH_MS - t;  /* 0 .. half, triangle */
        level = 1024 * HOME_PEAK * x / (BREATH_MS / 2) * x / (BREATH_MS / 2);   /* squared: looks even */
    }
    u8 home[3];
    home_rgb(home, level);
    memcpy(gp_led_rgb[gp_board_info.leds.home], gp_lowbat_lit ? lowbat_rgb() : home, 3);
    gp_leds_send();
}
