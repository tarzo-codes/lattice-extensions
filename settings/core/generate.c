/* generate.c — C text for the config.h regions managed by lattice-settings.
 * The output format is canonical: lattice's config.h regions are exactly
 * what ls_generate_region() produces for the default settings. */
#include <stdlib.h>
#include <string.h>
#include "generate.h"
#include "keys.h"

const char *const ls_region_names[] = { "appearance", "input", "apps", "keys", "buttons", "gestures", NULL };

static GQuark
ls_gen_error_quark(void)
{
	return g_quark_from_static_string("ls-generate-error");
}

char *
ls_c_escape(const char *s)
{
	GString *out = g_string_new(NULL);
	for (const char *p = s; p && *p; p++) {
		switch (*p) {
		case '\\': g_string_append(out, "\\\\"); break;
		case '"':  g_string_append(out, "\\\""); break;
		case '\n': g_string_append(out, "\\n"); break;
		case '\t': g_string_append(out, "\\t"); break;
		case '?':  g_string_append(out, "\\?"); break; /* no trigraphs */
		default:
			if ((unsigned char)*p < 0x20)
				g_string_append_printf(out, "\\%03o", (unsigned char)*p);
			else
				g_string_append_c(out, *p);
		}
	}
	return g_string_free(out, FALSE);
}

/* C identifier suffix for an app name: uppercase, non-alnum → '_' */
char *
ls_app_macro(const char *name)
{
	char *m = g_ascii_strup(name, -1);
	for (char *p = m; *p; p++)
		if (!g_ascii_isalnum(*p))
			*p = '_';
	return m;
}

static gboolean
parse_int(const char *s, long lo, long hi, long *out)
{
	char *end;
	long v;
	if (!s || !*s)
		return FALSE;
	v = strtol(s, &end, 10);
	if (*end || v < lo || v > hi)
		return FALSE;
	*out = v;
	return TRUE;
}

gboolean
ls_action_parse(const char *action, char **func, char **arg, GError **err)
{
	static const char *const noarg[] = { "zoom", "killclient", "togglefloating",
		"togglefullscreen", "togglemonocle", "quit", NULL };
	static const char *const tagfns[] = { "view", "tag", "toggleview", "toggletag", NULL };
	const char *colon = action ? strchr(action, ':') : NULL;
	g_autofree char *f = colon ? g_strndup(action, colon - action) : g_strdup(action ? action : "");
	const char *a = colon ? colon + 1 : NULL;
	long n;
	char *end;

	if (g_strv_contains(noarg, f) && !a)
		goto ok;
	if ((!strcmp(f, "spawn") || !strcmp(f, "exec"))) {
		if (!a || !*a) {
			g_set_error(err, ls_gen_error_quark(), 1, "\"%s\" needs %s", f,
				!strcmp(f, "spawn") ? "an app name" : "a command");
			return FALSE;
		}
		goto ok;
	}
	if (g_strv_contains(tagfns, f)) {
		if (a && (!strcmp(a, "all") || parse_int(a, 1, 9, &n)))
			goto ok;
		if (a && !strcmp(f, "view") && !strcmp(a, "last"))
			goto ok;
		g_set_error(err, ls_gen_error_quark(), 2, "\"%s\" needs a tag 1–9 or \"all\"", f);
		return FALSE;
	}
	if (!strcmp(f, "viewrel") || !strcmp(f, "tagrel")) {
		if (a && (!strcmp(a, "+1") || !strcmp(a, "-1")))
			goto ok;
		g_set_error(err, ls_gen_error_quark(), 8, "\"%s\" needs +1 (next tag) or -1 (previous tag)", f);
		return FALSE;
	}
	if (!strcmp(f, "focusstack") || !strcmp(f, "incnmaster")) {
		if (a && parse_int(a, -9, 9, &n) && n != 0)
			goto ok;
		g_set_error(err, ls_gen_error_quark(), 3, "\"%s\" needs a number like +1 or -1", f);
		return FALSE;
	}
	if (!strcmp(f, "setmfact")) {
		double d = a ? g_ascii_strtod(a, &end) : 0;
		if (a && *a && !*end && d != 0 && d > -0.95 && d < 0.95)
			goto ok;
		g_set_error(err, ls_gen_error_quark(), 4, "\"setmfact\" needs a change like +0.05");
		return FALSE;
	}
	if (!strcmp(f, "focusmon") || !strcmp(f, "tagmon")) {
		if (a && (!strcmp(a, "left") || !strcmp(a, "right") || !strcmp(a, "up") || !strcmp(a, "down")))
			goto ok;
		g_set_error(err, ls_gen_error_quark(), 5, "\"%s\" needs left, right, up or down", f);
		return FALSE;
	}
	if (!strcmp(f, "chvt")) {
		if (a && parse_int(a, 1, 12, &n))
			goto ok;
		g_set_error(err, ls_gen_error_quark(), 6, "\"chvt\" needs a number 1–12");
		return FALSE;
	}
	g_set_error(err, ls_gen_error_quark(), 7, "unknown action \"%s\"", action ? action : "");
	return FALSE;
ok:
	if (func) *func = g_steal_pointer(&f);
	if (arg) *arg = g_strdup(a);
	return TRUE;
}

