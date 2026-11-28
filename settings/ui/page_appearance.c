/* page_appearance.c — borders, colours, focus, keyboard and touchpad */
#include "ui.h"

typedef struct {
	GtkWidget *borderpx, *sloppy, *colors[4];
	GtkWidget *layout, *options, *rate, *delay, *tap, *natural;
	GtkWidget *drag, *dwt, *click, *speed;
} Widgets;

static Widgets W;

static char **
color_field(LsUi *ui, int i)
{
	char **f[] = { &ui->s->rootcolor, &ui->s->bordercolor, &ui->s->focuscolor, &ui->s->urgentcolor };
	return f[i];
}

static void
on_any(GObject *o, GParamSpec *p, LsUi *ui)
{
	LsSettings *s = ui->s;
	if (ui->refreshing)
		return;
	s->borderpx = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(W.borderpx));
	s->sloppyfocus = gtk_switch_get_active(GTK_SWITCH(W.sloppy));
	for (int i = 0; i < 4; i++) {
		const GdkRGBA *c = gtk_color_dialog_button_get_rgba(GTK_COLOR_DIALOG_BUTTON(W.colors[i]));
		char **f = color_field(ui, i);
		g_free(*f);
		*f = g_strdup_printf("#%02x%02x%02x", (int)(c->red * 255 + 0.5),
			(int)(c->green * 255 + 0.5), (int)(c->blue * 255 + 0.5));
	}
	g_free(s->xkb_layout);
	s->xkb_layout = g_strdup(gtk_editable_get_text(GTK_EDITABLE(W.layout)));
	g_free(s->xkb_options);
	s->xkb_options = g_strdup(gtk_editable_get_text(GTK_EDITABLE(W.options)));
	s->repeat_rate = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(W.rate));
	s->repeat_delay = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(W.delay));
	s->tap_to_click = gtk_switch_get_active(GTK_SWITCH(W.tap));
	s->natural_scrolling = gtk_switch_get_active(GTK_SWITCH(W.natural));
	s->tap_and_drag = gtk_switch_get_active(GTK_SWITCH(W.drag));
	s->disable_while_typing = gtk_switch_get_active(GTK_SWITCH(W.dwt));
	s->clickfinger = gtk_drop_down_get_selected(GTK_DROP_DOWN(W.click)) == 1;
	s->accel_speed = gtk_range_get_value(GTK_RANGE(W.speed));
	ui_mark_dirty(ui);
}

static void
on_speed(GtkRange *r, LsUi *ui)
{
	on_any(G_OBJECT(r), NULL, ui);
}

void
page_appearance_refresh(LsUi *ui)
{
	LsSettings *s = ui->s;
	ui->refreshing = TRUE;
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(W.borderpx), s->borderpx);
	gtk_switch_set_active(GTK_SWITCH(W.sloppy), s->sloppyfocus);
	for (int i = 0; i < 4; i++) {
		GdkRGBA c;
		if (gdk_rgba_parse(&c, *color_field(ui, i)))
			gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(W.colors[i]), &c);
	}
	gtk_editable_set_text(GTK_EDITABLE(W.layout), s->xkb_layout);
	gtk_editable_set_text(GTK_EDITABLE(W.options), s->xkb_options);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(W.rate), s->repeat_rate);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(W.delay), s->repeat_delay);
	gtk_switch_set_active(GTK_SWITCH(W.tap), s->tap_to_click);
	gtk_switch_set_active(GTK_SWITCH(W.natural), s->natural_scrolling);
	gtk_switch_set_active(GTK_SWITCH(W.drag), s->tap_and_drag);
	gtk_switch_set_active(GTK_SWITCH(W.dwt), s->disable_while_typing);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(W.click), s->clickfinger ? 1 : 0);
	gtk_range_set_value(GTK_RANGE(W.speed), s->accel_speed);
	ui->refreshing = FALSE;
}

