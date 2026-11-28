/* page_porting.c — export settings to a file; import from a file or https URL
 * with a review list of every change before anything is applied */
#include <string.h>
#include <libsoup/soup.h>
#include "ui.h"
#include "porting.h"

static GtkWidget *review_list, *review_box, *url_entry, *url_error;
static GPtrArray *pending;  /* LsChange* awaiting review */

/* ---------- export ---------- */

static void
export_done(GObject *src, GAsyncResult *res, gpointer data)
{
	LsUi *ui = data;
	gboolean partial = GPOINTER_TO_INT(g_object_get_data(src, "partial"));
	g_autoptr(GFile) f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
	g_autoptr(GError) err = NULL;
	g_autofree char *path = f ? g_file_get_path(f) : NULL;

	if (!path)
		return;
	if (!ls_export(ui->s, path, partial, &err))
		ui_message(ui, "Export failed", err->message);
	else
		ui_message(ui, "Exported", path);
}

static void
on_export(GtkButton *b, LsUi *ui)
{
	gboolean partial = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "partial"));
	GtkFileDialog *d = gtk_file_dialog_new();
	gtk_file_dialog_set_title(d, partial ? "Export keybinds and apps" : "Export all settings");
	gtk_file_dialog_set_initial_name(d, partial ? "lattice-keybinds.conf" : "lattice.conf");
	g_object_set_data(G_OBJECT(d), "partial", GINT_TO_POINTER(partial));
	gtk_file_dialog_save(d, GTK_WINDOW(ui->win), NULL, export_done, ui);
	g_object_unref(d);
}

/* ---------- import review ---------- */

static void
on_toggle(GtkCheckButton *cb, gpointer data)
{
	LsChange *c = data;
	c->accepted = gtk_check_button_get_active(cb);
}

static void
show_review(LsUi *ui, GKeyFile *kf)
{
	g_clear_pointer(&pending, g_ptr_array_unref);
	pending = ls_import_diff(ui->s, kf);
	gtk_list_box_remove_all(GTK_LIST_BOX(review_list));
	if (!pending->len) {
		ui_message(ui, "Nothing to import", "That file matches your current settings.");
		gtk_widget_set_visible(review_box, FALSE);
		return;
	}
	for (guint i = 0; i < pending->len; i++) {
		LsChange *c = g_ptr_array_index(pending, i);
		const char *kind = c->kind == LS_CHANGE_ADDED ? "add" : c->kind == LS_CHANGE_CHANGED ? "change" : "remove";
		g_autofree char *text = c->kind == LS_CHANGE_CHANGED
			? g_strdup_printf("[%s] %s:  %s  →  %s", c->section, c->key, c->old_value, c->new_value)
			: g_strdup_printf("[%s] %s = %s", c->section, c->key,
				c->kind == LS_CHANGE_ADDED ? c->new_value : c->old_value);
		GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		GtkWidget *cb = gtk_check_button_new();
		GtkWidget *k = gtk_label_new(kind), *l = gtk_label_new(text);

		gtk_check_button_set_active(GTK_CHECK_BUTTON(cb), c->accepted);
		g_signal_connect(cb, "toggled", G_CALLBACK(on_toggle), c);
		gtk_widget_set_size_request(k, 60, -1);
		gtk_widget_add_css_class(k, c->kind == LS_CHANGE_ADDED ? "ls-added"
			: c->kind == LS_CHANGE_CHANGED ? "ls-changed" : "ls-removed");
		gtk_label_set_xalign(GTK_LABEL(l), 0);
		gtk_label_set_selectable(GTK_LABEL(l), TRUE);
		gtk_label_set_wrap(GTK_LABEL(l), TRUE);
		gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
		gtk_widget_add_css_class(l, "ls-mono");
		gtk_widget_set_hexpand(l, TRUE);
		gtk_box_append(GTK_BOX(row), cb);
		gtk_box_append(GTK_BOX(row), k);
		gtk_box_append(GTK_BOX(row), l);
		gtk_list_box_append(GTK_LIST_BOX(review_list), row);
	}
	gtk_widget_set_visible(review_box, TRUE);
}

