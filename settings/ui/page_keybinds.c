/* page_keybinds.c — list, search, add/edit/delete keybinds; key-capture dialog */
#include <string.h>
#include "ui.h"
#include "keys.h"
#include "generate.h"

/* ---------- list page ---------- */

static void
on_edit(GtkButton *b, LsUi *ui)
{
	bind_dialog_open(ui, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "index")));
}

static void
on_delete(GtkButton *b, LsUi *ui)
{
	int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "index"));
	g_ptr_array_remove_index(ui->s->binds, i);
	ui_mark_dirty(ui);
	page_keybinds_refresh(ui);
}

static gboolean
matches(const LsBind *b, const char *desc, const char *q)
{
	g_autofree char *joined = NULL, *hay = NULL, *needle = NULL;
	if (!q || !*q)
		return TRUE;
	joined = g_strconcat(b->combo, " ", b->action, " ", desc, NULL);
	hay = g_utf8_strdown(joined, -1);
	needle = g_utf8_strdown(q, -1);
	return strstr(hay, needle) != NULL;
}

void
page_keybinds_refresh(LsUi *ui)
{
	GtkListBox *list = GTK_LIST_BOX(ui->keys_list);
	const char *q = gtk_editable_get_text(GTK_EDITABLE(ui->keys_search));

	gtk_list_box_remove_all(list);
	for (guint i = 0; i < ui->s->binds->len; i++) {
		LsBind *b = g_ptr_array_index(ui->s->binds, i);
		g_autofree char *desc = ls_action_describe(b->action);
		GtkWidget *row, *combo, *label, *edit, *del;

		if (!matches(b, desc, q))
			continue;
		row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
		combo = gtk_label_new(b->combo);
		label = gtk_label_new(desc);
		edit = gtk_button_new_from_icon_name("document-edit-symbolic");
		del = gtk_button_new_from_icon_name("user-trash-symbolic");
		gtk_widget_add_css_class(combo, "ls-combo");
		gtk_widget_set_size_request(combo, 240, -1);
		gtk_label_set_xalign(GTK_LABEL(combo), 0);
		gtk_label_set_xalign(GTK_LABEL(label), 0);
		gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
		gtk_widget_set_hexpand(label, TRUE);
		gtk_widget_set_tooltip_text(label, b->action);
		gtk_widget_add_css_class(edit, "flat");
		gtk_widget_add_css_class(del, "flat");
		gtk_widget_set_tooltip_text(edit, "Edit");
		gtk_widget_set_tooltip_text(del, "Delete");
		g_object_set_data(G_OBJECT(edit), "index", GINT_TO_POINTER(i));
		g_object_set_data(G_OBJECT(del), "index", GINT_TO_POINTER(i));
		g_signal_connect(edit, "clicked", G_CALLBACK(on_edit), ui);
		g_signal_connect(del, "clicked", G_CALLBACK(on_delete), ui);
		gtk_box_append(GTK_BOX(row), combo);
		gtk_box_append(GTK_BOX(row), label);
		gtk_box_append(GTK_BOX(row), edit);
		gtk_box_append(GTK_BOX(row), del);
		gtk_list_box_append(list, row);
	}
}

static void
on_search(GtkSearchEntry *e, LsUi *ui)
{
	page_keybinds_refresh(ui);
}

static void
on_add(GtkButton *b, LsUi *ui)
{
	bind_dialog_open(ui, -1);
}

GtkWidget *
page_keybinds_new(LsUi *ui)
{
	GtkWidget *page = ui_page_box("Keybinds",
		"Super is the Windows key. Changes take effect after Apply and logging back in.");
	GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *add = gtk_button_new_with_label("+ Add keybind");
	GtkWidget *sc = gtk_scrolled_window_new();

	ui->keys_search = gtk_search_entry_new();
	gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(ui->keys_search), "Search keybinds…");
	gtk_widget_set_hexpand(ui->keys_search, TRUE);
	g_signal_connect(ui->keys_search, "search-changed", G_CALLBACK(on_search), ui);
	g_signal_connect(add, "clicked", G_CALLBACK(on_add), ui);
	gtk_box_append(GTK_BOX(bar), ui->keys_search);
	gtk_box_append(GTK_BOX(bar), add);

	ui->keys_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(ui->keys_list), GTK_SELECTION_NONE);
	gtk_widget_add_css_class(ui->keys_list, "ls-card");
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), ui->keys_list);
	gtk_widget_set_vexpand(sc, TRUE);
	gtk_box_append(GTK_BOX(page), bar);
	gtk_box_append(GTK_BOX(page), sc);
	return page;
}

