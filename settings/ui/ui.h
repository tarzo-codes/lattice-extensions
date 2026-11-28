/* ui.h — shared state for the lattice-settings GTK4 window */
#ifndef LS_UI_H
#define LS_UI_H
#include <gtk/gtk.h>
#include "settings.h"

typedef struct {
	GtkApplicationWindow *win;
	LsSettings *s;            /* the settings being edited */
	char *conf_path;          /* ~/.config/lattice/lattice.conf */
	GtkWidget *apply_btn;
	GtkWidget *keys_list, *keys_search;
	GtkWidget *apps_list;
	GtkWidget *appearance_page;
	gboolean refreshing;      /* suppress dirty marks while filling widgets */
} LsUi;

void ui_mark_dirty(LsUi *ui);
void ui_refresh_all(LsUi *ui);
void ui_message(LsUi *ui, const char *title, const char *detail);
GtkWidget *ui_page_box(const char *title, const char *subtitle);

GtkWidget *page_keybinds_new(LsUi *ui);
void       page_keybinds_refresh(LsUi *ui);
GtkWidget *page_apps_new(LsUi *ui);
void       page_apps_refresh(LsUi *ui);
GtkWidget *page_appearance_new(LsUi *ui);
void       page_appearance_refresh(LsUi *ui);
GtkWidget *page_porting_new(LsUi *ui);
GtkWidget *page_gestures_new(LsUi *ui);
void       page_gestures_refresh(LsUi *ui);

/* edit bind at index, or add a new one when index < 0 */
void bind_dialog_open(LsUi *ui, int index);

/* https GET; callback gets the body or an error */
typedef void (*LsFetchCb)(GBytes *body, GError *err, gpointer data);
void ls_fetch_https(const char *url, LsFetchCb cb, gpointer data);

extern const char ls_style_css[];

#endif
