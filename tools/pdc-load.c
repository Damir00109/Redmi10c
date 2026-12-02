/*
 * pdc-load.c — minimal QMI PDC "Load Config" client for debugging.
 *
 * qmicli 1.38 crashes before sending (g_free on a GMappedFile buffer), and it
 * hardcodes 1 KiB chunks + software type.  This tool lets us vary the config
 * type and chunk size and prints the exact modem error.
 *
 * Build (aarch64):
 *   PKG_CONFIG_LIBDIR=/usr/lib/aarch64-linux-gnu/pkgconfig \
 *   aarch64-linux-gnu-gcc -O2 -o pdc-load tools/pdc-load.c \
 *     $(pkg-config --cflags --libs qmi-glib qrtr-glib glib-2.0 gio-2.0)
 *
 * Usage: pdc-load [--type platform|software] [--chunk N] <mcfg_sw.mbn>
 */
#include <libqmi-glib.h>
#include <libqrtr-glib.h>
#include <glib.h>
#include <stdio.h>
#include <string.h>

typedef struct {
	QmiDevice     *dev;
	QmiClientPdc  *client;
	GArray        *data;
	GArray        *sha1;
	gsize          off;
	guint          token;
	guint          type;
	gsize          chunk;
	gboolean       done;
} Ctx;

static GMainLoop *loop;
static Ctx ctx;

static void load_ready (QmiClientPdc *client, GAsyncResult *res, gpointer user_data);

static gboolean
send_chunk (Ctx *c)
{
	GError *error = NULL;
	g_autoptr(QmiMessagePdcLoadConfigInput) input = NULL;
	g_autoptr(GArray) chunk = NULL;
	gsize n;

	if (c->off >= c->data->len) {
		g_printerr ("nothing left to send\n");
		g_main_loop_quit (loop);
		return FALSE;
	}

	n = MIN (c->chunk, c->data->len - c->off);
	chunk = g_array_sized_new (FALSE, FALSE, 1, n);
	g_array_append_vals (chunk, &g_array_index (c->data, guint8, c->off), n);

	input = qmi_message_pdc_load_config_input_new ();
	if (!qmi_message_pdc_load_config_input_set_token (input, c->token++, &error)) {
		g_printerr ("set token: %s\n", error->message);
		g_main_loop_quit (loop);
		return FALSE;
	}
	if (!qmi_message_pdc_load_config_input_set_config_chunk (
			input, c->type, c->sha1, c->data->len, chunk, &error)) {
		g_printerr ("set chunk: %s\n", error->message);
		g_main_loop_quit (loop);
		return FALSE;
	}

	g_printerr ("-> chunk off=%zu len=%zu total=%u type=%u id=%02x%02x...\n",
		    c->off, n, c->data->len, c->type,
		    g_array_index (c->sha1, guint8, 0),
		    g_array_index (c->sha1, guint8, 1));

	c->off += n;
	qmi_client_pdc_load_config (c->client, input, 10, NULL,
				    (GAsyncReadyCallback)load_ready, c);
	return TRUE;
}

static void
load_indication (QmiClientPdc *client,
		 QmiIndicationPdcLoadConfigOutput *output,
		 gpointer user_data)
{
	Ctx *c = user_data;
	GError *error = NULL;
	guint16 code = 0;
	guint32 remaining = 0;
	gboolean frame_reset = FALSE;

	if (!qmi_indication_pdc_load_config_output_get_indication_result (output, &code, &error)) {
		g_printerr ("no indication result: %s\n", error ? error->message : "?");
		g_main_loop_quit (loop);
		return;
	}
	if (code != 0) {
		g_printerr ("modem error %u: %s\n", code,
			    qmi_protocol_error_get_string ((QmiProtocolError) code));
		g_main_loop_quit (loop);
		return;
	}
	qmi_indication_pdc_load_config_output_get_frame_reset (output, &frame_reset, NULL);
	if (frame_reset) {
		g_printerr ("modem requested frame reset\n");
		g_main_loop_quit (loop);
		return;
	}
	if (!qmi_indication_pdc_load_config_output_get_remaining_size (output, &remaining, &error)) {
		g_printerr ("no remaining size: %s\n", error ? error->message : "?");
		g_main_loop_quit (loop);
		return;
	}
	g_printerr ("<- ack, remaining=%u\n", remaining);
	if (remaining == 0) {
		c->done = TRUE;
		g_main_loop_quit (loop);
		return;
	}
	send_chunk (c);
}

static void
load_ready (QmiClientPdc *client, GAsyncResult *res, gpointer user_data)
{
	Ctx *c = user_data;
	GError *error = NULL;
	g_autoptr(QmiMessagePdcLoadConfigOutput) output = NULL;

	output = qmi_client_pdc_load_config_finish (client, res, &error);
	if (!output) {
		g_printerr ("load finish: %s\n", error->message);
		g_main_loop_quit (loop);
		return;
	}
	if (!qmi_message_pdc_load_config_output_get_result (output, &error)) {
		g_printerr ("reply error: %s\n", error->message);
		g_main_loop_quit (loop);
		return;
	}
	/* wait for the indication */
	(void)c;
}

