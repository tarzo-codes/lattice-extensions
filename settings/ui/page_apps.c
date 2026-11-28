/* page_apps.c — default apps (terminal, launcher, …): edit, pick installed, add, remove */
#include <string.h>
#include "ui.h"

static void
on_cmd_changed(GtkEditable *e, LsUi *ui)
{
	LsApp *a = g_object_get_data(G_OBJECT(e), "app");
	if (ui->refreshing)
		return;
	g_free(a->command);
	a->command = g_strdup(gtk_editable_get_text(e));
	ui_mark_dirty(ui);
}

/* commandline of an installed app without %U/%f field codes */
static char *
clean_commandline(GAppInfo *info)
{
	const char *cl = g_app_info_get_commandline(info);
	g_auto(GStrv) parts = g_strsplit(cl ? cl : "", " ", -1);
	GString *o = g_string_new(NULL);
	for (char **p = parts; *p; p++) {
		if ((*p)[0] == '%' && (*p)[1])
			continue;
		if (!**p)
			continue;
		g_string_append_printf(o, "%s%s", o->len ? " " : "", *p);
	}
	return g_string_free(o, FALSE);
}

typedef struct { LsUi *ui; GtkWidget *entry; GtkWidget *win; GList *infos; } Chooser;

static void
chooser_free(gpointer p)
{
	Chooser *c = p;
	g_list_free_full(c->infos, g_object_unref);
	g_free(c);
}

static void
on_chosen(GtkListBox *box, GtkListBoxRow *row, Chooser *c)
{
	GAppInfo *info = g_list_nth_data(c->infos, gtk_list_box_row_get_index(row));
	g_autofree char *cmd = clean_commandline(info);
	gtk_editable_set_text(GTK_EDITABLE(c->entry), cmd);
	gtk_window_destroy(GTK_WINDOW(c->win));
}

static gint
by_name(gconstpointer a, gconstpointer b)
{
	return g_utf8_collate(g_app_info_get_display_name((GAppInfo *)a),
		g_app_info_get_display_name((GAppInfo *)b));
}

static void
on_choose(GtkButton *b, LsUi *ui)
{
	Chooser *c = g_new0(Chooser, 1);
	GtkWidget *sc = gtk_scrolled_window_new(), *list = gtk_list_box_new();
	GList *all = g_app_info_get_all();

	c->ui = ui;
	c->entry = g_object_get_data(G_OBJECT(b), "entry");
	for (GList *l = all; l; l = l->next)
		if (g_app_info_should_show(l->data) && g_app_info_get_commandline(l->data))
			c->infos = g_list_prepend(c->infos, g_object_ref(l->data));
	g_list_free_full(all, g_object_unref);
	c->infos = g_list_sort(c->infos, by_name);
	for (GList *l = c->infos; l; l = l->next) {
		GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		GIcon *icon = g_app_info_get_icon(l->data);
		GtkWidget *img = icon ? gtk_image_new_from_gicon(icon) : gtk_image_new();
		GtkWidget *lab = gtk_label_new(g_app_info_get_display_name(l->data));
		gtk_image_set_pixel_size(GTK_IMAGE(img), 24);
		gtk_label_set_xalign(GTK_LABEL(lab), 0);
		gtk_box_append(GTK_BOX(row), img);
		gtk_box_append(GTK_BOX(row), lab);
		gtk_widget_set_margin_top(row, 4); gtk_widget_set_margin_bottom(row, 4);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
	}
	c->win = gtk_window_new();
	g_object_set_data_full(G_OBJECT(c->win), "chooser", c, chooser_free);
	gtk_window_set_title(GTK_WINDOW(c->win), "Choose an app");
	gtk_window_set_transient_for(GTK_WINDOW(c->win), GTK_WINDOW(ui->win));
	gtk_window_set_modal(GTK_WINDOW(c->win), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(c->win), 420, 560);
	g_signal_connect(list, "row-activated", G_CALLBACK(on_chosen), c);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), list);
	gtk_window_set_child(GTK_WINDOW(c->win), sc);
	gtk_window_present(GTK_WINDOW(c->win));
}

