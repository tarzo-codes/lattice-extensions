/* settings.c — lattice.conf model: GKeyFile I/O, defaults, validation */
#include <string.h>
#include "settings.h"
#include "keys.h"
#include "generate.h"

#ifndef LS_DATADIR
#define LS_DATADIR "/usr/local/share/lattice-settings"
#endif

const char *
ls_data_dir(void)
{
	const char *env = g_getenv("LATTICE_SETTINGS_DATA");
	return env && *env ? env : LS_DATADIR;
}

static void
app_free(gpointer p)
{
	LsApp *a = p;
	g_free(a->name);
	g_free(a->command);
	g_free(a);
}

static void
bind_free(gpointer p)
{
	LsBind *b = p;
	g_free(b->combo);
	g_free(b->action);
	g_free(b);
}

LsSettings *
ls_settings_new(void)
{
	LsSettings *s = g_new0(LsSettings, 1);
	s->source = g_strdup("~/lattice");
	s->apps = g_ptr_array_new_with_free_func(app_free);
	s->binds = g_ptr_array_new_with_free_func(bind_free);
	s->gestures = g_ptr_array_new_with_free_func(bind_free);
	s->borderpx = 2;
	s->sloppyfocus = 1;
	s->rootcolor = g_strdup("#090c13");
	s->bordercolor = g_strdup("#2b3448");
	s->focuscolor = g_strdup("#3ddbb5");
	s->urgentcolor = g_strdup("#ff6b8b");
	s->xkb_layout = g_strdup("us");
	s->xkb_options = g_strdup("");
	s->repeat_rate = 25;
	s->repeat_delay = 600;
	s->tap_to_click = 1;
	s->natural_scrolling = 0;
	s->tap_and_drag = 1;
	s->disable_while_typing = 1;
	s->clickfinger = 0;
	s->accel_speed = 0.0;
	return s;
}

void
ls_settings_free(LsSettings *s)
{
	if (!s)
		return;
	g_free(s->source);
	g_ptr_array_unref(s->apps);
	g_ptr_array_unref(s->binds);
	g_ptr_array_unref(s->gestures);
	g_free(s->rootcolor);
	g_free(s->bordercolor);
	g_free(s->focuscolor);
	g_free(s->urgentcolor);
	g_free(s->xkb_layout);
	g_free(s->xkb_options);
	g_free(s);
}

void
ls_settings_add_app(LsSettings *s, const char *name, const char *command)
{
	for (guint i = 0; i < s->apps->len; i++) {
		LsApp *a = g_ptr_array_index(s->apps, i);
		if (!strcmp(a->name, name)) {
			g_free(a->command);
			a->command = g_strdup(command);
			return;
		}
	}
	LsApp *a = g_new0(LsApp, 1);
	a->name = g_strdup(name);
	a->command = g_strdup(command);
	g_ptr_array_add(s->apps, a);
}

/* combos are normalised when possible; invalid ones are kept verbatim so
 * validate() can report them */
void
ls_settings_add_bind(LsSettings *s, const char *combo, const char *action)
{
	LsBind *b = g_new0(LsBind, 1);
	char *norm = ls_combo_normalize(combo, NULL);
	b->combo = norm ? norm : g_strdup(combo);
	b->action = g_strdup(action);
	g_ptr_array_add(s->binds, b);
}

void
ls_settings_add_gesture(LsSettings *s, const char *gesture, const char *action)
{
	LsBind *b = g_new0(LsBind, 1);
	b->combo = g_ascii_strdown(gesture, -1);
	b->action = g_strdup(action);
	g_ptr_array_add(s->gestures, b);
}

gboolean
ls_gesture_parse(const char *gesture, guint *fingers, const char **ctype)
{
	static const struct { const char *suffix, *ctype; gboolean pinch; } dirs[] = {
		{ "left", "GestSwipeLeft", FALSE }, { "right", "GestSwipeRight", FALSE },
		{ "up", "GestSwipeUp", FALSE }, { "down", "GestSwipeDown", FALSE },
		{ "in", "GestPinchIn", TRUE }, { "out", "GestPinchOut", TRUE },
	};
	gboolean pinch;
	const char *p;

	if (!gesture)
		return FALSE;
	if (g_str_has_prefix(gesture, "swipe"))
		pinch = FALSE, p = gesture + 5;
	else if (g_str_has_prefix(gesture, "pinch"))
		pinch = TRUE, p = gesture + 5;
	else
		return FALSE;
	if ((p[0] != '3' && p[0] != '4') || p[1] != '-')
		return FALSE;
	for (gsize i = 0; i < G_N_ELEMENTS(dirs); i++)
		if (dirs[i].pinch == pinch && !strcmp(p + 2, dirs[i].suffix)) {
			if (fingers) *fingers = p[0] - '0';
			if (ctype) *ctype = dirs[i].ctype;
			return TRUE;
		}
	return FALSE;
}