/* C function name and argument for an action; FALSE if invalid */
static gboolean
action_c(const char *action, char **cfunc, char **argc)
{
	g_autofree char *f = NULL, *a = NULL;

	if (!ls_action_parse(action, &f, &a, NULL))
		return FALSE;
	*cfunc = g_strdup(f);
	if (!strcmp(f, "spawn")) {
		g_autofree char *m = ls_app_macro(a);
		*argc = g_strdup_printf("SHCMD(APP_%s)", m);
	} else if (!strcmp(f, "exec")) {
		g_autofree char *e = ls_c_escape(a);
		g_free(*cfunc);
		*cfunc = g_strdup("spawn");
		*argc = g_strdup_printf("SHCMD(\"%s\")", e);
	} else if (!strcmp(f, "view") || !strcmp(f, "tag") || !strcmp(f, "toggleview") || !strcmp(f, "toggletag")) {
		*argc = !strcmp(a, "all") ? g_strdup("{.ui = ~0}")
			: !strcmp(a, "last") ? g_strdup("{.ui = 0}")
			: g_strdup_printf("{.ui = 1 << %d}", atoi(a) - 1);
	} else if (!strcmp(f, "focusstack") || !strcmp(f, "incnmaster")
			|| !strcmp(f, "viewrel") || !strcmp(f, "tagrel")) {
		*argc = g_strdup_printf("{.i = %+d}", atoi(a));
	} else if (!strcmp(f, "setmfact")) {
		char buf[G_ASCII_DTOSTR_BUF_SIZE];
		double d = g_ascii_strtod(a, NULL);
		g_ascii_formatd(buf, sizeof buf, "%.2f", d < 0 ? -d : d);
		*argc = g_strdup_printf("{.f = %c%sf}", d < 0 ? '-' : '+', buf);
	} else if (!strcmp(f, "focusmon") || !strcmp(f, "tagmon")) {
		g_autofree char *up = g_ascii_strup(a, -1);
		*argc = g_strdup_printf("{.i = WLR_DIRECTION_%s}", up);
	} else if (!strcmp(f, "chvt")) {
		*argc = g_strdup_printf("{.ui = %d}", atoi(a));
	} else {
		*argc = g_strdup("{0}");
	}
	return TRUE;
}

/* "{ MODS, XKB_KEY_x, func, ARG }" line for one key bind; NULL if invalid */
static char *
bind_line(const LsBind *b)
{
	guint mods;
	g_autofree char *key = NULL, *mc = NULL, *cf = NULL, *ca = NULL;

	if (!ls_combo_split(b->combo, &mods, &key, NULL) || !action_c(b->action, &cf, &ca))
		return NULL;
	/* lattice checks the unshifted and the shifted keysym, so the key is
	 * emitted as written whatever the layout */
	mc = ls_mods_c(mods);
	return g_strdup_printf("\t{ %s, XKB_KEY_%s, %s, %s },\n", mc, key, cf, ca);
}

