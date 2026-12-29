/* SPDX-License-Identifier: GPL-2.0-or-later
 * compositor/turn.c against pixman itself: same pixels for thousands of random pictures, turns and clips. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pixman.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef void composite_fn(pixman_op_t, pixman_image_t *, pixman_image_t *, pixman_image_t *, int32_t, int32_t,
	int32_t, int32_t, int32_t, int32_t, int32_t, int32_t);

static int below(int n) {
	return rand() % n;
}

static double ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static void fill(uint32_t *p, int n, int kind) {
	for (int i = 0; i < n; i++) {
		uint32_t a = kind == 0 ? 255 : kind == 1 ? below(256) : i / 700 % 3 == 0 ? 0 : i / 700 % 3 == 1 ? 255 : below(256);
		uint32_t c = 0;
		for (int k = 0; k < 3; k++) {
			c = c << 8 | (a ? below(a + 1) : 0);
		}
		p[i] = a << 24 | c;
	}
	if (kind == 3) { /* breaks the rule that colours are multiplied by alpha */
		for (int i = 0; i < n; i++) {
			p[i] = (uint32_t)rand() * 2654435761u;
		}
	}
}

/* The transform wlroots makes for a surface of w by h whose top left corner is at (x, y) of the buffer. */
static void wl_transform(pixman_transform_t *t, int turn, int flip, int x, int y, int w, int h) {
	pixman_transform_init_identity(t);
	if (turn == 1) {
		pixman_transform_translate(t, NULL, 0, -pixman_int_to_fixed(w));
		pixman_transform_rotate(t, NULL, 0, pixman_fixed_1);
	} else if (turn == 3) {
		pixman_transform_translate(t, NULL, -pixman_int_to_fixed(h), 0);
		pixman_transform_rotate(t, NULL, 0, -pixman_fixed_1);
	} else if (turn == 2) {
		pixman_transform_translate(t, NULL, -pixman_int_to_fixed(w), -pixman_int_to_fixed(h));
		pixman_transform_rotate(t, NULL, -pixman_fixed_1, 0);
	}
	if (flip) {
		pixman_transform_translate(t, NULL, -pixman_int_to_fixed(w), 0);
		pixman_transform_scale(t, NULL, -pixman_fixed_1, pixman_fixed_1);
	}
	pixman_transform_translate(t, NULL, pixman_int_to_fixed(x), pixman_int_to_fixed(y));
}