static GtkWidget *
card(GtkWidget *page, const char *title)
{
	GtkWidget *t = gtk_label_new(title), *g = gtk_grid_new();
	gtk_label_set_xalign(GTK_LABEL(t), 0);
	gtk_widget_add_css_class(t, "heading");
	gtk_widget_add_css_class(g, "ls-card");
	gtk_grid_set_row_spacing(GTK_GRID(g), 10);
	gtk_grid_set_column_spacing(GTK_GRID(g), 16);
	gtk_widget_set_margin_bottom(t, 0);
	g_object_set(g, "margin-top", 0, NULL);
	gtk_widget_set_margin_start(g, 0);
	gtk_box_append(GTK_BOX(page), t);
	gtk_box_append(GTK_BOX(page), g);
	return g;
}

static void
add_row(GtkWidget *grid, int r, const char *label, GtkWidget *w, LsUi *ui, const char *signal)
{
	GtkWidget *l = gtk_label_new(label);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_widget_set_hexpand(l, TRUE);
	gtk_widget_set_margin_start(l, 14);
	gtk_widget_set_margin_end(w, 14);
	gtk_widget_set_margin_top(l, r ? 0 : 12);
	gtk_widget_set_margin_top(w, r ? 0 : 12);
	gtk_widget_set_halign(w, GTK_ALIGN_END);
	gtk_grid_attach(GTK_GRID(grid), l, 0, r, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), w, 1, r, 1, 1);
	if (signal)
		g_signal_connect(w, signal, G_CALLBACK(on_any), ui);
}

GtkWidget *
page_appearance_new(LsUi *ui)
{
	GtkWidget *page = ui_page_box("Appearance & Input", "Window borders, colours, focus, keyboard and touchpad.");
	GtkWidget *sc = gtk_scrolled_window_new();
	GtkWidget *a, *in;
	const char *cnames[] = { "Background", "Border", "Focused border", "Urgent border" };

	W.borderpx = gtk_spin_button_new_with_range(0, 50, 1);
	W.sloppy = gtk_switch_new();
	W.layout = gtk_entry_new();
	W.options = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(W.options), "e.g. ctrl:nocaps");
	W.rate = gtk_spin_button_new_with_range(1, 100, 1);
	W.delay = gtk_spin_button_new_with_range(100, 2000, 50);
	W.tap = gtk_switch_new();
	W.natural = gtk_switch_new();
	W.drag = gtk_switch_new();
	W.dwt = gtk_switch_new();
	{
		static const char *const clicks[] = { "Bottom corners (left / right areas)", "Number of fingers (1 / 2 / 3)", NULL };
		W.click = gtk_drop_down_new_from_strings(clicks);
	}
	W.speed = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -1.0, 1.0, 0.05);
	gtk_scale_set_digits(GTK_SCALE(W.speed), 2);
	gtk_scale_set_draw_value(GTK_SCALE(W.speed), TRUE);
	gtk_scale_add_mark(GTK_SCALE(W.speed), 0.0, GTK_POS_BOTTOM, NULL);
	gtk_widget_set_size_request(W.speed, 240, -1);

	a = card(page, "Windows");
	add_row(a, 0, "Border width (px)", W.borderpx, ui, "notify::value");
	add_row(a, 1, "Focus follows mouse", W.sloppy, ui, "notify::active");
	for (int i = 0; i < 4; i++) {
		W.colors[i] = gtk_color_dialog_button_new(gtk_color_dialog_new());
		add_row(a, 2 + i, cnames[i], W.colors[i], ui, "notify::rgba");
	}
	in = card(page, "Keyboard & touchpad");
	add_row(in, 0, "Keyboard layout (xkb)", W.layout, ui, "notify::text");
	add_row(in, 1, "Layout options", W.options, ui, "notify::text");
	add_row(in, 2, "Key repeat rate (per second)", W.rate, ui, "notify::value");
	add_row(in, 3, "Key repeat delay (ms)", W.delay, ui, "notify::value");
	add_row(in, 4, "Tap to click", W.tap, ui, "notify::active");
	add_row(in, 5, "Natural scrolling", W.natural, ui, "notify::active");
	add_row(in, 6, "Tap and drag", W.drag, ui, "notify::active");
	add_row(in, 7, "Disable touchpad while typing", W.dwt, ui, "notify::active");
	add_row(in, 8, "Right-click by", W.click, ui, "notify::selected");
	add_row(in, 9, "Pointer speed", W.speed, ui, NULL);
	g_signal_connect(W.speed, "value-changed", G_CALLBACK(on_speed), ui);
	ui->appearance_page = page;
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), page);
	return sc;
}