const char *
ls_settings_app_command(const LsSettings *s, const char *name)
{
	for (guint i = 0; i < s->apps->len; i++) {
		LsApp *a = g_ptr_array_index(s->apps, i);
		if (!strcmp(a->name, name))
			return a->command;
	}
	return NULL;
}

static void
set_str(char **dst, GKeyFile *kf, const char *group, const char *key)
{
	g_autofree char *v = g_key_file_get_string(kf, group, key, NULL);
	if (v) {
		g_free(*dst);
		*dst = g_strdup(g_strstrip(v));
	}
}

static void
set_int(int *dst, GKeyFile *kf, const char *group, const char *key)
{
	g_autoptr(GError) e = NULL;
	int v = g_key_file_get_integer(kf, group, key, &e);
	if (!e)
		*dst = v;
}

LsSettings *
ls_settings_from_keyfile(GKeyFile *kf, GError **err)
{
	LsSettings *s = ls_settings_new();
	g_auto(GStrv) keys = NULL;

	set_str(&s->source, kf, "lattice", "source");
	keys = g_key_file_get_keys(kf, "apps", NULL, NULL);
	for (char **k = keys; k && *k; k++) {
		g_autofree char *v = g_key_file_get_string(kf, "apps", *k, NULL);
		ls_settings_add_app(s, *k, v ? g_strstrip(v) : "");
	}
	g_strfreev(keys);
	keys = g_key_file_get_keys(kf, "keybinds", NULL, NULL);
	for (char **k = keys; k && *k; k++) {
		g_autofree char *v = g_key_file_get_string(kf, "keybinds", *k, NULL);
		ls_settings_add_bind(s, *k, v ? g_strstrip(v) : "");
	}
	g_strfreev(keys);
	keys = g_key_file_get_keys(kf, "gestures", NULL, NULL);
	for (char **k = keys; k && *k; k++) {
		g_autofree char *v = g_key_file_get_string(kf, "gestures", *k, NULL);
		ls_settings_add_gesture(s, *k, v ? g_strstrip(v) : "");
	}
	set_int(&s->borderpx, kf, "appearance", "borderpx");
	set_int(&s->sloppyfocus, kf, "appearance", "sloppyfocus");
	set_str(&s->rootcolor, kf, "appearance", "rootcolor");
	set_str(&s->bordercolor, kf, "appearance", "bordercolor");
	set_str(&s->focuscolor, kf, "appearance", "focuscolor");
	set_str(&s->urgentcolor, kf, "appearance", "urgentcolor");
	set_str(&s->xkb_layout, kf, "input", "xkb_layout");
	set_str(&s->xkb_options, kf, "input", "xkb_options");
	set_int(&s->repeat_rate, kf, "input", "repeat_rate");
	set_int(&s->repeat_delay, kf, "input", "repeat_delay");
	set_int(&s->tap_to_click, kf, "input", "tap_to_click");
	set_int(&s->natural_scrolling, kf, "input", "natural_scrolling");
	set_int(&s->tap_and_drag, kf, "input", "tap_and_drag");
	set_int(&s->disable_while_typing, kf, "input", "disable_while_typing");
	set_int(&s->clickfinger, kf, "input", "clickfinger");
	{
		g_autoptr(GError) e = NULL;
		double v = g_key_file_get_double(kf, "input", "accel_speed", &e);
		if (!e)
			s->accel_speed = v;
	}
	return s;
}