int main(int argc, char **argv) {
	composite_fn *theirs = (composite_fn *)dlsym(dlopen("libpixman-1.so.0", RTLD_NOW), "pixman_image_composite32");
	if (!theirs || theirs == pixman_image_composite32) {
		puts("pixman's own function was not found");
		return 1;
	}
	int rounds = argc > 1 ? atoi(argv[1]) : 6000, failed = 0;
	srand(1);
	for (int r = 0; r < rounds && failed < 5; r++) {
		int sw = 1 + below(90), sh = 1 + below(90), dw = 1 + below(90), dh = 1 + below(90);
		int pad = below(3), turn = below(3) ? 1 + 2 * below(2) : below(4), flip = !below(8), kind = below(4);
		uint32_t *s = malloc((sw + pad) * sh * 4), *a = malloc(dw * dh * 4), *b = malloc(dw * dh * 4);
		fill(s, (sw + pad) * sh, kind);
		fill(a, dw * dh, 0);
		memcpy(b, a, dw * dh * 4);
		pixman_format_code_t from = below(2) ? PIXMAN_a8r8g8b8 : PIXMAN_x8r8g8b8, to = below(2) ? PIXMAN_a8r8g8b8 : PIXMAN_x8r8g8b8;
		pixman_image_t *S = pixman_image_create_bits(from, sw, sh, s, (sw + pad) * 4);
		pixman_image_t *A = pixman_image_create_bits(to, dw, dh, a, dw * 4), *B = pixman_image_create_bits(to, dw, dh, b, dw * 4);
		int cx = below(sw), cy = below(sh), cw = 1 + below(sw - cx), ch = 1 + below(sh - cy); /* the part shown */
		int bw = turn & 1 ? ch : cw, bh = turn & 1 ? cw : ch;
		pixman_transform_t t;
		wl_transform(&t, turn, flip, cx, cy, cw, ch);
		int twice = !below(3);
		if (twice) { /* an app with a video, at half the resolution. We never smooth between its pixels */
			for (int i = 0; i < 2; i++) {
				t.matrix[i][0] /= 2;
				t.matrix[i][1] /= 2;
			}
			bw *= 2;
			bh *= 2;
		}
		if (!below(20)) {
			t.matrix[0][2] += below(65536); /* not on whole pixels: pixman's work */
		}
		bool plain = !below(6); /* no transform at all: from (cx, cy) of the picture on */
		if (plain) {
			bw = cw;
			bh = ch;
		} else {
			cx = cy = 0;
		}
		pixman_image_set_transform(S, plain ? NULL : &t);
		pixman_image_set_filter(S, !twice && below(2) ? PIXMAN_FILTER_BILINEAR : PIXMAN_FILTER_NEAREST, NULL, 0);
		pixman_image_set_repeat(S, PIXMAN_REPEAT_PAD);
		pixman_region32_t region;
		pixman_region32_init(&region);
		for (int i = below(4); i >= 0; i--) {
			pixman_region32_union_rect(&region, &region, below(dw), below(dh), 1 + below(dw), 1 + below(dh));
		}
		int clipped = below(4), x = below(dw + 20) - 20, y = below(dh + 20) - 20;
		pixman_op_t op = below(2) ? PIXMAN_OP_SRC : PIXMAN_OP_OVER;
		pixman_image_t *mask = below(12) ? NULL : pixman_image_create_solid_fill(&(pixman_color_t){.alpha = 0x8000});
		pixman_image_set_clip_region32(B, clipped ? &region : NULL);
		theirs(op, S, mask, B, cx, cy, 0, 0, x, y, bw, bh);
		pixman_image_set_clip_region32(A, clipped ? &region : NULL);
		pixman_image_composite32(op, S, mask, A, cx, cy, 0, 0, x, y, bw, bh);
		uint32_t care = to == PIXMAN_a8r8g8b8 ? 0xffffffff : 0xffffff;
		for (int i = 0; i < dw * dh; i++) {
			if ((a[i] ^ b[i]) & care) {
				printf("FAIL round %d: turn %d flip %d op %d kind %d, pixel %d,%d is %08x, pixman says %08x\n",
					r, turn, flip, op, kind, i % dw, i / dw, a[i], b[i]);
				failed++;
				break;
			}
		}
		pixman_image_set_transform(S, NULL);
		pixman_image_set_clip_region32(A, NULL);
		pixman_region32_fini(&region);
		pixman_image_unref(S);
		pixman_image_unref(A);
		pixman_image_unref(B);
		if (mask) {
			pixman_image_unref(mask);
		}
		free(s);
		free(a);
		free(b);
	}
	printf("turn: %d pictures, %d different\n", rounds, failed);

	/* For information: the iPad's screen, turned. */
	enum { W = 2048, H = 1536 };
	uint32_t *s = aligned_alloc(4096, W * H * 4), *d = aligned_alloc(4096, W * H * 4); /* as real buffers are */
	memset(d, 9, W * H * 4);
	for (int i = 0; i < 6; i++) {
		int kind = i & 2, turn = i & 1 ? 3 : 1, twice = i / 4;
		fill(s, W * H, kind);
		pixman_image_t *S = pixman_image_create_bits(PIXMAN_a8r8g8b8, W, H, s, W * 4), *D = pixman_image_create_bits(PIXMAN_x8r8g8b8, H, W, d, H * 4);
		pixman_transform_t t;
		wl_transform(&t, turn, 0, 0, 0, W >> twice, H >> twice);
		if (twice) {
			t.matrix[0][1] /= 2;
			t.matrix[1][0] /= 2;
			pixman_image_set_filter(S, PIXMAN_FILTER_BILINEAR, NULL, 0); /* as wlroots asks for */
		}
		pixman_image_set_transform(S, &t);
		pixman_image_set_clip_region32(D, NULL);
		pixman_op_t op = kind ? PIXMAN_OP_OVER : PIXMAN_OP_SRC;
		double t0 = ms();
		for (int i = 0; i < 10; i++) {
			theirs(op, S, NULL, D, 0, 0, 0, 0, 0, 0, H, W);
		}
		double t1 = ms();
		for (int i = 0; i < 10; i++) {
			pixman_image_composite32(op, S, NULL, D, 0, 0, 0, 0, 0, 0, H, W);
		}
		printf("%s, %d degrees: pixman %.1f ms, ours %.1f ms\n", twice ? "doubled" : kind ? "partly transparent" : "opaque", turn * 90, (t1 - t0) / 10, (ms() - t1) / 10);
	}
	for (int upside = 0; upside < 2; upside++) {
		pixman_image_t *S = pixman_image_create_bits(PIXMAN_x8r8g8b8, H, W, s, H * 4), *D = pixman_image_create_bits(PIXMAN_x8r8g8b8, H, W, d, H * 4);
		pixman_transform_t t;
		wl_transform(&t, 2, 0, 0, 0, H, W);
		pixman_image_set_transform(S, upside ? &t : NULL);
		pixman_image_set_clip_region32(D, NULL);
		double t0 = ms();
		for (int i = 0; i < 10; i++) {
			theirs(PIXMAN_OP_SRC, S, NULL, D, 0, 0, 0, 0, 0, 0, H, W);
		}
		double t1 = ms();
		for (int i = 0; i < 10; i++) {
			pixman_image_composite32(PIXMAN_OP_SRC, S, NULL, D, 0, 0, 0, 0, 0, 0, H, W);
		}
		printf("%s: pixman %.1f ms, ours %.1f ms\n", upside ? "upside down" : "upright", (t1 - t0) / 10, (ms() - t1) / 10);
	}
	return failed != 0;
}
