/* SPDX-License-Identifier: GPL-2.0-or-later
 * Faster drawing, in landscape above all.
 *
 * The iPad's panel is upright, so in landscape wlroots has pixman turn every picture by a quarter while copying
 * it. Pixman does that one pixel at a time, in an order that is hard on the cache, and has nothing prepared for
 * pictures with transparency. This file stands in front of the three pixman functions that wlroots uses (a program's
 * own functions win over a library's) and does exact quarter turns itself, in blocks of 16 by 16 pixels. All else
 * goes to pixman as before. If wlroots changes how it calls pixman, the result is the old speed, not a wrong
 * picture. tests/test_turn.c compares the two.
 *
 * Upright, or upside down, there is nothing to turn, but pixman's own copying of a whole screen took 22 ms on a PC where
 * a plain one takes 3: straight().
 *
 * The same with every pixel doubled in both directions, for apps that draw at half the screen's resolution while a video
 * plays (apps_detail). Pixman would smooth between the pixels, at ten times the price. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pixman.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define N 16 /* pixels: a cache line of 64 bytes */
#define EXPORT __attribute__((visibility("default"), used))

typedef uint32_t v4 __attribute__((vector_size(16)));

typedef void composite_fn(pixman_op_t, pixman_image_t *, pixman_image_t *, pixman_image_t *, int32_t, int32_t,
	int32_t, int32_t, int32_t, int32_t, int32_t, int32_t);
typedef pixman_bool_t clip_fn(pixman_image_t *, const pixman_region32_t *);
typedef pixman_bool_t transform_fn(pixman_image_t *, const pixman_transform_t *);

/* Pixman lets nobody read an image's clip and transform back, so remember the last ones set. */
static struct {
	pixman_image_t *image;
	const pixman_region32_t *region;
} clip;
static struct {
	pixman_image_t *image;
	pixman_transform_t matrix;
} turned;

static void *real(const char *name) {
	return dlsym(RTLD_NEXT, name);
}

EXPORT pixman_bool_t pixman_image_set_clip_region32(pixman_image_t *image, const pixman_region32_t *region) {
	static clip_fn *next;
	next = next ? next : (clip_fn *)real("pixman_image_set_clip_region32");
	clip.image = image;
	clip.region = region;
	return next(image, region);
}

EXPORT pixman_bool_t pixman_image_set_transform(pixman_image_t *image, const pixman_transform_t *transform) {
	static transform_fn *next;
	next = next ? next : (transform_fn *)real("pixman_image_set_transform");
	turned.image = transform ? image : NULL;
	if (transform) {
		turned.matrix = *transform;
	}
	return next(image, transform);
}

/* Pixel (left + x, top + y) of the target is pixel (x0 + dx * (y >> twice), y0 + dy * (x >> twice)) of the source; dx and dy
 * are 1 or -1, twice is 1 to double all pixels. */
struct turn {
	const uint32_t *src;
	uint32_t *dst;
	int src_stride, dst_stride; /* in pixels */
	int x0, y0, dx, dy, left, top, twice;
	uint32_t opaque; /* 0xff000000 if the source has no transparency */
	bool blend;
};

static inline v4 load(const uint32_t *p) {
	v4 v;
	memcpy(&v, p, sizeof(v));
	return v;
}

static void turn_block(const struct turn *t, int x, int y, uint32_t out[N][N]) {
	v4 in[N][N / 4];
	x -= t->left;
	y -= t->top;
	int left = t->dx > 0 ? t->x0 + y : t->x0 - y - (N - 1);
	for (int i = 0; i < N; i++) {
		const uint32_t *p = t->src + (ptrdiff_t)(t->y0 + t->dy * (x + i)) * t->src_stride + left;
		__builtin_prefetch(p + (ptrdiff_t)t->dy * N * t->src_stride); /* the next block's */
		for (int k = 0; k < N / 4; k++) {
			in[i][k] = load(p + 4 * k);
		}
	}
	for (int k = 0; k < N / 4; k++) {
		for (int i = 0; i < N; i += 4) {
			v4 a = in[i][k], b = in[i + 1][k], c = in[i + 2][k], d = in[i + 3][k];
			v4 ab = __builtin_shufflevector(a, b, 0, 4, 1, 5), cd = __builtin_shufflevector(c, d, 0, 4, 1, 5);
			v4 AB = __builtin_shufflevector(a, b, 2, 6, 3, 7), CD = __builtin_shufflevector(c, d, 2, 6, 3, 7);
			v4 rows[4] = {__builtin_shufflevector(ab, cd, 0, 1, 4, 5), __builtin_shufflevector(ab, cd, 2, 3, 6, 7),
				__builtin_shufflevector(AB, CD, 0, 1, 4, 5), __builtin_shufflevector(AB, CD, 2, 3, 6, 7)};
			for (int j = 0; j < 4; j++) {
				int row = t->dx > 0 ? 4 * k + j : N - 1 - 4 * k - j;
				memcpy(&out[row][i], &rows[j], sizeof(v4));
			}
		}
	}
}

