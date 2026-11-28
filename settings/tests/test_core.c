/* test_core.c — unit tests for the lattice-settings core (GLib g_test) */
#include <string.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "settings.h"
#include "keys.h"
#include "generate.h"

static char *
find_line(const char *text, const char *needle)
{
	char **lines = g_strsplit(text, "\n", -1);
	char *found = NULL;
	for (char **l = lines; *l; l++)
		if (strstr(*l, needle)) { found = g_strdup(*l); break; }
	g_strfreev(lines);
	return found;
}

static void
test_defaults_roundtrip(void)
{
	LsSettings *d = ls_settings_defaults();
	g_autofree char *dir = g_dir_make_tmp("ls-test-XXXXXX", NULL);
	g_autofree char *path = g_build_filename(dir, "lattice.conf", NULL);
	g_autoptr(GError) err = NULL;

	g_assert_cmpuint(d->binds->len, ==, 92);
	g_assert_true(ls_settings_save(d, path, &err));
	g_assert_no_error(err);
	LsSettings *back = ls_settings_load(path, &err);
	g_assert_no_error(err);
	g_assert_true(ls_settings_equal(d, back));
	ls_settings_free(d);
	ls_settings_free(back);
}

static void
test_load_missing_gives_defaults(void)
{
	g_autoptr(GError) err = NULL;
	LsSettings *s = ls_settings_load("/nonexistent/lattice.conf", &err);
	LsSettings *d = ls_settings_defaults();
	g_assert_no_error(err);
	g_assert_true(ls_settings_equal(s, d));
	ls_settings_free(s);
	ls_settings_free(d);
}

static void
test_combo_normalize(void)
{
	g_autoptr(GError) err = NULL;
	g_autofree char *a = ls_combo_normalize("alt+SUPER+1", &err);
	g_assert_no_error(err);
	g_assert_cmpstr(a, ==, "Super+Alt+1");
	g_autofree char *b = ls_combo_normalize("shift+ctrl+super+RETURN", &err);
	g_assert_cmpstr(b, ==, "Super+Ctrl+Shift+Return");
	g_autofree char *c = ls_combo_normalize("Super+Q", &err);
	g_assert_cmpstr(c, ==, "Super+q");
	g_autofree char *bad = ls_combo_normalize("Super+Bogus", &err);
	g_assert_null(bad);
	g_assert_nonnull(err);
	g_clear_error(&err);
	g_autofree char *bad2 = ls_combo_normalize("Hyper+a", &err);
	g_assert_null(bad2);
	g_assert_nonnull(err);
}

static void
test_shift_keysym(void)
{
	LsSettings *s = ls_settings_new();
	ls_settings_add_bind(s, "Super+Shift+n", "zoom");
	ls_settings_add_bind(s, "Super+Shift+comma", "killclient");
	ls_settings_add_bind(s, "Super+Ctrl+Shift+1", "toggletag:1");
	g_autofree char *keys = ls_generate_region(s, "keys");
	g_autofree char *l1 = find_line(keys, "zoom");
	g_autofree char *l2 = find_line(keys, "killclient");
	g_autofree char *l3 = find_line(keys, "toggletag");
	/* lattice matches a key's unshifted and shifted keysym, so the key is
	 * emitted as written: layout independent */
	g_assert_nonnull(strstr(l1, "MODKEY|WLR_MODIFIER_SHIFT, XKB_KEY_n,"));
	g_assert_nonnull(strstr(l2, "XKB_KEY_comma,"));
	g_assert_nonnull(strstr(l3, "XKB_KEY_1,"));
	ls_settings_free(s);
}

static void
test_escape_command(void)
{
	LsSettings *s = ls_settings_new();
	ls_settings_add_bind(s, "Super+x", "exec:notify-send \"a\\b\"");
	g_autofree char *keys = ls_generate_region(s, "keys");
	g_assert_nonnull(strstr(keys, "SHCMD(\"notify-send \\\"a\\\\b\\\"\")"));
	g_autofree char *e = ls_c_escape("tab\there\nnl");
	g_assert_cmpstr(e, ==, "tab\\there\\nnl");
	ls_settings_free(s);
}

