/* settings.h — lattice.conf model, load/save, defaults, validation */
#ifndef LS_SETTINGS_H
#define LS_SETTINGS_H
#include <glib.h>

typedef struct { char *combo; char *action; } LsBind;   /* combo normalised */
typedef struct { char *name; char *command; } LsApp;

typedef struct {
	char *source;                       /* [lattice] source */
	GPtrArray *apps, *binds;            /* of LsApp*, LsBind* */
	int borderpx, sloppyfocus;
	char *rootcolor, *bordercolor, *focuscolor, *urgentcolor; /* "#rrggbb" */
	char *xkb_layout, *xkb_options;
	int repeat_rate, repeat_delay, tap_to_click, natural_scrolling;
} LsSettings;

LsSettings *ls_settings_new(void);                  /* empty, no apps/binds */
LsSettings *ls_settings_load(const char *path, GError **err); /* missing file → defaults */
LsSettings *ls_settings_defaults(void);
gboolean    ls_settings_save(const LsSettings *s, const char *path, GError **err);
void        ls_settings_free(LsSettings *s);
GPtrArray  *ls_settings_validate(const LsSettings *s); /* of char*; empty = ok */
gboolean    ls_settings_equal(const LsSettings *a, const LsSettings *b);

/* parse/serialise through a GKeyFile (used by load/save and import) */
LsSettings *ls_settings_from_keyfile(GKeyFile *kf, GError **err);
GKeyFile   *ls_settings_to_keyfile(const LsSettings *s, gboolean binds_and_apps_only);

void ls_settings_add_app(LsSettings *s, const char *name, const char *command);
void ls_settings_add_bind(LsSettings *s, const char *combo, const char *action);
const char *ls_settings_app_command(const LsSettings *s, const char *name);

/* data dir: $LATTICE_SETTINGS_DATA or the install dir */
const char *ls_data_dir(void);

#endif
