/* ssc-probe.c — discover an SSC sensor by data type.
 *
 * Usage: ssc-probe <data-type> [timeout-seconds]
 *
 * Prints the sensor properties (name/vendor/UID/availability) and whether it
 * can be opened.  Used to identify vendor sensors that libssc's typed classes
 * do not cover (e.g. the ADUX1050 SAR sensor).
 */
#include <glib.h>
#include <libssc.h>
#include <stdio.h>
#include <string.h>

static GMainLoop *loop;
static int timeout_sec = 10;

static gboolean
on_timeout (gpointer data)
{
	g_printerr ("timeout\n");
	g_main_loop_quit (loop);
	return G_SOURCE_REMOVE;
}

static void
on_close (GObject *src, GAsyncResult *res, gpointer user_data)
{
	GError *err = NULL;
	if (!ssc_sensor_close_finish (SSC_SENSOR (src), res, &err))
		g_printerr ("close: %s\n", err ? err->message : "?");
	g_main_loop_quit (loop);
}

static void
on_open (GObject *src, GAsyncResult *res, gpointer user_data)
{
	GError *err = NULL;
	if (!ssc_sensor_open_finish (SSC_SENSOR (src), res, &err)) {
		printf ("OPEN FAILED: %s\n", err ? err->message : "?");
		g_main_loop_quit (loop);
		return;
	}
	printf ("OPEN OK\n");
	ssc_sensor_close (SSC_SENSOR (src), NULL, on_close, NULL);
}

static void
on_new (GObject *src, GAsyncResult *res, gpointer user_data)
{
	GError *err = NULL;
	SSCSensor *s = ssc_sensor_new_finish (res, &err);
	gchar *name = NULL, *vendor = NULL, *dt = NULL, *avail = NULL, *rate = NULL;
	guint64 lo = 0, hi = 0;

	if (!s) {
		printf ("NOT FOUND: %s\n", err ? err->message : "?");
		g_main_loop_quit (loop);
		return;
	}
	g_object_get (s, "name", &name, "vendor", &vendor, "data-type", &dt,
		      "available", &avail, "sample-rate", &rate,
		      "uid-low", &lo, "uid-high", &hi, NULL);
	printf ("FOUND data_type=%s name=%s vendor=%s uid=%016lx%016lx available=%s rate=%s\n",
		dt ? dt : "?", name ? name : "?", vendor ? vendor : "?",
		(unsigned long) hi, (unsigned long) lo,
		avail ? avail : "?", rate ? rate : "?");
	ssc_sensor_open (s, NULL, on_open, NULL);
}

int
main (int argc, char **argv)
{
	if (argc < 2) {
		fprintf (stderr, "usage: %s <data-type> [timeout]\n", argv[0]);
		return 2;
	}
	if (argc > 2)
		timeout_sec = atoi (argv[2]);

	loop = g_main_loop_new (NULL, FALSE);
	g_timeout_add_seconds (timeout_sec, on_timeout, NULL);
	ssc_sensor_new (argv[1], NULL, on_new, NULL);
	g_main_loop_run (loop);
	return 0;
}