/* ---------- add/edit dialog ---------- */

static const struct { const char *id, *label; } kinds[] = {
	{ "spawn", "Open an app" }, { "exec", "Run a command" },
	{ "view", "Go to tag" }, { "tag", "Send window to tag" },
	{ "toggleview", "Also show tag" }, { "toggletag", "Also put window on tag" },
	{ "killclient", "Close window" }, { "togglefloating", "Float / tile window" },
	{ "togglefullscreen", "Fullscreen" }, { "togglemonocle", "Maximize (monocle)" },
	{ "zoom", "Swap with main window" }, { "focusstack", "Focus next / previous window" },
	{ "setmfact", "Resize main area" }, { "incnmaster", "Windows in main area" },
	{ "focusmon", "Focus monitor" }, { "tagmon", "Move window to monitor" },
	{ "chvt", "Switch to console" }, { "quit", "Log out of lattice" },
};

typedef struct {
	LsUi *ui;
	int index;
	GtkWidget *win, *capture, *combo_entry, *conflict, *kind, *argstack;
	GtkWidget *app_dd, *cmd_entry, *tag_dd, *step_dd, *mfact_dd, *dir_dd, *vt_spin, *save;
	char *combo;          /* normalised, or NULL */
	gboolean recording, setting_entry;
	GtkStringList *app_names;
} BindDlg;

static const char *const tag_items[] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "all", NULL };
static const char *const step_items[] = { "+1", "-1", NULL };
static const char *const mfact_items[] = { "+0.05", "-0.05", NULL };
static const char *const dir_items[] = { "left", "right", NULL };

static const char *
kind_id(BindDlg *d)
{
	return kinds[gtk_drop_down_get_selected(GTK_DROP_DOWN(d->kind))].id;
}

static const char *
dd_str(GtkWidget *dd)
{
	GtkStringObject *o = gtk_drop_down_get_selected_item(GTK_DROP_DOWN(dd));
	return o ? gtk_string_object_get_string(o) : "";
}

static void
dd_select(GtkWidget *dd, const char *value)
{
	GListModel *m = gtk_drop_down_get_model(GTK_DROP_DOWN(dd));
	for (guint i = 0; i < g_list_model_get_n_items(m); i++) {
		g_autoptr(GtkStringObject) o = g_list_model_get_item(m, i);
		if (!g_strcmp0(gtk_string_object_get_string(o), value)) {
			gtk_drop_down_set_selected(GTK_DROP_DOWN(dd), i);
			return;
		}
	}
}

static char *
build_action(BindDlg *d)
{
	const char *k = kind_id(d);
	if (!strcmp(k, "spawn")) return g_strdup_printf("spawn:%s", dd_str(d->app_dd));
	if (!strcmp(k, "exec")) return g_strdup_printf("exec:%s", gtk_editable_get_text(GTK_EDITABLE(d->cmd_entry)));
	if (!strcmp(k, "view") || !strcmp(k, "tag") || !strcmp(k, "toggleview") || !strcmp(k, "toggletag"))
		return g_strdup_printf("%s:%s", k, dd_str(d->tag_dd));
	if (!strcmp(k, "focusstack") || !strcmp(k, "incnmaster")) return g_strdup_printf("%s:%s", k, dd_str(d->step_dd));
	if (!strcmp(k, "setmfact")) return g_strdup_printf("setmfact:%s", dd_str(d->mfact_dd));
	if (!strcmp(k, "focusmon") || !strcmp(k, "tagmon")) return g_strdup_printf("%s:%s", k, dd_str(d->dir_dd));
	if (!strcmp(k, "chvt")) return g_strdup_printf("chvt:%d", gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(d->vt_spin)));
	return g_strdup(k);
}