static void
test_duplicate_normalized(void)
{
	LsSettings *s = ls_settings_new();
	ls_settings_add_bind(s, "Alt+Super+1", "view:1");
	ls_settings_add_bind(s, "Super+Alt+1", "tag:1");
	g_autoptr(GPtrArray) msgs = ls_settings_validate(s);
	g_assert_cmpuint(msgs->len, ==, 1);
	g_assert_nonnull(strstr(g_ptr_array_index(msgs, 0), "Super+Alt+1"));
	ls_settings_free(s);
}

static void
test_validate_unknown_action(void)
{
	LsSettings *s = ls_settings_new();
	ls_settings_add_bind(s, "Super+a", "frobnicate");
	ls_settings_add_bind(s, "Super+b", "view:12");
	ls_settings_add_bind(s, "Super+c", "exec:");
	g_autoptr(GPtrArray) msgs = ls_settings_validate(s);
	g_assert_cmpuint(msgs->len, ==, 3);
	ls_settings_free(s);
}

static void
test_validate_missing_app(void)
{
	LsSettings *s = ls_settings_new();
	ls_settings_add_bind(s, "Super+a", "spawn:nope");
	g_autoptr(GPtrArray) msgs = ls_settings_validate(s);
	g_assert_cmpuint(msgs->len, ==, 1);
	g_assert_nonnull(strstr(g_ptr_array_index(msgs, 0), "nope"));
	ls_settings_free(s);
}

static void
test_defaults_valid(void)
{
	LsSettings *d = ls_settings_defaults();
	g_autoptr(GPtrArray) msgs = ls_settings_validate(d);
	g_assert_cmpuint(msgs->len, ==, 0);
	ls_settings_free(d);
}

static void
test_describe(void)
{
	g_autofree char *a = ls_action_describe("spawn:terminal");
	g_autofree char *b = ls_action_describe("tag:3");
	g_autofree char *c = ls_action_describe("view:all");
	g_assert_cmpstr(a, ==, "Open terminal");
	g_assert_cmpstr(b, ==, "Send window to tag 3");
	g_assert_cmpstr(c, ==, "Show all tags");
}

static char *
region_from(const char *text, const char *name)
{
	g_autofree char *b = g_strdup_printf("/* lattice-settings:begin %s */\n", name);
	g_autofree char *e = g_strdup_printf("/* lattice-settings:end %s */", name);
	const char *p = strstr(text, b), *q;
	if (!p) return NULL;
	p += strlen(b);
	q = strstr(p, e);
	return q ? g_strndup(p, q - p) : NULL;
}

static void
test_defaults_match_lattice(void)
{
	const char *src = g_getenv("LATTICE_SRC");
	if (!src) { g_test_skip("LATTICE_SRC not set"); return; }
	g_autofree char *path = g_build_filename(src, "config.h", NULL);
	g_autofree char *text = NULL;
	g_assert_true(g_file_get_contents(path, &text, NULL, NULL));
	LsSettings *d = ls_settings_defaults();
	for (const char *const *n = ls_region_names; *n; n++) {
		g_autofree char *want = region_from(text, *n);
		g_autofree char *got = ls_generate_region(d, *n);
		g_assert_nonnull(want);
		g_assert_cmpstr(got, ==, want);
	}
	ls_settings_free(d);
}

static void
test_validate_bad_layout(void)
{
	LsSettings *s = ls_settings_new();
	g_free(s->xkb_layout);
	s->xkb_layout = g_strdup("uss");
	g_autoptr(GPtrArray) msgs = ls_settings_validate(s);
	g_assert_cmpuint(msgs->len, ==, 1);
	g_assert_nonnull(strstr(g_ptr_array_index(msgs, 0), "uss"));
	ls_settings_free(s);
}