GKeyFile *
ls_settings_to_keyfile(const LsSettings *s, gboolean binds_and_apps_only)
{
	GKeyFile *kf = g_key_file_new();

	if (!binds_and_apps_only) {
		g_key_file_set_string(kf, "lattice", "source", s->source);
		g_key_file_set_integer(kf, "lattice", "version", 1);
	}
	for (guint i = 0; i < s->apps->len; i++) {
		LsApp *a = g_ptr_array_index(s->apps, i);
		g_key_file_set_string(kf, "apps", a->name, a->command);
	}
	for (guint i = 0; i < s->binds->len; i++) {
		LsBind *b = g_ptr_array_index(s->binds, i);
		g_key_file_set_string(kf, "keybinds", b->combo, b->action);
	}
	for (guint i = 0; i < s->gestures->len; i++) {
		LsBind *b = g_ptr_array_index(s->gestures, i);
		g_key_file_set_string(kf, "gestures", b->combo, b->action);
	}
	if (binds_and_apps_only)
		return kf;
	g_key_file_set_integer(kf, "appearance", "borderpx", s->borderpx);
	g_key_file_set_integer(kf, "appearance", "sloppyfocus", s->sloppyfocus);
	g_key_file_set_string(kf, "appearance", "rootcolor", s->rootcolor);
	g_key_file_set_string(kf, "appearance", "bordercolor", s->bordercolor);
	g_key_file_set_string(kf, "appearance", "focuscolor", s->focuscolor);
	g_key_file_set_string(kf, "appearance", "urgentcolor", s->urgentcolor);
	g_key_file_set_string(kf, "input", "xkb_layout", s->xkb_layout);
	g_key_file_set_string(kf, "input", "xkb_options", s->xkb_options);
	g_key_file_set_integer(kf, "input", "repeat_rate", s->repeat_rate);
	g_key_file_set_integer(kf, "input", "repeat_delay", s->repeat_delay);
	g_key_file_set_integer(kf, "input", "tap_to_click", s->tap_to_click);
	g_key_file_set_integer(kf, "input", "natural_scrolling", s->natural_scrolling);
	g_key_file_set_integer(kf, "input", "tap_and_drag", s->tap_and_drag);
	g_key_file_set_integer(kf, "input", "disable_while_typing", s->disable_while_typing);
	g_key_file_set_integer(kf, "input", "clickfinger", s->clickfinger);
	{
		char buf[G_ASCII_DTOSTR_BUF_SIZE];
		g_key_file_set_value(kf, "input", "accel_speed", g_ascii_formatd(buf, sizeof buf, "%.2f", s->accel_speed));
	}
	return kf;
}

LsSettings *
ls_settings_defaults(void)
{
	g_autofree char *path = g_build_filename(ls_data_dir(), "defaults.conf", NULL);
	g_autoptr(GKeyFile) kf = g_key_file_new();

	if (!g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
		g_warning("lattice-settings: cannot read %s", path);
		return ls_settings_new();
	}
	return ls_settings_from_keyfile(kf, NULL);
}

LsSettings *
ls_settings_load(const char *path, GError **err)
{
	g_autoptr(GKeyFile) kf = g_key_file_new();
	g_autoptr(GError) e = NULL;

	if (!g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, &e)) {
		if (g_error_matches(e, G_FILE_ERROR, G_FILE_ERROR_NOENT))
			return ls_settings_defaults();
		g_propagate_error(err, g_steal_pointer(&e));
		return NULL;
	}
	return ls_settings_from_keyfile(kf, err);
}

gboolean
ls_settings_save(const LsSettings *s, const char *path, GError **err)
{
	g_autoptr(GKeyFile) kf = ls_settings_to_keyfile(s, FALSE);
	g_autofree char *dir = g_path_get_dirname(path);

	g_mkdir_with_parents(dir, 0755);
	return g_key_file_save_to_file(kf, path, err);
}

gboolean
ls_settings_equal(const LsSettings *a, const LsSettings *b)
{
	g_autoptr(GKeyFile) ka = ls_settings_to_keyfile(a, FALSE);
	g_autoptr(GKeyFile) kb = ls_settings_to_keyfile(b, FALSE);
	g_autofree char *ta = g_key_file_to_data(ka, NULL, NULL);
	g_autofree char *tb = g_key_file_to_data(kb, NULL, NULL);
	return !strcmp(ta, tb);
}

static gboolean
valid_color(const char *c)
{
	if (!c || strlen(c) != 7 || c[0] != '#')
		return FALSE;
	for (int i = 1; i < 7; i++)
		if (!g_ascii_isxdigit(c[i]))
			return FALSE;
	return TRUE;
}

