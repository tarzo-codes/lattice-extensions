/* main.c — lattice-settings: window, sidebar, Apply */
#include "ui.h"
#include "apply.h"

const char ls_style_css[] =
	"window, .ls-page { background: #10151f; color: #e3e7f1; }\n"
	"headerbar { background: #090c13; color: #e3e7f1; box-shadow: none; border-bottom: 1px solid #2b3448; }\n"
	"stacksidebar, stacksidebar list { background: #090c13; }\n"
	"stacksidebar row { padding: 10px 16px; color: #a3acc2; }\n"
	"stacksidebar row:selected { background: #163a33; color: #3ddbb5; }\n"
	".ls-title { font-size: 20px; font-weight: 700; }\n"
	".ls-subtitle { color: #a3acc2; }\n"
	".ls-card { background: #1a2130; border: 1px solid #2b3448; border-radius: 12px; }\n"
	".ls-card row { padding: 6px 10px; border-bottom: 1px solid #141a26; }\n"
	".ls-card row:hover { background: #232c3e; }\n"
	"list { background: transparent; }\n"
	".ls-combo { font-family: 'JetBrainsMono Nerd Font', monospace; background: #163a33; color: #3ddbb5;"
	"  border-radius: 6px; padding: 2px 8px; }\n"
	".ls-mono { font-family: 'JetBrainsMono Nerd Font', monospace; }\n"
	".ls-muted { color: #69738c; }\n"
	".ls-error { color: #ff6b8b; }\n"
	".ls-added { color: #8fdc7a; } .ls-changed { color: #f2cd7c; } .ls-removed { color: #ff6b8b; }\n"
	"button.suggested-action { background: #3ddbb5; color: #06201a; font-weight: 700; }\n"
	"button.suggested-action:disabled { background: #1a2130; color: #69738c; }\n"
	"entry, spinbutton { background: #0c1019; color: #e3e7f1; border: 1px solid #2b3448; }\n"
	"grid.ls-card { padding-bottom: 12px; }\n";

void
ui_mark_dirty(LsUi *ui)
{
	if (ui->refreshing)
		return;
	gtk_widget_set_sensitive(ui->apply_btn, TRUE);
}

void
ui_refresh_all(LsUi *ui)
{
	page_keybinds_refresh(ui);
	page_apps_refresh(ui);
	page_appearance_refresh(ui);
	page_gestures_refresh(ui);
}

void
ui_message(LsUi *ui, const char *title, const char *detail)
{
	GtkAlertDialog *d = gtk_alert_dialog_new("%s", title);
	if (detail)
		gtk_alert_dialog_set_detail(d, detail);
	gtk_alert_dialog_show(d, GTK_WINDOW(ui->win));
	g_object_unref(d);
}

GtkWidget *
ui_page_box(const char *title, const char *subtitle)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	GtkWidget *t = gtk_label_new(title), *s = gtk_label_new(subtitle);

	gtk_widget_add_css_class(box, "ls-page");
	gtk_widget_set_margin_start(box, 24);
	gtk_widget_set_margin_end(box, 24);
	gtk_widget_set_margin_top(box, 20);
	gtk_widget_set_margin_bottom(box, 20);
	gtk_label_set_xalign(GTK_LABEL(t), 0);
	gtk_label_set_xalign(GTK_LABEL(s), 0);
	gtk_label_set_wrap(GTK_LABEL(s), TRUE);
	gtk_widget_add_css_class(t, "ls-title");
	gtk_widget_add_css_class(s, "ls-subtitle");
	gtk_box_append(GTK_BOX(box), t);
	gtk_box_append(GTK_BOX(box), s);
	return box;
}

/* ---- Apply ---- */

typedef struct { LsUi *ui; GtkWidget *spinner_dialog; } ApplyCtx;

static void
show_log_dialog(LsUi *ui, const char *title, const char *msg, const char *log)
{
	GtkWidget *w = gtk_window_new();
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	GtkWidget *l = gtk_label_new(msg);
	GtkWidget *exp = gtk_expander_new("Build log");
	GtkWidget *sc = gtk_scrolled_window_new();
	GtkWidget *tv = gtk_text_view_new();

	gtk_window_set_title(GTK_WINDOW(w), title);
	gtk_window_set_transient_for(GTK_WINDOW(w), GTK_WINDOW(ui->win));
	gtk_window_set_modal(GTK_WINDOW(w), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(w), 640, 200);
	gtk_widget_set_margin_start(box, 18); gtk_widget_set_margin_end(box, 18);
	gtk_widget_set_margin_top(box, 18); gtk_widget_set_margin_bottom(box, 18);
	gtk_label_set_wrap(GTK_LABEL(l), TRUE);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
	gtk_widget_add_css_class(tv, "ls-mono");
	gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), log ? log : "", -1);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), tv);
	gtk_widget_set_size_request(sc, -1, 260);
	gtk_expander_set_child(GTK_EXPANDER(exp), sc);
	gtk_box_append(GTK_BOX(box), l);
	gtk_box_append(GTK_BOX(box), exp);
	gtk_window_set_child(GTK_WINDOW(w), box);
	gtk_window_present(GTK_WINDOW(w));
}

