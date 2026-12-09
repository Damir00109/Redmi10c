/*
 * fp-nbis — run two 64x64 Silead frames through libfprint's NBIS matcher
 * (mindtct minutiae extraction + bozorth3 comparison).
 *
 * The internal fpi_print_* functions are exported by libfprint-2-tod;
 * the image API (fp_image_new/detect_minutiae) comes from libfprint-2.
 *
 * Build:
 *   cc -O2 -o fp-nbis fp-nbis.c $(pkg-config --cflags --libs libfprint-2) \
 *      -l:libfprint-2-tod.so.1
 *
 * Usage:
 *   fp-nbis [--scale N] [--invert] a.raw b.raw
 */
#include <glib.h>
#include <libfprint-2/fp-image.h>

/* fp-print.h in the distro dev package has a circular dependency with
 * fp-device.h, so declare just what we need here. */
typedef struct _FpPrint FpPrint;
GType fp_print_get_type(void);
#define FP_TYPE_PRINT (fp_print_get_type())
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* internal libfprint API (exported by libfprint-2-tod.so.1) */
typedef enum {
	FPI_PRINT_UNDEFINED = 0,
	FPI_PRINT_RAW,
	FPI_PRINT_NBIS,
} FpiPrintType;

typedef enum {
	FPI_MATCH_ERROR = -1,
	FPI_MATCH_FAIL,
	FPI_MATCH_SUCCESS,
} FpiMatchResult;

void fpi_print_set_type(FpPrint *print, FpiPrintType type);
gboolean fpi_print_add_from_image(FpPrint *print, FpImage *image, GError **error);
FpiMatchResult fpi_print_bz3_match(FpPrint *tmpl, FpPrint *probe,
				   gint threshold, GError **error);

/* FpImage's public leading fields (see libfprint fpi-image.h) */
struct fp_image_layout {
	GObject parent;
	guint width;
	guint height;
	gdouble ppmm;
};

static GMainLoop *loop;
static gboolean detect_ok;

static void detect_cb(GObject *src, GAsyncResult *res, gpointer data)
{
	GError *err = NULL;

	(void)data;
	detect_ok = fp_image_detect_minutiae_finish(FP_IMAGE(src), res, &err);
	if (!detect_ok)
		fprintf(stderr, "minutiae: %s\n",
			err ? err->message : "unknown");
	(void)data;
	g_main_loop_quit(loop);
}

static FpImage *make_image(const char *path, int scale, int invert, int hp, int bin)
{
	uint8_t raw[64 * 64];
	FpImage *img;
	const guchar *buf;
	gsize len = 0;
	guchar *out;
	guint w, h, x, y;
	FILE *f;

	f = fopen(path, "rb");
	if (!f) {
		perror(path);
		return NULL;
	}
	if (fread(raw, 1, sizeof(raw), f) != sizeof(raw)) {
		fprintf(stderr, "%s: short read\n", path);
		fclose(f);
		return NULL;
	}
	fclose(f);

	if (hp) {
		int bx, by, xx, yy, r, idx;
		double b1[64 * 64], b4[64 * 64], mn = 1e9, mx = -1e9;

		for (r = 0; r < 2; r++) {
			int rad = r ? 4 : 1;
			double *dst = r ? b4 : b1;

			for (by = 0; by < 64; by++) {
				for (bx = 0; bx < 64; bx++) {
					double sum = 0;
					int cnt = 0;

					for (yy = by - rad; yy <= by + rad; yy++)
						for (xx = bx - rad; xx <= bx + rad; xx++) {
							if (xx < 0 || yy < 0 || xx >= 64 || yy >= 64)
								continue;
							sum += raw[yy * 64 + xx];
							cnt++;
						}
					dst[by * 64 + bx] = sum / cnt;
				}
			}
		}
		for (idx = 0; idx < 64 * 64; idx++) {
			double v = b1[idx] - b4[idx];

			if (v < mn) mn = v;
			if (v > mx) mx = v;
		}
		for (idx = 0; idx < 64 * 64; idx++) {
			double v = (b1[idx] - b4[idx] - mn) / (mx - mn + 1e-9);

			raw[idx] = (uint8_t)(v * 255.0 + 0.5);
		}
	}
	if (bin) {
		int idx, sum = 0;

		for (idx = 0; idx < 64 * 64; idx++)
			sum += raw[idx];
		for (idx = 0; idx < 64 * 64; idx++)
			raw[idx] = raw[idx] >= sum / (64 * 64) ? 255 : 0;
	}

	w = 64 * scale;
	h = 64 * scale;
	img = fp_image_new(w, h);
	buf = fp_image_get_data(img, &len);
	if (!buf || len < w * h) {
		fprintf(stderr, "fp_image_get_data failed\n");
		return NULL;
	}
	out = (guchar *)buf;
	for (y = 0; y < h; y++) {
		double sy = (y + 0.5) / scale - 0.5;
		int y0 = (int)floor(sy), y1 = y0 + 1;
		double fy = sy - y0;

		if (y0 < 0) { y0 = 0; y1 = 0; fy = 0; }
		if (y1 > 63) { y1 = 63; y0 = 63; fy = 0; }
		for (x = 0; x < w; x++) {
			double sx = (x + 0.5) / scale - 0.5;
			int x0 = (int)floor(sx), x1 = x0 + 1;
			double fx = sx - x0, v;

			if (x0 < 0) { x0 = 0; x1 = 0; fx = 0; }
			if (x1 > 63) { x1 = 63; x0 = 63; fx = 0; }
			v = raw[y0 * 64 + x0] * (1 - fx) * (1 - fy) +
			    raw[y0 * 64 + x1] * fx * (1 - fy) +
			    raw[y1 * 64 + x0] * (1 - fx) * fy +
			    raw[y1 * 64 + x1] * fx * fy;
			out[y * w + x] = invert ? 255 - (uint8_t)(v + 0.5)
						: (uint8_t)(v + 0.5);
		}
	}
	/* ~6.4 px/mm on the sensor; keep the physical scale after upscaling */
	((struct fp_image_layout *)img)->ppmm = 6.4 * scale;

	loop = g_main_loop_new(NULL, FALSE);
	detect_ok = FALSE;
	fp_image_detect_minutiae(img, NULL, detect_cb, NULL);
	g_main_loop_run(loop);
	g_main_loop_unref(loop);
	if (!detect_ok) {
		g_object_unref(img);
		return NULL;
	}
	return img;
}