static void
test_shift_keysym_layout_aware(void)
{
	LsSettings *s = ls_settings_new();
	ls_settings_add_bind(s, "Super+Shift+Tab", "zoom");
	ls_settings_add_bind(s, "Super+Shift+KP_1", "killclient");
	g_autofree char *keys = ls_generate_region(s, "keys");
	g_autofree char *l1 = find_line(keys, "zoom");
	g_autofree char *l2 = find_line(keys, "killclient");
	g_assert_nonnull(strstr(l1, "XKB_KEY_Tab,"));
	g_assert_nonnull(strstr(l2, "XKB_KEY_KP_1,"));

	/* German layout: keys stay as written, no US shift table */
	LsSettings *de = ls_settings_new();
	g_free(de->xkb_layout);
	de->xkb_layout = g_strdup("de");
	ls_settings_add_bind(de, "Super+Shift+comma", "zoom");
	ls_settings_add_bind(de, "Super+Shift+udiaeresis", "killclient");
	g_autofree char *dk = ls_generate_region(de, "keys");
	g_autofree char *d1 = find_line(dk, "zoom");
	g_autofree char *d2 = find_line(dk, "killclient");
	g_assert_nonnull(strstr(d1, "XKB_KEY_comma,"));
	g_assert_nonnull(strstr(d2, "XKB_KEY_udiaeresis,"));
	ls_settings_free(s);
	ls_settings_free(de);
}

static void
test_duplicate_same_keysym(void)
{
	LsSettings *s = ls_settings_new();
	ls_settings_add_bind(s, "Super+Shift+1", "view:1");
	ls_settings_add_bind(s, "Super+Shift+exclam", "tag:1");     /* same physical key */
	ls_settings_add_bind(s, "Super+Shift+KP_1", "toggleview:1"); /* keypad: different key */
	g_autoptr(GPtrArray) msgs = ls_settings_validate(s);
	g_assert_cmpuint(msgs->len, ==, 1);
	ls_settings_free(s);
}

static void
test_validate_app_macro_collision(void)
{
	LsSettings *s = ls_settings_new();
	ls_settings_add_app(s, "my-app", "foot");
	ls_settings_add_app(s, "my_app", "kitty");
	g_autoptr(GPtrArray) msgs = ls_settings_validate(s);
	g_assert_cmpuint(msgs->len, ==, 1);
	ls_settings_free(s);
}

static void
test_combo_rejects_unnamed_keysyms(void)
{
	g_autoptr(GError) err = NULL;
	g_autofree char *a = ls_combo_normalize("Super+U1F600", &err);
	g_assert_null(a);
	g_clear_error(&err);
	g_autofree char *b = ls_combo_normalize("Super+0x12345", &err);
	g_assert_null(b);
}

void register_apply_tests(void);

int
main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/core/defaults_roundtrip", test_defaults_roundtrip);
	g_test_add_func("/core/load_missing_gives_defaults", test_load_missing_gives_defaults);
	g_test_add_func("/core/combo_normalize", test_combo_normalize);
	g_test_add_func("/core/shift_keysym", test_shift_keysym);
	g_test_add_func("/core/escape_command", test_escape_command);
	g_test_add_func("/core/duplicate_normalized", test_duplicate_normalized);
	g_test_add_func("/core/validate_unknown_action", test_validate_unknown_action);
	g_test_add_func("/core/validate_missing_app", test_validate_missing_app);
	g_test_add_func("/core/defaults_valid", test_defaults_valid);
	g_test_add_func("/core/describe", test_describe);
	g_test_add_func("/core/defaults_match_lattice", test_defaults_match_lattice);
	g_test_add_func("/core/validate_bad_layout", test_validate_bad_layout);
	g_test_add_func("/core/shift_keysym_layout_aware", test_shift_keysym_layout_aware);
	g_test_add_func("/core/duplicate_same_keysym", test_duplicate_same_keysym);
	g_test_add_func("/core/validate_app_macro_collision", test_validate_app_macro_collision);
	g_test_add_func("/core/combo_rejects_unnamed_keysyms", test_combo_rejects_unnamed_keysyms);
	register_apply_tests();
	return g_test_run();
}