static void
apply_done(GObject *src, GAsyncResult *res, gpointer data)
{
	ApplyCtx *c = data;
	g_autofree char *log = NULL;
	g_autoptr(GError) err = NULL;
	gboolean ok = ls_apply_finish(res, &log, &err);

	gtk_window_destroy(GTK_WINDOW(c->spinner_dialog));
	if (ok) {
		gtk_widget_set_sensitive(c->ui->apply_btn, FALSE);
		show_log_dialog(c->ui, "Saved", "Saved and rebuilt lattice. Log out and back in to apply.", log);
	} else {
		show_log_dialog(c->ui, "Apply failed", err->message, log);
	}
	g_free(c);
}

static void
start_apply(LsUi *ui)
{
	g_autoptr(GError) err = NULL;
	ApplyCtx *c = g_new0(ApplyCtx, 1);
	GtkWidget *w = gtk_window_new(), *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	GtkWidget *sp = gtk_spinner_new();

	if (!ls_settings_save(ui->s, ui->conf_path, &err)) {
		ui_message(ui, "Could not save lattice.conf", err->message);
		g_free(c);
		return;
	}
	gtk_spinner_start(GTK_SPINNER(sp));
	gtk_box_append(GTK_BOX(box), sp);
	gtk_box_append(GTK_BOX(box), gtk_label_new("Rebuilding lattice…"));
	gtk_widget_set_margin_start(box, 24); gtk_widget_set_margin_end(box, 24);
	gtk_widget_set_margin_top(box, 24); gtk_widget_set_margin_bottom(box, 24);
	gtk_window_set_child(GTK_WINDOW(w), box);
	gtk_window_set_transient_for(GTK_WINDOW(w), GTK_WINDOW(ui->win));
	gtk_window_set_modal(GTK_WINDOW(w), TRUE);
	gtk_window_set_deletable(GTK_WINDOW(w), FALSE);
	gtk_window_present(GTK_WINDOW(w));
	c->ui = ui;
	c->spinner_dialog = w;
	ls_apply_async(ui->s, NULL, apply_done, c);
}

static void
overwrite_answered(GObject *src, GAsyncResult *res, gpointer data)
{
	LsUi *ui = data;
	int b = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(src), res, NULL);
	if (b == 1)
		start_apply(ui);
}

static void
on_apply(GtkButton *btn, LsUi *ui)
{
	g_autoptr(GPtrArray) msgs = ls_settings_validate(ui->s);
	g_autofree char *src = ls_source_dir(ui->s);
	g_autofree char *cfg = g_build_filename(src, "config.h", NULL);
	g_autofree char *text = NULL;
	g_autofree char *hp = ls_state_hash_path();

	if (msgs->len) {
		GString *d = g_string_new(NULL);
		for (guint i = 0; i < msgs->len; i++)
			g_string_append_printf(d, "• %s\n", (char *)g_ptr_array_index(msgs, i));
		ui_message(ui, "Fix these first", d->str);
		g_string_free(d, TRUE);
		return;
	}
	if (!g_file_get_contents(cfg, &text, NULL, NULL)) {
		g_autofree char *m = g_strdup_printf("Cannot read %s.\nSet the lattice source folder "
			"([lattice] source in %s).", cfg, ui->conf_path);
		ui_message(ui, "lattice source not found", m);
		return;
	}
	g_autoptr(GPtrArray) edited = ls_hand_edited_regions(text, hp);
	if (edited->len) {
		g_autofree char *names = NULL;
		GString *n = g_string_new(NULL);
		for (guint i = 0; i < edited->len; i++)
			g_string_append_printf(n, "%s%s", i ? ", " : "", (char *)g_ptr_array_index(edited, i));
		names = g_string_free(n, FALSE);
		GtkAlertDialog *d = gtk_alert_dialog_new("config.h was edited by hand");
		g_autofree char *det = g_strdup_printf("These sections of config.h were changed outside "
			"Lattice Settings: %s.\nApplying replaces them. A backup is kept as config.h.bak.", names);
		const char *buttons[] = { "Cancel", "Overwrite", NULL };
		gtk_alert_dialog_set_detail(d, det);
		gtk_alert_dialog_set_buttons(d, buttons);
		gtk_alert_dialog_set_cancel_button(d, 0);
		gtk_alert_dialog_set_default_button(d, 0);
		gtk_alert_dialog_choose(d, GTK_WINDOW(ui->win), NULL, overwrite_answered, ui);
		g_object_unref(d);
		return;
	}
	start_apply(ui);
}

