/*
 * gp_leds.h: what the LED chain shows (gp_board_info.leds for the layout).
 * Connected: Home in the host's colour or the input mode's
 * (gp_settings.home_led_source; the mode's at home_led_level), the grips
 * (and the dock) in the host's colour (before it sends one: Home's, or dark
 * with grip_leds_host_only) or their own (grip_led_override), the player
 * number. No host: the Home LED breathes (reconnecting / waiting) or flashes (pairing mode). Low
 * battery: Home flashes red briefly every 2 s, either way.
 */
#ifndef GP_LEDS_H
#define GP_LEDS_H

#include "typedef.h"
#include "gamepad.h"

extern u8 gp_led_rgb[GP_LEDS_MAX][3];   /* the frame; gp_leds_send() shows it */

void gp_leds_send(void);
void gp_leds_dark(void);                /* all off (the supply stays as it is) */
void gp_leds_hold_dark(void);           /* all off, and nothing lights them until gp_leds_release */
void gp_leds_release(void);             /* after gp_leds_hold_dark: charging's animation */
void gp_leds_update(void);              /* Home, grips, player LEDs (also after the LED settings change) */
void gp_leds_mode_changed(void);        /* gp_settings.mode changed (no restart): forgets the host's colour */
void gp_leds_set_error_colour(const u8 *rgb);  /* Home in this (as it is, not the mode's): something is wrong */
void gp_leds_host_gone(void);           /* the host disconnected: its colours forgotten (the grips wait for the next) */
enum { GP_LEDS_LINK_BT, GP_LEDS_LINK_USB, GP_LEDS_LINK_RECEIVER };
void gp_leds_set_link(int link);        /* lit player LEDs: Bluetooth blue, USB white, receiver purple */
void gp_leds_set_searching(int on);     /* receiver link, not connected: all four player LEDs purple */
/* Poll, before gp_leds_home_anim: low battery, Home flashes red over the rest (dark on a red mode colour). */
void gp_leds_low_battery(int low, int connected);

/* From the host (sinput_command), any context. */
void gp_leds_set_player(u8 player);     /* 0 = unassigned, 1..4 */
void gp_leds_set_host_rgb(const u8 *rgb);   /* the grips and the dock (not Home), 0..255, as it comes */
void gp_leds_set_per_led(const u8 *rgb8, u8 incl_players);

/* The active profile on the player LEDs for a moment (it changed). */
void gp_leds_show_profile(void);
void gp_leds_poll(void);                /* every GP_POLL_MS */

/* Poll, while no host is connected. */
void gp_leds_home_anim(int pairing);

#endif