static void
update_state(BindDlg *d)
{
	const char *k = kind_id(d);
	const char *page = "none";
	g_autofree char *action = build_action(d);
	gboolean ok = d->combo != NULL;

	if (!strcmp(k, "spawn")) page = "app";
	else if (!strcmp(k, "exec")) page = "cmd";
	else if (!strcmp(k, "view") || !strcmp(k, "tag") || !strcmp(k, "toggleview") || !strcmp(k, "toggletag")) page = "tag";
	else if (!strcmp(k, "focusstack") || !strcmp(k, "incnmaster")) page = "step";
	else if (!strcmp(k, "setmfact")) page = "mfact";
	else if (!strcmp(k, "focusmon") || !strcmp(k, "tagmon")) page = "dir";
	else if (!strcmp(k, "chvt")) page = "vt";
	gtk_stack_set_visible_child_name(GTK_STACK(d->argstack), page);

	gtk_label_set_text(GTK_LABEL(d->conflict), "");
	if (d->combo) {
		LsSettings *st = d->ui->s;
		guint mods;
		g_autofree char *key = NULL, *mine = NULL;
		ls_combo_split(d->combo, &mods, &key, NULL);
		mine = ls_key_identity(mods, key, st->xkb_layout, st->xkb_options);
		for (guint i = 0; i < st->binds->len; i++) {
			LsBind *b = g_ptr_array_index(st->binds, i);
			guint bm;
			g_autofree char *bk = NULL, *theirs = NULL;
			if ((int)i == d->index || !ls_combo_split(b->combo, &bm, &bk, NULL))
				continue;
			theirs = ls_key_identity(bm, bk, st->xkb_layout, st->xkb_options);
			if (!strcmp(mine, theirs)) {
				g_autofree char *desc = ls_action_describe(b->action);
				g_autofree char *m = g_strdup_printf("%s is already used for “%s” (%s)", d->combo, desc, b->combo);
				gtk_label_set_text(GTK_LABEL(d->conflict), m);
				ok = FALSE;
			}
		}
	}
	ok = ok && ls_action_parse(action, NULL, NULL, NULL);
	gtk_widget_set_sensitive(d->save, ok);
}

/* from_entry: the user is typing, so leave the entry text alone */
static void
set_combo(BindDlg *d, const char *combo, gboolean from_entry)
{
	g_free(d->combo);
	d->combo = combo ? g_strdup(combo) : NULL;
	if (!from_entry && combo) {
		d->setting_entry = TRUE;
		gtk_editable_set_text(GTK_EDITABLE(d->combo_entry), combo);
		d->setting_entry = FALSE;
	}
	gtk_widget_remove_css_class(d->combo_entry, "error");
	if (!combo && from_entry)
		gtk_widget_add_css_class(d->combo_entry, "error");
	update_state(d);
}

static void
on_combo_typed(GtkEditable *e, BindDlg *d)
{
	g_autofree char *norm = NULL;
	if (d->setting_entry)
		return;
	norm = ls_combo_normalize(gtk_editable_get_text(e), NULL);
	set_combo(d, norm, TRUE);
}

static void
on_record(GtkButton *b, BindDlg *d)
{
	d->recording = TRUE;
	gtk_button_set_label(GTK_BUTTON(d->capture), "Press the keys now…");
}

static gboolean
on_key(GtkEventControllerKey *c, guint keyval, guint keycode, GdkModifierType state, BindDlg *d)
{
	char name[64];
	guint mods = 0;
	GString *s;
	g_autofree char *norm = NULL;

	if (!d->recording)
		return FALSE;
	/* ignore lone modifier presses */
	switch (keyval) {
	case GDK_KEY_Super_L: case GDK_KEY_Super_R: case GDK_KEY_Control_L: case GDK_KEY_Control_R:
	case GDK_KEY_Alt_L: case GDK_KEY_Alt_R: case GDK_KEY_Shift_L: case GDK_KEY_Shift_R:
	case GDK_KEY_Meta_L: case GDK_KEY_Meta_R: case GDK_KEY_ISO_Level3_Shift:
		return TRUE;
	}
	if (state & GDK_SUPER_MASK) mods |= LS_MOD_SUPER;
	if (state & GDK_CONTROL_MASK) mods |= LS_MOD_CTRL;
	if (state & GDK_ALT_MASK) mods |= LS_MOD_ALT;
	if (state & GDK_SHIFT_MASK) mods |= LS_MOD_SHIFT;
	if (keyval == GDK_KEY_Escape && !mods) {
		d->recording = FALSE;
		gtk_button_set_label(GTK_BUTTON(d->capture), "Record keys");
		return TRUE;
	}
	/* store the unshifted key name ("1", not "exclam") */
	keyval = gdk_keyval_to_lower(keyval);
	{
		guint lvl0 = keyval;
		GdkDisplay *dpy = gtk_widget_get_display(d->win);
		gdk_display_translate_key(dpy, keycode, 0, 0, &lvl0, NULL, NULL, NULL);
		if (lvl0)
			keyval = lvl0;
	}
	g_strlcpy(name, gdk_keyval_name(keyval) ? gdk_keyval_name(keyval) : "", sizeof name);
	s = g_string_new(NULL);
	if (mods & LS_MOD_SUPER) g_string_append(s, "Super+");
	if (mods & LS_MOD_CTRL) g_string_append(s, "Ctrl+");
	if (mods & LS_MOD_ALT) g_string_append(s, "Alt+");
	if (mods & LS_MOD_SHIFT) g_string_append(s, "Shift+");
	g_string_append(s, name);
	norm = ls_combo_normalize(s->str, NULL);
	g_string_free(s, TRUE);
	d->recording = FALSE;
	gtk_button_set_label(GTK_BUTTON(d->capture), "Record keys");
	set_combo(d, norm, FALSE);
	return TRUE;
}

