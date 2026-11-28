/* page_gestures.c — touchpad gestures lattice handles itself (3 and 4 fingers) */
#include <string.h>
#include "ui.h"
#include "generate.h"

static const struct { const char *id, *label; } slots[] = {
	{ "swipe3-left", "3-finger swipe left" }, { "swipe3-right", "3-finger swipe right" },
	{ "swipe3-up", "3-finger swipe up" }, { "swipe3-down", "3-finger swipe down" },
	{ "pinch3-in", "3-finger pinch in" }, { "pinch3-out", "3-finger pinch out" },
	{ "swipe4-left", "4-finger swipe left" }, { "swipe4-right", "4-finger swipe right" },
	{ "swipe4-up", "4-finger swipe up" }, { "swipe4-down", "4-finger swipe down" },
	{ "pinch4-in", "4-finger pinch in" }, { "pinch4-out", "4-finger pinch out" },
};

/* the choices offered for every gesture; "" = nothing */
static const char *const choices[] = {
	"", "viewrel:+1", "viewrel:-1", "view:all", "view:last", "tagrel:+1", "tagrel:-1",
	"togglemonocle", "togglefullscreen", "togglefloating", "killclient",
	"focusstack:+1", "focusstack:-1", "zoom", "spawn:launcher", "spawn:terminal", NULL,
};

static GtkWidget *rows_box;

static LsBind *
find_gesture(LsUi *ui, const char *id)
{
	for (guint i = 0; i < ui->s->gestures->len; i++) {
		LsBind *b = g_ptr_array_index(ui->s->gestures, i);
		if (!strcmp(b->combo, id))
			return b;
	}
	return NULL;
}

static void
on_choice(GtkDropDown *dd, GParamSpec *p, LsUi *ui)
{
	const char *id = g_object_get_data(G_OBJECT(dd), "gesture");
	GPtrArray *actions = g_object_get_data(G_OBJECT(dd), "actions");
	const char *action = g_ptr_array_index(actions, gtk_drop_down_get_selected(dd));
	LsBind *b = find_gesture(ui, id);

	if (ui->refreshing)
		return;
	if (!*action) {
		if (b)
			g_ptr_array_remove(ui->s->gestures, b);
	} else if (b) {
		g_free(b->action);
		b->action = g_strdup(action);
	} else {
		ls_settings_add_gesture(ui->s, id, action);
	}
	ui_mark_dirty(ui);
}

void
page_gestures_refresh(LsUi *ui)
{
	GtkWidget *child;

	ui->refreshing = TRUE;
	while ((child = gtk_widget_get_first_child(rows_box)))
		gtk_box_remove(GTK_BOX(rows_box), child);
	for (gsize i = 0; i < G_N_ELEMENTS(slots); i++) {
		LsBind *b = find_gesture(ui, slots[i].id);
		GPtrArray *actions = g_ptr_array_new_with_free_func(g_free);
		GtkStringList *labels = gtk_string_list_new(NULL);
		GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
		GtkWidget *l = gtk_label_new(slots[i].label), *dd;
		guint sel = 0;

		for (const char *const *c = choices; *c; c++) {
			g_autofree char *desc = **c ? ls_action_describe(*c) : g_strdup("Nothing");
			g_ptr_array_add(actions, g_strdup(*c));
			gtk_string_list_append(labels, desc);
			if (b && !strcmp(b->action, *c))
				sel = actions->len - 1;
		}
		if (b && !sel && *b->action) {   /* an action from the file that isn't in the list */
			g_autofree char *desc = ls_action_describe(b->action);
			g_ptr_array_add(actions, g_strdup(b->action));
			gtk_string_list_append(labels, desc);
			sel = actions->len - 1;
		}
		dd = gtk_drop_down_new(G_LIST_MODEL(labels), NULL);
		gtk_drop_down_set_selected(GTK_DROP_DOWN(dd), sel);
		g_object_set_data(G_OBJECT(dd), "gesture", (gpointer)slots[i].id);
		g_object_set_data_full(G_OBJECT(dd), "actions", actions, (GDestroyNotify)g_ptr_array_unref);
		g_signal_connect(dd, "notify::selected", G_CALLBACK(on_choice), ui);
		gtk_widget_set_size_request(dd, 280, -1);
		gtk_label_set_xalign(GTK_LABEL(l), 0);
		gtk_widget_set_hexpand(l, TRUE);
		gtk_widget_set_margin_start(row, 14);
		gtk_widget_set_margin_end(row, 14);
		gtk_widget_set_margin_top(row, i ? 4 : 12);
		gtk_widget_set_margin_bottom(row, i + 1 == G_N_ELEMENTS(slots) ? 12 : 4);
		gtk_box_append(GTK_BOX(row), l);
		gtk_box_append(GTK_BOX(row), dd);
		gtk_box_append(GTK_BOX(rows_box), row);
	}
	ui->refreshing = FALSE;
}

GtkWidget *
page_gestures_new(LsUi *ui)
{
	GtkWidget *page = ui_page_box("Gestures",
		"Touchpad gestures lattice handles itself. Two-finger scrolling and pinch-zoom "
		"always go to apps, and so does any finger count with nothing set here.");
	GtkWidget *sc = gtk_scrolled_window_new();

	rows_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_add_css_class(rows_box, "ls-card");
	gtk_box_append(GTK_BOX(page), rows_box);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), page);
	return sc;
}