static void
import_bytes(LsUi *ui, const char *data, gsize len, const char *from)
{
	g_autoptr(GKeyFile) kf = g_key_file_new();
	g_autoptr(GError) err = NULL;

	if (!g_key_file_load_from_data(kf, data, len, G_KEY_FILE_NONE, &err)) {
		g_autofree char *m = g_strdup_printf("%s is not a lattice settings file: %s", from, err->message);
		ui_message(ui, "Cannot import", m);
		return;
	}
	if (!g_key_file_has_group(kf, "keybinds") && !g_key_file_has_group(kf, "apps")
	    && !g_key_file_has_group(kf, "appearance") && !g_key_file_has_group(kf, "input")) {
		ui_message(ui, "Cannot import", "The file has no [keybinds], [apps], [appearance] or [input] section.");
		return;
	}
	show_review(ui, kf);
}

static void
open_done(GObject *src, GAsyncResult *res, gpointer data)
{
	LsUi *ui = data;
	g_autoptr(GFile) f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
	g_autofree char *text = NULL, *path = NULL;
	gsize len;
	g_autoptr(GError) err = NULL;

	if (!f)
		return;
	path = g_file_get_path(f);
	if (!g_file_load_contents(f, NULL, &text, &len, NULL, &err)) {
		ui_message(ui, "Cannot read file", err->message);
		return;
	}
	import_bytes(ui, text, len, path);
}

static void
on_import_file(GtkButton *b, LsUi *ui)
{
	GtkFileDialog *d = gtk_file_dialog_new();
	gtk_file_dialog_set_title(d, "Import lattice settings");
	gtk_file_dialog_open(d, GTK_WINDOW(ui->win), NULL, open_done, ui);
	g_object_unref(d);
}

typedef struct { LsUi *ui; char *url; } FetchCtx;

static void
fetched(GBytes *body, GError *err, gpointer data)
{
	FetchCtx *c = data;
	if (err) {
		gtk_label_set_text(GTK_LABEL(url_error), err->message);
	} else {
		gsize len;
		const char *d = g_bytes_get_data(body, &len);
		gtk_label_set_text(GTK_LABEL(url_error), "");
		import_bytes(c->ui, d, len, c->url);
	}
	g_free(c->url);
	g_free(c);
}

static void
on_import_url(GtkButton *b, LsUi *ui)
{
	const char *url = gtk_editable_get_text(GTK_EDITABLE(url_entry));
	FetchCtx *c;

	if (!g_str_has_prefix(url, "https://")) {
		gtk_label_set_text(GTK_LABEL(url_error), "Only https:// links can be imported.");
		return;
	}
	gtk_label_set_text(GTK_LABEL(url_error), "Downloading…");
	c = g_new0(FetchCtx, 1);
	c->ui = ui;
	c->url = g_strdup(url);
	ls_fetch_https(url, fetched, c);
}

static void
on_apply_selected(GtkButton *b, LsUi *ui)
{
	guint n = 0;
	if (!pending)
		return;
	for (guint i = 0; i < pending->len; i++)
		n += ((LsChange *)g_ptr_array_index(pending, i))->accepted;
	ls_import_apply(ui->s, pending);
	g_clear_pointer(&pending, g_ptr_array_unref);
	gtk_widget_set_visible(review_box, FALSE);
	ui_refresh_all(ui);
	if (n)
		ui_mark_dirty(ui);
	g_autofree char *m = g_strdup_printf("%u change%s added to your settings. Press Apply to use them.", n, n == 1 ? "" : "s");
	ui_message(ui, "Imported", m);
}

static void
on_discard(GtkButton *b, LsUi *ui)
{
	g_clear_pointer(&pending, g_ptr_array_unref);
	gtk_widget_set_visible(review_box, FALSE);
}