static void
client_ready (QmiDevice *dev, GAsyncResult *res, gpointer user_data)
{
	Ctx *c = user_data;
	GError *error = NULL;

	{
		QmiClient *client = qmi_device_allocate_client_finish (dev, res, &error);
		if (!client) {
			g_printerr ("pdc client: %s\n", error->message);
			g_main_loop_quit (loop);
			return;
		}
		c->client = QMI_CLIENT_PDC (client);
	}
	g_signal_connect (c->client, "load-config", G_CALLBACK (load_indication), c);
	send_chunk (c);
}

static void
device_ready (QmiDevice *dev, GAsyncResult *res, gpointer user_data)
{
	Ctx *c = user_data;
	GError *error = NULL;

	if (!qmi_device_open_finish (dev, res, &error)) {
		g_printerr ("device open: %s\n", error->message);
		g_main_loop_quit (loop);
		return;
	}
	qmi_device_allocate_client (dev, QMI_SERVICE_PDC, QMI_CID_NONE, 10, NULL, (GAsyncReadyCallback)client_ready, c);
}

static void
dev_created (QmiDevice *dev, GAsyncResult *res, gpointer user_data)
{
	Ctx *c = user_data;
	GError *error = NULL;

	c->dev = qmi_device_new_from_node_finish (res, &error);
	if (!c->dev) {
		g_printerr ("device new: %s\n", error->message);
		g_main_loop_quit (loop);
		return;
	}
	g_printerr ("device %s\n", qmi_device_get_path_display (c->dev));
	qmi_device_open (c->dev, QMI_DEVICE_OPEN_FLAGS_EXPECT_INDICATIONS, 10, NULL,
			 (GAsyncReadyCallback)device_ready, c);
}

static void
bus_ready (QrtrBus *bus, GAsyncResult *res, gpointer user_data)
{
	Ctx *c = user_data;
	GError *error = NULL;
	QrtrNode *node;

	if (!qrtr_bus_new_finish (res, &error)) {
		g_printerr ("qrtr bus: %s\n", error->message);
		g_main_loop_quit (loop);
		return;
	}
	node = qrtr_bus_peek_node (bus, 0);
	if (!node) {
		g_printerr ("no qrtr node 0\n");
		g_main_loop_quit (loop);
		return;
	}
	qmi_device_new_from_node (node, NULL, (GAsyncReadyCallback)dev_created, c);
}

int
main (int argc, char **argv)
{
	GError *error = NULL;
	gchar *contents = NULL;
	gsize len = 0;
	GChecksum *sum;
	gsize digest_len = 20;
	const char *path = NULL;
	int i;

	ctx.type = QMI_PDC_CONFIGURATION_TYPE_SOFTWARE;
	ctx.chunk = 1024;

	for (i = 1; i < argc; i++) {
		if (!strcmp (argv[i], "--type") && i + 1 < argc) {
			const char *t = argv[++i];
			if (!strcmp (t, "platform"))
				ctx.type = QMI_PDC_CONFIGURATION_TYPE_PLATFORM;
			else
				ctx.type = QMI_PDC_CONFIGURATION_TYPE_SOFTWARE;
		} else if (!strcmp (argv[i], "--type-raw") && i + 1 < argc) {
			ctx.type = strtoul (argv[++i], NULL, 0);
		} else if (!strcmp (argv[i], "--chunk") && i + 1 < argc) {
			ctx.chunk = strtoul (argv[++i], NULL, 0);
			if (ctx.chunk == 0)
				ctx.chunk = 1024;
		} else {
			path = argv[i];
		}
	}
	if (!path) {
		g_printerr ("usage: %s [--type platform|software] [--chunk N] <file>\n", argv[0]);
		return 2;
	}
	/* not g_file_get_contents: we need bytes; fine here (no mmap) */
	if (!g_file_get_contents (path, &contents, &len, &error)) {
		g_printerr ("read %s: %s\n", path, error->message);
		return 1;
	}

	ctx.data = g_array_sized_new (FALSE, FALSE, 1, len);
	g_array_append_vals (ctx.data, contents, len);
	g_free (contents);

	sum = g_checksum_new (G_CHECKSUM_SHA1);
	g_checksum_update (sum, (const guchar *) ctx.data->data, ctx.data->len);
	ctx.sha1 = g_array_sized_new (FALSE, FALSE, 1, digest_len);
	g_array_set_size (ctx.sha1, digest_len);
	g_checksum_get_digest (sum, &g_array_index (ctx.sha1, guint8, 0), &digest_len);
	g_checksum_free (sum);

	g_printerr ("file %s, %u bytes, chunk=%zu, type=%u\n",
		    path, ctx.data->len, ctx.chunk, ctx.type);

	loop = g_main_loop_new (NULL, FALSE);
	qrtr_bus_new (1000, NULL, (GAsyncReadyCallback)bus_ready, &ctx);
	g_main_loop_run (loop);

	return ctx.done ? 0 : 1;
}