static void
activate(GtkApplication *app, gpointer data)
{
	LsUi *ui;
	g_autoptr(GError) err = NULL;
	g_autofree char *load_error = NULL;
	GtkCssProvider *css = gtk_css_provider_new();
	GtkWidget *header = gtk_header_bar_new();
	GtkWidget *stack = gtk_stack_new(), *side = gtk_stack_sidebar_new();
	GtkWidget *paned;
	GtkWindow *open = gtk_application_get_active_window(app);

	/* Super+I again just raises the panel: one window, one copy of the settings */
	if (open) {
		gtk_window_present(open);
		return;
	}
	ui = g_new0(LsUi, 1);
	paned = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	ui->conf_path = g_build_filename(g_get_user_config_dir(), "lattice", "lattice.conf", NULL);
	ui->s = ls_settings_load(ui->conf_path, &err);
	if (!ui->s) {
		/* keep the user's file: copy it aside before anything can overwrite it */
		g_autofree char *broken = g_strconcat(ui->conf_path, ".broken", NULL);
		g_autofree char *text = NULL;
		gsize len;
		if (g_file_get_contents(ui->conf_path, &text, &len, NULL))
			g_file_set_contents(broken, text, len, NULL);
		load_error = g_strdup_printf("%s could not be read:\n%s\n\nA copy was saved as %s. "
			"Showing the default settings; Apply would replace your file with them.",
			ui->conf_path, err->message, broken);
		ui->s = ls_settings_defaults();
	}
	gtk_css_provider_load_from_string(css, ls_style_css);
	gtk_style_context_add_provider_for_display(gdk_display_get_default(),
		GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", TRUE, NULL);

	ui->win = GTK_APPLICATION_WINDOW(gtk_application_window_new(app));
	gtk_window_set_title(GTK_WINDOW(ui->win), "Lattice Settings");
	gtk_window_set_default_size(GTK_WINDOW(ui->win), 980, 680);
	ui->apply_btn = gtk_button_new_with_label("Apply");
	gtk_widget_add_css_class(ui->apply_btn, "suggested-action");
	gtk_widget_set_sensitive(ui->apply_btn, FALSE);
	g_signal_connect(ui->apply_btn, "clicked", G_CALLBACK(on_apply), ui);
	gtk_header_bar_pack_end(GTK_HEADER_BAR(header), ui->apply_btn);
	gtk_window_set_titlebar(GTK_WINDOW(ui->win), header);

	gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
	gtk_stack_add_titled(GTK_STACK(stack), page_keybinds_new(ui), "keybinds", "Keybinds");
	gtk_stack_add_titled(GTK_STACK(stack), page_gestures_new(ui), "gestures", "Gestures");
	gtk_stack_add_titled(GTK_STACK(stack), page_apps_new(ui), "apps", "Apps");
	gtk_stack_add_titled(GTK_STACK(stack), page_appearance_new(ui), "appearance", "Appearance & Input");
	gtk_stack_add_titled(GTK_STACK(stack), page_porting_new(ui), "porting", "Import / Export");
	gtk_stack_sidebar_set_stack(GTK_STACK_SIDEBAR(side), GTK_STACK(stack));
	gtk_widget_set_size_request(side, 200, -1);
	gtk_widget_set_hexpand(stack, TRUE);
	gtk_box_append(GTK_BOX(paned), side);
	gtk_box_append(GTK_BOX(paned), stack);
	gtk_window_set_child(GTK_WINDOW(ui->win), paned);
	ui_refresh_all(ui);
	gtk_window_present(GTK_WINDOW(ui->win));
	if (load_error)
		ui_message(ui, "Your lattice.conf has an error", load_error);
}

int
main(int argc, char **argv)
{
	GtkApplication *app = gtk_application_new("io.github.tarzo_codes.LatticeSettings",
		G_APPLICATION_DEFAULT_FLAGS);
	int r;
	g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
	r = g_application_run(G_APPLICATION(app), argc, argv);
	g_object_unref(app);
	return r;
}