/* "{ FINGERS, GestType, func, ARG }" line for one gesture; NULL if invalid */
static char *
gesture_line(const LsBind *b)
{
	guint fingers;
	const char *ctype;
	g_autofree char *cf = NULL, *ca = NULL;

	if (!ls_gesture_parse(b->combo, &fingers, &ctype) || !action_c(b->action, &cf, &ca))
		return NULL;
	return g_strdup_printf("\t{ %u, %s, %s, %s },\n", fingers, ctype, cf, ca);
}

static unsigned int
hexcolor(const char *c)
{
	return c && c[0] == '#' ? (unsigned int)strtoul(c + 1, NULL, 16) : 0;
}

char *
ls_generate_region(const LsSettings *s, const char *name)
{
	GString *o = g_string_new(NULL);

	if (!strcmp(name, "appearance")) {
		g_string_append_printf(o, "static const int sloppyfocus = %d;\n", s->sloppyfocus ? 1 : 0);
		g_string_append_printf(o, "static const unsigned int borderpx = %d;\n", s->borderpx);
		g_string_append_printf(o, "static const float rootcolor[] = COLOR(0x%06xff);\n", hexcolor(s->rootcolor));
		g_string_append_printf(o, "static const float bordercolor[] = COLOR(0x%06xff);\n", hexcolor(s->bordercolor));
		g_string_append_printf(o, "static const float focuscolor[] = COLOR(0x%06xff);\n", hexcolor(s->focuscolor));
		g_string_append_printf(o, "static const float urgentcolor[] = COLOR(0x%06xff);\n", hexcolor(s->urgentcolor));
	} else if (!strcmp(name, "input")) {
		g_autofree char *lay = ls_c_escape(s->xkb_layout);
		g_autofree char *eopt = ls_c_escape(s->xkb_options);
		g_autofree char *opt = *eopt ? g_strdup_printf("\"%s\"", eopt) : g_strdup("NULL");
		g_string_append_printf(o, "static const struct xkb_rule_names xkb_rules = { .layout = \"%s\", .options = %s };\n", lay, opt);
		g_string_append_printf(o, "static const int repeat_rate = %d;\n", s->repeat_rate);
		g_string_append_printf(o, "static const int repeat_delay = %d;\n", s->repeat_delay);
		g_string_append_printf(o, "static const int tap_to_click = %d;\n", s->tap_to_click ? 1 : 0);
		g_string_append_printf(o, "static const int tap_and_drag = %d;\n", s->tap_and_drag ? 1 : 0);
		g_string_append_printf(o, "static const int natural_scrolling = %d;\n", s->natural_scrolling ? 1 : 0);
		g_string_append_printf(o, "static const int disable_while_typing = %d;\n", s->disable_while_typing ? 1 : 0);
		g_string_append_printf(o, "static const enum libinput_config_click_method click_method = %s;\n",
			s->clickfinger ? "LIBINPUT_CONFIG_CLICK_METHOD_CLICKFINGER" : "LIBINPUT_CONFIG_CLICK_METHOD_BUTTON_AREAS");
		{
			char buf[G_ASCII_DTOSTR_BUF_SIZE];
			g_string_append_printf(o, "static const double accel_speed = %s;\n",
				g_ascii_formatd(buf, sizeof buf, "%.2f", s->accel_speed));
		}
	} else if (!strcmp(name, "apps")) {
		for (guint i = 0; i < s->apps->len; i++) {
			LsApp *a = g_ptr_array_index(s->apps, i);
			g_autofree char *m = ls_app_macro(a->name);
			g_autofree char *e = ls_c_escape(a->command);
			g_string_append_printf(o, "#define APP_%s \"%s\"\n", m, e);
		}
	} else if (!strcmp(name, "keys")) {
		for (guint i = 0; i < s->binds->len; i++) {
			g_autofree char *l = bind_line(g_ptr_array_index(s->binds, i));
			if (l)
				g_string_append(o, l);
		}
	} else if (!strcmp(name, "gestures")) {
		for (guint i = 0; i < s->gestures->len; i++) {
			g_autofree char *l = gesture_line(g_ptr_array_index(s->gestures, i));
			if (l)
				g_string_append(o, l);
		}
	} else if (!strcmp(name, "buttons")) {
		g_string_append(o,
			"\t{ MODKEY, BTN_LEFT, moveresize, {.ui = CurMove} },\n"
			"\t{ MODKEY, BTN_MIDDLE, togglefloating, {0} },\n"
			"\t{ MODKEY, BTN_RIGHT, moveresize, {.ui = CurResize} },\n");
	}
	return g_string_free(o, FALSE);
}