static FpPrint *make_print(const char *path, int scale, int invert, int hp, int bin)
{
	FpImage *img = make_image(path, scale, invert, hp, bin);
	FpPrint *print;
	GError *err = NULL;
	GPtrArray *minutiae;

	if (!img)
		return NULL;
	minutiae = fp_image_get_minutiae(img);
	printf("%s: %u minutiae (scale %d%s)\n", path,
	       minutiae ? minutiae->len : 0, scale, invert ? ", inverted" : "");

	print = g_object_new(FP_TYPE_PRINT, "driver", "fp-nbis", "device-id", "test", NULL);
	fpi_print_set_type(print, FPI_PRINT_NBIS);
	if (!fpi_print_add_from_image(print, img, &err)) {
		fprintf(stderr, "%s: add_from_image: %s\n", path,
			err ? err->message : "unknown");
		g_object_unref(img);
		g_object_unref(print);
		return NULL;
	}
	g_object_unref(img);
	return print;
}

static int bz3_score(FpPrint *a, FpPrint *b)
{
	int lo = 1, hi = 100, best = 0;

	/* fpi_print_bz3_match() succeeds when score >= threshold; find the
	 * largest successful threshold, i.e. the bozorth3 score. */
	while (lo <= hi) {
		int mid = (lo + hi) / 2;
		GError *err = NULL;
		FpiMatchResult r = fpi_print_bz3_match(a, b, mid, &err);

		if (r == FPI_MATCH_SUCCESS) {
			best = mid;
			lo = mid + 1;
		} else if (r == FPI_MATCH_FAIL) {
			hi = mid - 1;
		} else {
			fprintf(stderr, "bz3 error: %s\n",
				err ? err->message : "unknown");
			break;
		}
	}
	return best;
}

int main(int argc, char **argv)
{
	int scale = 3, invert = 0, hp = 0, bin = 0, argi = 1;
	FpPrint *a, *b;
	int score;

	while (argi < argc && !strncmp(argv[argi], "--", 2)) {
		if (!strcmp(argv[argi], "--scale")) {
			scale = atoi(argv[++argi]);
		} else if (!strcmp(argv[argi], "--invert")) {
			invert = 1;
		} else if (!strcmp(argv[argi], "--hp")) {
			hp = 1;
		} else if (!strcmp(argv[argi], "--bin")) {
			bin = 1;
		} else {
			fprintf(stderr, "unknown option %s\n", argv[argi]);
			return 2;
		}
		argi++;
	}
	if (argc - argi != 2) {
		fprintf(stderr, "usage: %s [--scale N] [--invert] a.raw b.raw\n",
			argv[0]);
		return 2;
	}

	a = make_print(argv[argi], scale, invert, hp, bin);
	b = make_print(argv[argi + 1], scale, invert, hp, bin);
	if (!a || !b)
		return 1;
	score = bz3_score(a, b);
	printf("bozorth3 score = %d\n", score);

	g_object_unref(a);
	g_object_unref(b);
	return 0;
}
