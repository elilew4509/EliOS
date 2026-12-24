/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../compositor/gesture.h"
#include <stdio.h>
#include <string.h>
static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d %s\n", __func__, __LINE__, #c); } } while (0)

static struct gesture g;
static enum gesture_result r;
static enum gesture_action a;
static void setup(void) { gesture_default_config(&g.config); gesture_init(&g, 1024, 768); }

/* Move in steps like a real finger; ends with the finger still down. */
static void drag(double x0, double y0, double x1, double y1, uint32_t *t) {
	CHECK(gesture_down(&g, 1, *t, x0, y0) == GESTURE_HOLD);
	for (int i = 1; i <= 10; i++) {
		*t += 10;
		r = gesture_motion(&g, 1, *t, x0 + (x1 - x0) * i / 10, y0 + (y1 - y0) * i / 10);
	}
}
static void swipe(double x0, double y0, double x1, double y1, enum gesture_action want) {
	uint32_t t = 1000; setup(); drag(x0, y0, x1, y1, &t);
	CHECK(r == GESTURE_CONSUME);
	CHECK(gesture_up(&g, 1, t + 5, &a) == GESTURE_CONSUME);
	CHECK(a == want); CHECK(g.phase == PHASE_IDLE);
}
static void test_swipes(void) {
	swipe(500, 765, 500, 500, ACTION_HOME);
	swipe(2, 400, 200, 410, ACTION_BACK);
	swipe(1022, 400, 800, 410, ACTION_BACK);
	swipe(200, 2, 210, 300, ACTION_NOTIFICATIONS);
	swipe(900, 2, 890, 300, ACTION_CONTROL_CENTER);
	swipe(500, 765, 500, 730, ACTION_NONE); /* too short to act */
	swipe(1, 766, 20, 400, ACTION_HOME);    /* corner belongs to the bottom */
}
static void test_hold_opens_overview(void) {
	uint32_t t = 0; setup(); drag(500, 765, 500, 500, &t);
	uint32_t wait = gesture_tick(&g, t, &r, &a);
	CHECK(wait > 0 && a == ACTION_NONE);
	CHECK(gesture_tick(&g, t + 300, &r, &a) == 0); CHECK(a == ACTION_OVERVIEW);
	CHECK(gesture_motion(&g, 1, t + 310, 500, 300) == GESTURE_CONSUME);
	CHECK(gesture_up(&g, 1, t + 320, &a) == GESTURE_CONSUME); CHECK(a == ACTION_NONE); /* once only */
}
static void test_moving_finger_does_not_hold(void) {
	uint32_t t = 0; setup(); drag(500, 765, 500, 600, &t);
	for (int i = 0; i < 20; i++) { t += 50; gesture_motion(&g, 1, t, 500, 600 - 15 * i); gesture_tick(&g, t, &r, &a); CHECK(a == ACTION_NONE); }
}
static void test_app_keeps_its_touches(void) {
	setup();
	CHECK(gesture_down(&g, 1, 0, 500, 400) == GESTURE_PASS);
	CHECK(gesture_motion(&g, 1, 5, 500, 10) == GESTURE_PASS); /* swipe that ends at an edge */
	CHECK(gesture_up(&g, 1, 9, &a) == GESTURE_PASS);
	/* tap at the edge */
	CHECK(gesture_down(&g, 1, 0, 500, 766) == GESTURE_HOLD);
	CHECK(gesture_up(&g, 1, 50, &a) == GESTURE_REPLAY);
	/* long press at the edge */
	CHECK(gesture_down(&g, 1, 0, 500, 766) == GESTURE_HOLD);
	CHECK(gesture_tick(&g, 50, &r, &a) == 110);
	gesture_tick(&g, 170, &r, &a); CHECK(r == GESTURE_REPLAY);
	CHECK(gesture_motion(&g, 1, 180, 500, 700) == GESTURE_PASS);
	gesture_up(&g, 1, 190, &a);
	/* sliding along the edge */
	CHECK(gesture_down(&g, 1, 0, 2, 300) == GESTURE_HOLD);
	CHECK(gesture_motion(&g, 1, 10, 4, 330) == GESTURE_REPLAY);
	CHECK(gesture_motion(&g, 1, 20, 4, 360) == GESTURE_PASS);
}
static void test_second_finger(void) {
	setup();
	CHECK(gesture_down(&g, 1, 0, 500, 766) == GESTURE_HOLD);
	CHECK(gesture_down(&g, 2, 10, 600, 700) == GESTURE_REPLAY);
	CHECK(gesture_motion(&g, 1, 20, 500, 600) == GESTURE_PASS);
	uint32_t t = 0; setup(); drag(500, 765, 500, 500, &t);
	CHECK(gesture_down(&g, 2, t, 600, 400) == GESTURE_CONSUME);
	CHECK(gesture_up(&g, 2, t, &a) == GESTURE_CONSUME); CHECK(a == ACTION_NONE);
	CHECK(gesture_up(&g, 1, t, &a) == GESTURE_CONSUME); CHECK(a == ACTION_HOME);
}
static void test_options(void) {
	setup();
	CHECK(gesture_set_option(&g.config, "left", "none"));
	CHECK(gesture_down(&g, 1, 0, 2, 400) == GESTURE_PASS); /* a disabled edge costs apps nothing */
	CHECK(gesture_set_option(&g.config, "bottom", "overview"));
	CHECK(gesture_set_option(&g.config, "edge-size", "20")); CHECK(g.config.edge_size == 20);
	CHECK(!gesture_set_option(&g.config, "edge-size", "500")); CHECK(g.config.edge_size == 20);
	CHECK(!gesture_set_option(&g.config, "edge-size", "nan"));
	CHECK(!gesture_set_option(&g.config, "edge-size", "12x"));
	CHECK(!gesture_set_option(&g.config, "bottom", "explode"));
	CHECK(!gesture_set_option(&g.config, "nothing", "1"));
	for (int i = 0; i < ACTION_COUNT; i++) { enum gesture_action b; CHECK(gesture_action_parse(gesture_action_name(i), &b) && (int)b == i); }
}
static void test_clock_wrap(void) { /* event time is 32 bits and wraps after 49 days */
	uint32_t t = UINT32_MAX - 50; setup(); drag(500, 765, 500, 500, &t);
	gesture_tick(&g, t + 300, &r, &a); CHECK(a == ACTION_OVERVIEW);
}
int main(void) {
	test_swipes(); test_hold_opens_overview(); test_moving_finger_does_not_hold();
	test_app_keeps_its_touches(); test_second_finger(); test_options(); test_clock_wrap();
	printf("gesture: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