static const struct { const char *app; const char *label; } app_labels[] = {
	{ "terminal", "Open terminal" }, { "launcher", "Open app launcher" },
	{ "filemanager", "Open file manager" }, { "browser", "Open browser" },
	{ "settings", "Open Lattice Settings" }, { "lock", "Lock screen" },
};

char *
ls_action_describe(const char *action)
{
	g_autofree char *f = NULL, *a = NULL;

	if (!ls_action_parse(action, &f, &a, NULL))
		return g_strdup_printf("Invalid: %s", action ? action : "");
	if (!strcmp(f, "spawn")) {
		for (gsize i = 0; i < G_N_ELEMENTS(app_labels); i++)
			if (!strcmp(a, app_labels[i].app))
				return g_strdup(app_labels[i].label);
		return g_strdup_printf("Open %s", a);
	}
	if (!strcmp(f, "exec")) return g_strdup_printf("Run: %s", a);
	if (!strcmp(f, "view")) return !strcmp(a, "all") ? g_strdup("Show all tags")
		: !strcmp(a, "last") ? g_strdup("Go back to previous tags") : g_strdup_printf("Go to tag %s", a);
	if (!strcmp(f, "viewrel")) return g_strdup(a[0] == '-' ? "Go to previous tag" : "Go to next tag");
	if (!strcmp(f, "tagrel")) return g_strdup(a[0] == '-' ? "Move window to previous tag" : "Move window to next tag");
	if (!strcmp(f, "tag")) return !strcmp(a, "all") ? g_strdup("Put window on all tags") : g_strdup_printf("Send window to tag %s", a);
	if (!strcmp(f, "toggleview")) return g_strdup_printf("Also show tag %s", a);
	if (!strcmp(f, "toggletag")) return g_strdup_printf("Also put window on tag %s", a);
	if (!strcmp(f, "focusstack")) return g_strdup(atoi(a) > 0 ? "Focus next window" : "Focus previous window");
	if (!strcmp(f, "incnmaster")) return g_strdup(atoi(a) > 0 ? "More windows in main area" : "Fewer windows in main area");
	if (!strcmp(f, "setmfact")) return g_strdup(a[0] == '-' ? "Shrink main area" : "Grow main area");
	if (!strcmp(f, "focusmon")) return g_strdup_printf("Focus monitor %s", a);
	if (!strcmp(f, "tagmon")) return g_strdup_printf("Move window to monitor %s", a);
	if (!strcmp(f, "chvt")) return g_strdup_printf("Switch to console %s", a);
	if (!strcmp(f, "zoom")) return g_strdup("Swap with main window");
	if (!strcmp(f, "killclient")) return g_strdup("Close window");
	if (!strcmp(f, "togglefloating")) return g_strdup("Float / tile window");
	if (!strcmp(f, "togglefullscreen")) return g_strdup("Fullscreen");
	if (!strcmp(f, "togglemonocle")) return g_strdup("Maximize (monocle layout)");
	if (!strcmp(f, "quit")) return g_strdup("Log out of lattice");
	return g_strdup(action);
}