/* A quarter of the pixels, each four times. x and y are even, seen from the picture's corner. */
static void turn_block_twice(const struct turn *t, int x, int y, uint32_t out[N][N]) {
	enum { H = N / 2 };
	x = (x - t->left) / 2;
	y = (y - t->top) / 2;
	int left = t->dx > 0 ? t->x0 + y : t->x0 - y - (H - 1);
	v4 in[H][H / 4];
	for (int i = 0; i < H; i++) {
		const uint32_t *p = t->src + (ptrdiff_t)(t->y0 + t->dy * (x + i)) * t->src_stride + left;
		__builtin_prefetch(p + (ptrdiff_t)t->dy * H * t->src_stride);
		for (int k = 0; k < H / 4; k++) {
			in[i][k] = load(p + 4 * k);
		}
	}
	for (int k = 0; k < H / 4; k++) {
		for (int i = 0; i < H; i += 4) {
			v4 a = in[i][k], b = in[i + 1][k], c = in[i + 2][k], d = in[i + 3][k];
			v4 ab = __builtin_shufflevector(a, b, 0, 4, 1, 5), cd = __builtin_shufflevector(c, d, 0, 4, 1, 5);
			v4 AB = __builtin_shufflevector(a, b, 2, 6, 3, 7), CD = __builtin_shufflevector(c, d, 2, 6, 3, 7);
			v4 rows[4] = {__builtin_shufflevector(ab, cd, 0, 1, 4, 5), __builtin_shufflevector(ab, cd, 2, 3, 6, 7),
				__builtin_shufflevector(AB, CD, 0, 1, 4, 5), __builtin_shufflevector(AB, CD, 2, 3, 6, 7)};
			for (int j = 0; j < 4; j++) {
				int row = 2 * (t->dx > 0 ? 4 * k + j : H - 1 - 4 * k - j);
				v4 pair[2] = {__builtin_shufflevector(rows[j], rows[j], 0, 0, 1, 1), __builtin_shufflevector(rows[j], rows[j], 2, 2, 3, 3)};
				memcpy(&out[row][2 * i], pair, sizeof(pair));
				memcpy(&out[row + 1][2 * i], pair, sizeof(pair));
			}
		}
	}
}

static void turn_edge(const struct turn *t, int x, int y, int w, int h, uint32_t out[N][N]) {
	for (int i = 0; i < w; i++) {
		const uint32_t *p = t->src + (ptrdiff_t)(t->y0 + t->dy * ((x - t->left + i) >> t->twice)) * t->src_stride + t->x0;
		for (int j = 0; j < h; j++) {
			out[j][i] = p[t->dx * ((y - t->top + j) >> t->twice)];
		}
	}
}

/* v * a / 255 for two channels at once, rounded as pixman does. */
static inline uint32_t scale2(uint32_t v, uint32_t a) {
	uint32_t p = v * a + 0x800080;
	return (p + ((p >> 8) & 0xff00ff)) >> 8 & 0xff00ff;
}