static void on_changed(GObject *o, GParamSpec *p, BindDlg *d) { update_state(d); }
static void on_entry_changed(GtkEditable *e, BindDlg *d) { update_state(d); }

static void
on_save(GtkButton *b, BindDlg *d)
{
	g_autofree char *action = build_action(d);
	if (d->index >= 0) {
		LsBind *bind = g_ptr_array_index(d->ui->s->binds, d->index);
		g_free(bind->combo);
		g_free(bind->action);
		bind->combo = g_strdup(d->combo);
		bind->action = g_steal_pointer(&action);
	} else {
		ls_settings_add_bind(d->ui->s, d->combo, action);
	}
	ui_mark_dirty(d->ui);
	page_keybinds_refresh(d->ui);
	gtk_window_destroy(GTK_WINDOW(d->win));
}

static void
dlg_free(gpointer p)
{
	BindDlg *d = p;
	g_free(d->combo);
	g_object_unref(d->app_names);
	g_free(d);
}

static GtkWidget *
row(const char *label, GtkWidget *w)
{
	GtkWidget *b = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12), *l = gtk_label_new(label);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_widget_set_size_request(l, 110, -1);
	gtk_widget_set_hexpand(w, TRUE);
	gtk_box_append(GTK_BOX(b), l);
	gtk_box_append(GTK_BOX(b), w);
	return b;
}