static void
on_remove(GtkButton *b, LsUi *ui)
{
	LsApp *a = g_object_get_data(G_OBJECT(b), "app");
	g_autofree char *want = g_strdup_printf("spawn:%s", a->name);
	GString *users = g_string_new(NULL);

	for (guint i = 0; i < ui->s->binds->len; i++) {
		LsBind *bd = g_ptr_array_index(ui->s->binds, i);
		if (!strcmp(bd->action, want))
			g_string_append_printf(users, "%s%s", users->len ? ", " : "", bd->combo);
	}
	if (users->len) {
		g_autofree char *m = g_strdup_printf("These keybinds open it: %s. Change or delete them first.", users->str);
		ui_message(ui, "This app is still used", m);
	} else {
		g_ptr_array_remove(ui->s->apps, a);
		ui_mark_dirty(ui);
		page_apps_refresh(ui);
	}
	g_string_free(users, TRUE);
}

void
page_apps_refresh(LsUi *ui)
{
	ui->refreshing = TRUE;
	gtk_list_box_remove_all(GTK_LIST_BOX(ui->apps_list));
	for (guint i = 0; i < ui->s->apps->len; i++) {
		LsApp *a = g_ptr_array_index(ui->s->apps, i);
		GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		GtkWidget *name = gtk_label_new(a->name), *e = gtk_entry_new();
		GtkWidget *choose = gtk_button_new_with_label("Choose…");
		GtkWidget *del = gtk_button_new_from_icon_name("user-trash-symbolic");

		gtk_label_set_xalign(GTK_LABEL(name), 0);
		gtk_widget_set_size_request(name, 140, -1);
		gtk_widget_add_css_class(name, "ls-combo");
		gtk_editable_set_text(GTK_EDITABLE(e), a->command);
		gtk_widget_add_css_class(e, "ls-mono");
		gtk_widget_set_hexpand(e, TRUE);
		g_object_set_data(G_OBJECT(e), "app", a);
		g_signal_connect(e, "changed", G_CALLBACK(on_cmd_changed), ui);
		g_object_set_data(G_OBJECT(choose), "entry", e);
		g_signal_connect(choose, "clicked", G_CALLBACK(on_choose), ui);
		gtk_widget_add_css_class(del, "flat");
		g_object_set_data(G_OBJECT(del), "app", a);
		g_signal_connect(del, "clicked", G_CALLBACK(on_remove), ui);
		gtk_box_append(GTK_BOX(row), name);
		gtk_box_append(GTK_BOX(row), e);
		gtk_box_append(GTK_BOX(row), choose);
		gtk_box_append(GTK_BOX(row), del);
		gtk_list_box_append(GTK_LIST_BOX(ui->apps_list), row);
	}
	ui->refreshing = FALSE;
}

static void
on_add_role(GtkButton *b, LsUi *ui)
{
	GtkEntry *e = g_object_get_data(G_OBJECT(b), "entry");
	g_autofree char *name = g_strdup(gtk_editable_get_text(GTK_EDITABLE(e)));

	g_strstrip(name);
	for (char *p = name; *p; p++)
		if (!g_ascii_isalnum(*p) && *p != '_' && *p != '-') {
			ui_message(ui, "Use letters, digits, - or _ in app names", NULL);
			return;
		}
	if (!*name || ls_settings_app_command(ui->s, name))
		return;
	ls_settings_add_app(ui->s, name, "");
	gtk_editable_set_text(GTK_EDITABLE(e), "");
	ui_mark_dirty(ui);
	page_apps_refresh(ui);
}

GtkWidget *
page_apps_new(LsUi *ui)
{
	GtkWidget *page = ui_page_box("Apps",
		"The programs your keybinds open. Pick an installed app or type any command.");
	GtkWidget *sc = gtk_scrolled_window_new();
	GtkWidget *add = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *ne = gtk_entry_new(), *nb = gtk_button_new_with_label("+ Add app");

	ui->apps_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(ui->apps_list), GTK_SELECTION_NONE);
	gtk_widget_add_css_class(ui->apps_list, "ls-card");
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), ui->apps_list);
	gtk_widget_set_vexpand(sc, TRUE);
	gtk_entry_set_placeholder_text(GTK_ENTRY(ne), "new app name, e.g. music");
	gtk_widget_set_hexpand(ne, TRUE);
	g_object_set_data(G_OBJECT(nb), "entry", ne);
	g_signal_connect(nb, "clicked", G_CALLBACK(on_add_role), ui);
	gtk_box_append(GTK_BOX(add), ne);
	gtk_box_append(GTK_BOX(add), nb);
	gtk_box_append(GTK_BOX(page), sc);
	gtk_box_append(GTK_BOX(page), add);
	return page;
}