GtkWidget *
page_porting_new(LsUi *ui)
{
	GtkWidget *page = ui_page_box("Import / Export",
		"Move your setup to another machine, or try someone else's keybinds. "
		"Imports never run anything: you see every change and pick what to keep.");
	GtkWidget *ex = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *e_all = gtk_button_new_with_label("Export all settings…");
	GtkWidget *e_part = gtk_button_new_with_label("Export keybinds + apps…");
	GtkWidget *im = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *i_file = gtk_button_new_with_label("Import file…");
	GtkWidget *i_url = gtk_button_new_with_label("Import link");
	GtkWidget *sc = gtk_scrolled_window_new();
	GtkWidget *rb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *apply = gtk_button_new_with_label("Apply selected");
	GtkWidget *discard = gtk_button_new_with_label("Discard");
	GtkWidget *rl = gtk_label_new("Review the changes. Ticked ones are kept; removals start unticked.");

	g_object_set_data(G_OBJECT(e_part), "partial", GINT_TO_POINTER(1));
	g_signal_connect(e_all, "clicked", G_CALLBACK(on_export), ui);
	g_signal_connect(e_part, "clicked", G_CALLBACK(on_export), ui);
	gtk_box_append(GTK_BOX(ex), e_all);
	gtk_box_append(GTK_BOX(ex), e_part);

	url_entry = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(url_entry), "https://raw.githubusercontent.com/…/lattice.conf");
	gtk_widget_set_hexpand(url_entry, TRUE);
	url_error = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(url_error), 0);
	gtk_widget_add_css_class(url_error, "ls-muted");
	g_signal_connect(i_file, "clicked", G_CALLBACK(on_import_file), ui);
	g_signal_connect(i_url, "clicked", G_CALLBACK(on_import_url), ui);
	g_signal_connect(url_entry, "activate", G_CALLBACK(on_import_url), ui);
	gtk_box_append(GTK_BOX(im), i_file);
	gtk_box_append(GTK_BOX(im), url_entry);
	gtk_box_append(GTK_BOX(im), i_url);

	review_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(review_list), GTK_SELECTION_NONE);
	gtk_widget_add_css_class(review_list, "ls-card");
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), review_list);
	gtk_widget_set_vexpand(sc, TRUE);
	gtk_widget_add_css_class(apply, "suggested-action");
	g_signal_connect(apply, "clicked", G_CALLBACK(on_apply_selected), ui);
	g_signal_connect(discard, "clicked", G_CALLBACK(on_discard), ui);
	gtk_widget_set_halign(rb, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(rb), discard);
	gtk_box_append(GTK_BOX(rb), apply);
	review_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_label_set_xalign(GTK_LABEL(rl), 0);
	gtk_box_append(GTK_BOX(review_box), rl);
	gtk_box_append(GTK_BOX(review_box), sc);
	gtk_box_append(GTK_BOX(review_box), rb);
	gtk_widget_set_vexpand(review_box, TRUE);
	gtk_widget_set_visible(review_box, FALSE);

	gtk_box_append(GTK_BOX(page), gtk_label_new(NULL));
	gtk_box_append(GTK_BOX(page), ex);
	gtk_box_append(GTK_BOX(page), im);
	gtk_box_append(GTK_BOX(page), url_error);
	gtk_box_append(GTK_BOX(page), review_box);
	return page;
}

/* ---------- https fetch (libsoup3) ---------- */

typedef struct { LsFetchCb cb; gpointer data; SoupSession *session; SoupMessage *msg; } Fetch;

static void
fetch_done(GObject *src, GAsyncResult *res, gpointer data)
{
	Fetch *f = data;
	g_autoptr(GError) err = NULL;
	GBytes *body = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);
	guint status = soup_message_get_status(f->msg);

	if (!err && (status < 200 || status >= 300))
		err = g_error_new(G_IO_ERROR, G_IO_ERROR_FAILED, "Download failed (HTTP %u)", status);
	else if (!err && g_bytes_get_size(body) > 1024 * 1024)
		err = g_error_new(G_IO_ERROR, G_IO_ERROR_FAILED, "File is too large for a settings file");
	f->cb(err ? NULL : body, err, f->data);
	if (body)
		g_bytes_unref(body);
	g_object_unref(f->msg);
	g_object_unref(f->session);
	g_free(f);
}

void
ls_fetch_https(const char *url, LsFetchCb cb, gpointer data)
{
	Fetch *f = g_new0(Fetch, 1);
	f->cb = cb;
	f->data = data;
	f->session = soup_session_new_with_options("timeout", 20, "user-agent", "lattice-settings", NULL);
	f->msg = soup_message_new("GET", url);
	if (!f->msg) {
		g_autoptr(GError) e = g_error_new(G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Not a valid link");
		g_object_unref(f->session);
		g_free(f);
		cb(NULL, e, data);
		return;
	}
	soup_session_send_and_read_async(f->session, f->msg, G_PRIORITY_DEFAULT, NULL, fetch_done, f);
}