static void put(const struct turn *t, int x, int y, int w, int h, uint32_t out[N][N]) {
	uint32_t all = 0xff000000, any = 0;
	if (t->blend) {
		for (int j = 0; j < h; j++) {
			for (int i = 0; i < w; i++) {
				all &= out[j][i];
				any |= out[j][i];
			}
		}
		if (!any) {
			return; /* nothing but transparent pixels */
		}
	}
	for (int j = 0; j < h; j++) {
		uint32_t *d = t->dst + (ptrdiff_t)(y + j) * t->dst_stride + x;
		if (all == 0xff000000 && w == N) {
			for (int i = 0; i < N; i++) { /* a fixed count: the compiler turns this into four stores */
				d[i] = out[j][i] | t->opaque;
			}
			continue;
		}
		if (all == 0xff000000) {
			for (int i = 0; i < w; i++) {
				d[i] = out[j][i] | t->opaque;
			}
			continue;
		}
		for (int i = 0; i < w; i++) {
			uint32_t s = out[j][i], keep = 255 - (s >> 24);
			/* Premultiplied, so the sum fits; a client that breaks that rule gets pixman's saturation. */
			uint32_t rb = (s & 0xff00ff) + scale2(d[i] & 0xff00ff, keep);
			uint32_t ag = (s >> 8 & 0xff00ff) + scale2(d[i] >> 8 & 0xff00ff, keep);
			rb |= 0x1000100 - (rb >> 8 & 0xff00ff);
			ag |= 0x1000100 - (ag >> 8 & 0xff00ff);
			d[i] = (rb & 0xff00ff) | (ag & 0xff00ff) << 8;
		}
	}
}

static void turn_band(const struct turn *t, int x1, int x2, int y, int h) {
	uint32_t out[N][N];
	for (int x = x1, w; x < x2; x += w) {
		w = N - (x & (N - 1)); /* blocks start where the target's cache lines do */
		w = w > x2 - x ? x2 - x : w;
		if (w == N && h == N && !t->twice) {
			turn_block(t, x, y, out);
		} else if (w == N && h == N && !((x - t->left) & 1) && !((y - t->top) & 1)) {
			turn_block_twice(t, x, y, out);
		} else {
			turn_edge(t, x, y, w, h, out);
		}
		put(t, x, y, w, h, out);
	}
}

/* Band by band, in the order in which the source's addresses rise: a third faster than falling. */
static void turn_rect(const struct turn *t, int x1, int y1, int x2, int y2) {
	int first = y1 & -N, last = (y2 - 1) & -N;
	for (int i = 0; i <= last - first; i += N) {
		int band = t->dx > 0 ? first + i : last - i;
		int top = band < y1 ? y1 : band, bottom = band + N > y2 ? y2 : band + N;
		turn_band(t, x1, x2, top, bottom - top);
	}
}

/* Upright or upside down. Here pixel (left + x, top + y) is pixel (x0 + dx * (x >> twice), y0 + dy * (y >> twice)). */
static void straight(const struct turn *t, int x1, int y1, int x2, int y2) {
	for (int y = y1; y < y2; y++) {
		const uint32_t *p = t->src + (ptrdiff_t)(t->y0 + t->dy * ((y - t->top) >> t->twice)) * t->src_stride + t->x0;
		uint32_t *d = t->dst + (ptrdiff_t)y * t->dst_stride;
		if (!t->blend && !t->opaque && !t->twice && t->dx > 0) {
			memcpy(d + x1, p + x1 - t->left, (size_t)(x2 - x1) * 4);
			continue;
		}
		for (int x = x1, w; x < x2; x += w) {
			uint32_t out[N][N];
			w = x2 - x < N ? x2 - x : N;
			const uint32_t *q = p + t->dx * ((x - t->left) >> t->twice);
			if (!t->twice && t->dx > 0) {
				memcpy(out[0], q, w * 4);
			} else if (!t->twice) {
				for (int i = 0; i < w; i++) {
					out[0][i] = q[-i];
				}
			} else {
				for (int i = 0; i < w; i++) {
					out[0][i] = p[t->dx * ((x - t->left + i) >> 1)];
				}
			}
			put(t, x, y, w, 1, out);
		}
	}
}

static bool whole(pixman_fixed_t v) {
	return pixman_fixed_fraction(v) == 0;
}