void
bind_dialog_open(LsUi *ui, int index)
{
	BindDlg *d = g_new0(BindDlg, 1);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	GtkWidget *hint = gtk_label_new("Press Record and then the keys, or type the combo (e.g. Super+Shift+x).\n"
		"Keys lattice already uses can't be recorded while it runs — type those instead.");
	GtkWidget *btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8), *cancel = gtk_button_new_with_label("Cancel");
	GtkEventController *kc = gtk_event_controller_key_new();
	GtkStringList *kind_list = gtk_string_list_new(NULL);
	LsBind *cur = index >= 0 ? g_ptr_array_index(ui->s->binds, index) : NULL;

	d->ui = ui;
	d->index = index;
	d->win = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(d->win), index >= 0 ? "Edit keybind" : "Add keybind");
	gtk_window_set_transient_for(GTK_WINDOW(d->win), GTK_WINDOW(ui->win));
	gtk_window_set_modal(GTK_WINDOW(d->win), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(d->win), 520, -1);
	g_object_set_data_full(G_OBJECT(d->win), "dlg", d, dlg_free);

	d->capture = gtk_button_new_with_label("Record keys");
	d->combo_entry = gtk_entry_new();
	gtk_widget_add_css_class(d->combo_entry, "ls-mono");
	gtk_entry_set_placeholder_text(GTK_ENTRY(d->combo_entry), "Super+Shift+x");
	g_signal_connect(d->capture, "clicked", G_CALLBACK(on_record), d);
	g_signal_connect(d->combo_entry, "changed", G_CALLBACK(on_combo_typed), d);
	gtk_event_controller_set_propagation_phase(kc, GTK_PHASE_CAPTURE);
	g_signal_connect(kc, "key-pressed", G_CALLBACK(on_key), d);
	gtk_widget_add_controller(d->win, kc);
	d->conflict = gtk_label_new("");
	gtk_widget_add_css_class(d->conflict, "ls-error");
	gtk_widget_add_css_class(hint, "ls-muted");
	gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
	gtk_label_set_xalign(GTK_LABEL(hint), 0);

	for (gsize i = 0; i < G_N_ELEMENTS(kinds); i++)
		gtk_string_list_append(kind_list, kinds[i].label);
	d->kind = gtk_drop_down_new(G_LIST_MODEL(kind_list), NULL);

	d->app_names = gtk_string_list_new(NULL);
	for (guint i = 0; i < ui->s->apps->len; i++)
		gtk_string_list_append(d->app_names, ((LsApp *)g_ptr_array_index(ui->s->apps, i))->name);
	d->app_dd = gtk_drop_down_new(G_LIST_MODEL(g_object_ref(d->app_names)), NULL);
	d->cmd_entry = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(d->cmd_entry), "e.g. grim -g \"$(slurp)\" - | wl-copy");
	gtk_widget_add_css_class(d->cmd_entry, "ls-mono");
	d->tag_dd = gtk_drop_down_new_from_strings(tag_items);
	d->step_dd = gtk_drop_down_new_from_strings(step_items);
	d->mfact_dd = gtk_drop_down_new_from_strings(mfact_items);
	d->dir_dd = gtk_drop_down_new_from_strings(dir_items);
	d->vt_spin = gtk_spin_button_new_with_range(1, 12, 1);
	d->argstack = gtk_stack_new();
	gtk_stack_add_named(GTK_STACK(d->argstack), gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0), "none");
	gtk_stack_add_named(GTK_STACK(d->argstack), row("App", d->app_dd), "app");
	gtk_stack_add_named(GTK_STACK(d->argstack), row("Command", d->cmd_entry), "cmd");
	gtk_stack_add_named(GTK_STACK(d->argstack), row("Tag", d->tag_dd), "tag");
	gtk_stack_add_named(GTK_STACK(d->argstack), row("Direction", d->step_dd), "step");
	gtk_stack_add_named(GTK_STACK(d->argstack), row("Change", d->mfact_dd), "mfact");
	gtk_stack_add_named(GTK_STACK(d->argstack), row("Monitor", d->dir_dd), "dir");
	gtk_stack_add_named(GTK_STACK(d->argstack), row("Console", d->vt_spin), "vt");

	d->save = gtk_button_new_with_label("Save");
	gtk_widget_add_css_class(d->save, "suggested-action");
	g_signal_connect(d->save, "clicked", G_CALLBACK(on_save), d);
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy), d->win);
	gtk_widget_set_halign(btns, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(btns), cancel);
	gtk_box_append(GTK_BOX(btns), d->save);

	/* fill from the existing bind */
	if (cur) {
		g_autofree char *f = NULL, *a = NULL;
		if (ls_action_parse(cur->action, &f, &a, NULL)) {
			for (gsize i = 0; i < G_N_ELEMENTS(kinds); i++)
				if (!strcmp(kinds[i].id, f))
					gtk_drop_down_set_selected(GTK_DROP_DOWN(d->kind), i);
			if (a) {
				dd_select(d->app_dd, a);
				dd_select(d->tag_dd, a);
				dd_select(d->dir_dd, a);
				dd_select(d->step_dd, a[0] == '-' ? "-1" : "+1");
				dd_select(d->mfact_dd, a[0] == '-' ? "-0.05" : "+0.05");
				if (!strcmp(f, "exec"))
					gtk_editable_set_text(GTK_EDITABLE(d->cmd_entry), a);
				if (!strcmp(f, "chvt"))
					gtk_spin_button_set_value(GTK_SPIN_BUTTON(d->vt_spin), g_ascii_strtod(a, NULL));
			}
		}
	}
	g_signal_connect(d->kind, "notify::selected", G_CALLBACK(on_changed), d);
	g_signal_connect(d->app_dd, "notify::selected", G_CALLBACK(on_changed), d);
	g_signal_connect(d->cmd_entry, "changed", G_CALLBACK(on_entry_changed), d);

	gtk_widget_set_margin_start(box, 20); gtk_widget_set_margin_end(box, 20);
	gtk_widget_set_margin_top(box, 20); gtk_widget_set_margin_bottom(box, 20);
	gtk_box_append(GTK_BOX(box), hint);
	{
		GtkWidget *cr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
		gtk_widget_set_hexpand(d->combo_entry, TRUE);
		gtk_box_append(GTK_BOX(cr), d->combo_entry);
		gtk_box_append(GTK_BOX(cr), d->capture);
		gtk_box_append(GTK_BOX(box), row("Keys", cr));
	}
	gtk_box_append(GTK_BOX(box), d->conflict);
	gtk_box_append(GTK_BOX(box), row("Action", d->kind));
	gtk_box_append(GTK_BOX(box), d->argstack);
	gtk_box_append(GTK_BOX(box), btns);
	gtk_window_set_child(GTK_WINDOW(d->win), box);
	set_combo(d, cur ? cur->combo : NULL, FALSE);
	gtk_window_present(GTK_WINDOW(d->win));
}