GPtrArray *
ls_settings_validate(const LsSettings *s)
{
	GPtrArray *msgs = g_ptr_array_new_with_free_func(g_free);
	g_autoptr(GHashTable) seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
	const char *colors[] = { s->rootcolor, s->bordercolor, s->focuscolor, s->urgentcolor };
	const char *cnames[] = { "Background", "Border", "Focused border", "Urgent border" };

	g_autoptr(GHashTable) macros = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);

	if (!ls_layout_valid(s->xkb_layout, s->xkb_options))
		g_ptr_array_add(msgs, g_strdup_printf(
			"Keyboard layout \"%s\" with options \"%s\" is not valid — lattice would not start",
			s->xkb_layout ? s->xkb_layout : "", s->xkb_options ? s->xkb_options : ""));
	for (guint i = 0; i < s->apps->len; i++) {
		LsApp *a = g_ptr_array_index(s->apps, i);
		char *m = ls_app_macro(a->name);
		const char *other = g_hash_table_lookup(macros, m);
		if (!a->command || !*g_strstrip(a->command))
			g_ptr_array_add(msgs, g_strdup_printf("App \"%s\" has no command", a->name));
		if (other) {
			g_ptr_array_add(msgs, g_strdup_printf(
				"Apps \"%s\" and \"%s\" are too similar — rename one", other, a->name));
			g_free(m);
		} else {
			g_hash_table_insert(macros, m, g_strdup(a->name));
		}
	}
	for (guint i = 0; i < s->binds->len; i++) {
		LsBind *b = g_ptr_array_index(s->binds, i);
		g_autoptr(GError) e = NULL;
		g_autofree char *norm = ls_combo_normalize(b->combo, &e);
		g_autofree char *func = NULL, *arg = NULL, *key = NULL, *id = NULL;
		guint mods;
		const char *first;

		if (!norm) {
			g_ptr_array_add(msgs, g_strdup(e->message));
			continue;
		}
		ls_combo_split(norm, &mods, &key, NULL);
		id = ls_key_identity(mods, key, s->xkb_layout, s->xkb_options);
		first = g_hash_table_lookup(seen, id);
		if (first) {
			g_ptr_array_add(msgs, !strcmp(first, norm)
				? g_strdup_printf("%s is bound more than once", norm)
				: g_strdup_printf("%s and %s are the same key — only one can be bound", first, norm));
			continue;
		}
		g_hash_table_insert(seen, g_steal_pointer(&id), g_strdup(norm));
		if (!ls_action_parse(b->action, &func, &arg, &e)) {
			g_ptr_array_add(msgs, g_strdup_printf("%s: %s", norm, e->message));
			continue;
		}
		if (!strcmp(func, "spawn") && !ls_settings_app_command(s, arg))
			g_ptr_array_add(msgs, g_strdup_printf(
				"%s opens app \"%s\", which is not in the Apps list", norm, arg));
	}
	for (int i = 0; i < 4; i++)
		if (!valid_color(colors[i]))
			g_ptr_array_add(msgs, g_strdup_printf(
				"%s colour \"%s\" is not #rrggbb", cnames[i], colors[i] ? colors[i] : ""));
	if (s->borderpx < 0 || s->borderpx > 50)
		g_ptr_array_add(msgs, g_strdup("Border width must be 0–50"));
	{
		g_autoptr(GHashTable) gseen = g_hash_table_new(g_str_hash, g_str_equal);
		for (guint i = 0; i < s->gestures->len; i++) {
			LsBind *b = g_ptr_array_index(s->gestures, i);
			g_autoptr(GError) e = NULL;
			g_autofree char *func = NULL, *arg = NULL;
			if (!ls_gesture_parse(b->combo, NULL, NULL)) {
				g_ptr_array_add(msgs, g_strdup_printf(
					"\"%s\" is not a gesture (use swipe3-left … swipe4-down, pinch3-in … pinch4-out)", b->combo));
				continue;
			}
			if (g_hash_table_contains(gseen, b->combo)) {
				g_ptr_array_add(msgs, g_strdup_printf("Gesture %s is set more than once", b->combo));
				continue;
			}
			g_hash_table_add(gseen, b->combo);
			if (!ls_action_parse(b->action, &func, &arg, &e))
				g_ptr_array_add(msgs, g_strdup_printf("Gesture %s: %s", b->combo, e->message));
			else if (!strcmp(func, "spawn") && !ls_settings_app_command(s, arg))
				g_ptr_array_add(msgs, g_strdup_printf(
					"Gesture %s opens app \"%s\", which is not in the Apps list", b->combo, arg));
		}
	}
	if (s->accel_speed < -1.0 || s->accel_speed > 1.0)
		g_ptr_array_add(msgs, g_strdup("Pointer speed must be between -1 and 1"));
	if (s->repeat_rate <= 0 || s->repeat_delay <= 0)
		g_ptr_array_add(msgs, g_strdup("Key repeat rate and delay must be positive"));
	return msgs;
}