static bool turn(pixman_op_t op, pixman_image_t *src, pixman_image_t *dst, int src_x, int src_y, int dst_x, int dst_y, int w, int h) {
	const pixman_transform_t as_it_is = {{{pixman_fixed_1, 0, pixman_int_to_fixed(src_x)}, {0, pixman_fixed_1, pixman_int_to_fixed(src_y)}, {0, 0, pixman_fixed_1}}};
	const bool moved = src == turned.image;
	const pixman_fixed_t (*m)[3] = moved ? turned.matrix.matrix : as_it_is.matrix;
	const bool upright = !m[0][1] && !m[1][0];
	const pixman_fixed_t across = upright ? m[0][0] : m[0][1], down = upright ? m[1][1] : m[1][0];
	const int twice = across == pixman_fixed_1 / 2 || across == -pixman_fixed_1 / 2;
	const pixman_fixed_t one = pixman_fixed_1 >> twice; /* a step of one pixel on the screen, in the picture */
	if ((moved && (src_x || src_y)) || (op != PIXMAN_OP_SRC && op != PIXMAN_OP_OVER) || (!upright && (m[0][0] || m[1][1])) ||
			m[2][0] || m[2][1] || m[2][2] != pixman_fixed_1 || (across != one && across != -one) || (down != one && down != -one) ||
			!whole(m[0][2]) || !whole(m[1][2])) {
		return false;
	}
	struct turn t = {.src = pixman_image_get_data(src), .dst = pixman_image_get_data(dst)};
	pixman_format_code_t from = t.src ? pixman_image_get_format(src) : 0, to = t.dst ? pixman_image_get_format(dst) : 0;
	if ((from != PIXMAN_a8r8g8b8 && from != PIXMAN_x8r8g8b8) || (to != PIXMAN_a8r8g8b8 && to != PIXMAN_x8r8g8b8) ||
			pixman_image_get_stride(src) % 4 || pixman_image_get_stride(dst) % 4) {
		return false;
	}
	t.src_stride = pixman_image_get_stride(src) / 4;
	t.dst_stride = pixman_image_get_stride(dst) / 4;
	t.dx = across > 0 ? 1 : -1;
	t.dy = down > 0 ? 1 : -1;
	t.opaque = from == PIXMAN_x8r8g8b8 ? 0xff000000 : 0;
	t.blend = op == PIXMAN_OP_OVER && !t.opaque;
	/* A pixel's centre is half a pixel from its corner, so counting down begins one lower. */
	t.x0 = pixman_fixed_to_int(m[0][2]) - (t.dx < 0);
	t.y0 = pixman_fixed_to_int(m[1][2]) - (t.dy < 0);
	t.left = dst_x;
	t.top = dst_y;
	t.twice = twice;

	/* Where the whole box lies in the source. Outside of it pixman has rules of its own: leave that to it. */
	int xa = t.x0, xb = t.x0 + t.dx * (((upright ? w : h) - 1) >> twice);
	int ya = t.y0, yb = t.y0 + t.dy * (((upright ? h : w) - 1) >> twice);
	int sw = pixman_image_get_width(src), sh = pixman_image_get_height(src);
	if (w <= 0 || h <= 0 || xa < 0 || xb < 0 || ya < 0 || yb < 0 || xa >= sw || xb >= sw || ya >= sh || yb >= sh) {
		return false;
	}

	pixman_region32_t region;
	pixman_region32_init_rect(&region, 0, 0, pixman_image_get_width(dst), pixman_image_get_height(dst));
	pixman_region32_intersect_rect(&region, &region, dst_x, dst_y, w, h);
	bool ok = clip.image == dst && (!clip.region || pixman_region32_intersect(&region, &region, clip.region));
	int n;
	const pixman_box32_t *box = pixman_region32_rectangles(&region, &n);
	for (int i = 0; ok && i < n; i++) {
		(upright ? straight : turn_rect)(&t, box[i].x1, box[i].y1, box[i].x2, box[i].y2);
	}
	pixman_region32_fini(&region);
	return ok;
}

EXPORT void pixman_image_composite32(pixman_op_t op, pixman_image_t *src, pixman_image_t *mask, pixman_image_t *dst,
		int32_t src_x, int32_t src_y, int32_t mask_x, int32_t mask_y, int32_t dst_x, int32_t dst_y, int32_t w, int32_t h) {
	static composite_fn *next;
	next = next ? next : (composite_fn *)real("pixman_image_composite32");
	if (mask || !turn(op, src, dst, src_x, src_y, dst_x, dst_y, w, h)) {
		next(op, src, mask, dst, src_x, src_y, mask_x, mask_y, dst_x, dst_y, w, h);
	}
}
