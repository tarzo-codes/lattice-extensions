/* test_apply.c — tests for splice / hand-edit check / apply / import / export */
#include <string.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <gio/gio.h>
#include "settings.h"
#include "generate.h"
#include "apply.h"
#include "porting.h"

void register_apply_tests(void);

/* a small config.h with all five regions plus surrounding hand-written text */
static char *
sample_config(const char *keys_body)
{
	GString *s = g_string_new("/* top comment */\nstatic const int snap = 32;\n");
	for (const char *const *n = ls_region_names; *n; n++) {
		g_string_append_printf(s, "/* lattice-settings:begin %s */\n", *n);
		g_string_append(s, !strcmp(*n, "keys") && keys_body ? keys_body : "OLD\n");
		g_string_append_printf(s, "/* lattice-settings:end %s */\nBETWEEN_%s\n", *n, *n);
	}
	g_string_append(s, "/* tail */\n");
	return g_string_free(s, FALSE);
}

static char *
strip_regions(const char *text)
{
	GString *o = g_string_new(NULL);
	gboolean in = FALSE;
	g_auto(GStrv) lines = g_strsplit(text, "\n", -1);
	for (char **l = lines; *l; l++) {
		if (strstr(*l, "lattice-settings:begin")) { in = TRUE; continue; }
		if (strstr(*l, "lattice-settings:end")) { in = FALSE; continue; }
		if (!in) g_string_append_printf(o, "%s\n", *l);
	}
	return g_string_free(o, FALSE);
}

static void
test_splice_replaces_only_regions(void)
{
	g_autofree char *cfg = sample_config(NULL);
	LsSettings *d = ls_settings_defaults();
	g_autoptr(GError) err = NULL;
	g_autofree char *out = ls_splice(cfg, d, &err);
	g_assert_no_error(err);
	g_autofree char *a = strip_regions(cfg), *b = strip_regions(out);
	g_assert_cmpstr(a, ==, b);
	g_autofree char *keys = ls_generate_region(d, "keys");
	g_assert_nonnull(strstr(out, keys));
	g_assert_null(strstr(out, "OLD"));
	ls_settings_free(d);
}

static void
test_splice_bad_markers(void)
{
	g_autofree char *cfg = sample_config(NULL);
	LsSettings *d = ls_settings_defaults();
	g_autoptr(GError) err = NULL;

	/* missing end keys */
	g_autofree char *missing = g_strdup(cfg);
	char *p = strstr(missing, "/* lattice-settings:end keys */");
	memcpy(p, "/* lattice-settings:xxx keys */", strlen("/* lattice-settings:end keys */"));
	g_autofree char *o1 = ls_splice(missing, d, &err);
	g_assert_null(o1);
	g_assert_nonnull(err);
	g_clear_error(&err);

	/* doubled begin apps */
	g_autofree char *doubled = g_strconcat(cfg, "/* lattice-settings:begin apps */\n", NULL);
	g_autofree char *o2 = ls_splice(doubled, d, &err);
	g_assert_null(o2);
	g_assert_nonnull(err);
	ls_settings_free(d);
}

static void
test_hand_edit_detect(void)
{
	g_autofree char *dir = g_dir_make_tmp("ls-hash-XXXXXX", NULL);
	g_autofree char *hp = g_build_filename(dir, "regions.sha256", NULL);
	g_autofree char *cfg = sample_config("\t{ MODKEY, XKB_KEY_q, killclient, {0} },\n");
	g_autoptr(GError) err = NULL;

	g_assert_true(ls_record_hashes(cfg, hp, &err));
	g_autoptr(GPtrArray) none = ls_hand_edited_regions(cfg, hp);
	g_assert_cmpuint(none->len, ==, 0);

	g_autofree char *outside = g_strconcat(cfg, "/* my own edit */\n", NULL);
	g_autoptr(GPtrArray) none2 = ls_hand_edited_regions(outside, hp);
	g_assert_cmpuint(none2->len, ==, 0);

	g_autofree char *inside = sample_config("\t{ MODKEY, XKB_KEY_x, killclient, {0} },\n");
	g_autoptr(GPtrArray) one = ls_hand_edited_regions(inside, hp);
	g_assert_cmpuint(one->len, ==, 1);
	g_assert_cmpstr(g_ptr_array_index(one, 0), ==, "keys");
}

static void
test_defaults_region_not_hand_edited(void)
{
	/* no hash file yet, but regions equal the defaults' output → not edited */
	LsSettings *d = ls_settings_defaults();
	g_autofree char *cfg = sample_config(NULL);
	g_autofree char *out = ls_splice(cfg, d, NULL);
	g_autoptr(GPtrArray) r = ls_hand_edited_regions(out, "/nonexistent/regions.sha256");
	g_assert_cmpuint(r->len, ==, 0);
	ls_settings_free(d);
}

typedef struct { GMainLoop *loop; gboolean ok; char *log; GError *err; } ApplyResult;

static void
apply_done(GObject *src, GAsyncResult *res, gpointer data)
{
	ApplyResult *r = data;
	r->ok = ls_apply_finish(res, &r->log, &r->err);
	g_main_loop_quit(r->loop);
}

static char *
fake_source(const char *install_cmd)
{
	char *dir = g_dir_make_tmp("ls-src-XXXXXX", NULL);
	g_autofree char *cfg = sample_config(NULL);
	g_autofree char *cp = g_build_filename(dir, "config.h", NULL);
	g_autofree char *mk = g_build_filename(dir, "Makefile", NULL);
	g_autofree char *mtext = g_strdup_printf("install:\n\t%s\n", install_cmd);
	g_file_set_contents(cp, cfg, -1, NULL);
	g_file_set_contents(mk, mtext, -1, NULL);
	return dir;
}

static ApplyResult
run_apply(const char *src)
{
	ApplyResult r = { g_main_loop_new(NULL, FALSE), FALSE, NULL, NULL };
	LsSettings *d = ls_settings_defaults();
	g_free(d->source);
	d->source = g_strdup(src);
	ls_apply_async(d, NULL, apply_done, &r);
	g_main_loop_run(r.loop);
	g_main_loop_unref(r.loop);
	ls_settings_free(d);
	return r;
}

static void
test_apply_restores_on_failure(void)
{
	g_autofree char *state = g_dir_make_tmp("ls-state-XXXXXX", NULL);
	g_setenv("XDG_STATE_HOME", state, TRUE);
	g_autofree char *src = fake_source("echo build broke; exit 1");
	g_autofree char *cp = g_build_filename(src, "config.h", NULL);
	g_autofree char *before = NULL, *after = NULL;
	g_file_get_contents(cp, &before, NULL, NULL);

	ApplyResult r = run_apply(src);
	g_assert_false(r.ok);
	g_assert_nonnull(r.err);
	g_assert_nonnull(strstr(r.log, "build broke"));
	g_file_get_contents(cp, &after, NULL, NULL);
	g_assert_cmpstr(before, ==, after);
	g_clear_error(&r.err);
	g_free(r.log);
}

static void
test_apply_success(void)
{
	g_autofree char *state = g_dir_make_tmp("ls-state-XXXXXX", NULL);
	g_setenv("XDG_STATE_HOME", state, TRUE);
	g_autofree char *src = fake_source("true");
	g_autofree char *cp = g_build_filename(src, "config.h", NULL);
	g_autofree char *bak = g_build_filename(src, "config.h.bak", NULL);
	g_autofree char *hp = ls_state_hash_path();
	g_autofree char *after = NULL;

	ApplyResult r = run_apply(src);
	g_assert_no_error(r.err);
	g_assert_true(r.ok);
	g_file_get_contents(cp, &after, NULL, NULL);
	g_assert_null(strstr(after, "OLD"));
	g_assert_true(g_file_test(bak, G_FILE_TEST_EXISTS));
	g_assert_true(g_str_has_prefix(hp, state));
	g_assert_true(g_file_test(hp, G_FILE_TEST_EXISTS));
	g_free(r.log);
}

static void
test_apply_bad_markers_writes_nothing(void)
{
	g_autofree char *state = g_dir_make_tmp("ls-state-XXXXXX", NULL);
	g_setenv("XDG_STATE_HOME", state, TRUE);
	g_autofree char *src = fake_source("true");
	g_autofree char *cp = g_build_filename(src, "config.h", NULL);
	g_autofree char *bak = g_build_filename(src, "config.h.bak", NULL);
	g_file_set_contents(cp, "no markers here\n", -1, NULL);

	ApplyResult r = run_apply(src);
	g_assert_false(r.ok);
	g_assert_false(g_file_test(bak, G_FILE_TEST_EXISTS));
	g_clear_error(&r.err);
	g_free(r.log);
}

static LsChange *
find_change(GPtrArray *c, const char *section, const char *key)
{
	for (guint i = 0; i < c->len; i++) {
		LsChange *ch = g_ptr_array_index(c, i);
		if (!strcmp(ch->section, section) && !strcmp(ch->key, key))
			return ch;
	}
	return NULL;
}

static void
test_import_diff(void)
{
	LsSettings *cur = ls_settings_defaults();
	g_autoptr(GKeyFile) in = ls_settings_to_keyfile(cur, FALSE);
	g_key_file_set_string(in, "keybinds", "Super+q", "togglefloating");     /* changed */
	g_key_file_set_string(in, "apps", "music", "spotify");                  /* added */
	g_key_file_remove_key(in, "keybinds", "Super+w", NULL);                 /* removed */
	g_key_file_set_string(in, "lattice", "source", "/elsewhere");           /* ignored */
	g_key_file_set_integer(in, "appearance", "borderpx", 4);                /* changed */

	g_autoptr(GPtrArray) ch = ls_import_diff(cur, in);
	g_assert_cmpuint(ch->len, ==, 4);
	LsChange *c1 = find_change(ch, "keybinds", "Super+q");
	g_assert_nonnull(c1);
	g_assert_cmpint(c1->kind, ==, LS_CHANGE_CHANGED);
	g_assert_cmpstr(c1->new_value, ==, "togglefloating");
	g_assert_cmpint(find_change(ch, "apps", "music")->kind, ==, LS_CHANGE_ADDED);
	g_assert_cmpint(find_change(ch, "keybinds", "Super+w")->kind, ==, LS_CHANGE_REMOVED);
	g_assert_null(find_change(ch, "lattice", "source"));

	/* accept only the app addition */
	for (guint i = 0; i < ch->len; i++) {
		LsChange *c = g_ptr_array_index(ch, i);
		c->accepted = !strcmp(c->key, "music");
	}
	ls_import_apply(cur, ch);
	g_assert_cmpstr(ls_settings_app_command(cur, "music"), ==, "spotify");
	g_assert_cmpint(cur->borderpx, ==, 2);
	ls_settings_free(cur);
}

static void
test_import_partial_no_removals(void)
{
	LsSettings *cur = ls_settings_defaults();
	g_autoptr(GKeyFile) in = g_key_file_new();
	g_key_file_set_string(in, "keybinds", "Super+q", "killclient");  /* same */
	g_autoptr(GPtrArray) ch = ls_import_diff(cur, in);
	/* keybinds section present → other binds proposed for removal; apps absent → none */
	for (guint i = 0; i < ch->len; i++) {
		LsChange *c = g_ptr_array_index(ch, i);
		g_assert_cmpstr(c->section, ==, "keybinds");
		g_assert_cmpint(c->kind, ==, LS_CHANGE_REMOVED);
	}
	g_assert_cmpuint(ch->len, ==, 97);
	ls_settings_free(cur);
}

static void
test_import_normalizes_combo(void)
{
	LsSettings *cur = ls_settings_defaults();
	g_autoptr(GKeyFile) in = ls_settings_to_keyfile(cur, FALSE);
	g_key_file_remove_key(in, "keybinds", "Super+Alt+1", NULL);
	g_key_file_set_string(in, "keybinds", "alt+super+1", "tag:1");  /* same bind, other spelling */
	g_autoptr(GPtrArray) ch = ls_import_diff(cur, in);
	g_assert_cmpuint(ch->len, ==, 0);
	ls_settings_free(cur);
}

static void
test_import_gestures(void)
{
	LsSettings *cur = ls_settings_defaults();
	g_autoptr(GKeyFile) in = ls_settings_to_keyfile(cur, FALSE);
	g_key_file_set_string(in, "gestures", "swipe3-left", "viewrel:-1");
	g_autoptr(GPtrArray) ch = ls_import_diff(cur, in);
	g_assert_cmpuint(ch->len, ==, 1);
	LsChange *c = g_ptr_array_index(ch, 0);
	g_assert_cmpstr(c->section, ==, "gestures");
	ls_import_apply(cur, ch);
	g_autofree char *g = ls_generate_region(cur, "gestures");
	g_assert_nonnull(strstr(g, "{ 3, GestSwipeLeft, viewrel, {.i = -1} }"));
	ls_settings_free(cur);
}

static void
test_export_partial(void)
{
	LsSettings *d = ls_settings_defaults();
	g_autofree char *dir = g_dir_make_tmp("ls-exp-XXXXXX", NULL);
	g_autofree char *path = g_build_filename(dir, "mine.conf", NULL);
	g_autoptr(GKeyFile) kf = g_key_file_new();
	g_autoptr(GError) err = NULL;

	g_assert_true(ls_export(d, path, TRUE, &err));
	g_assert_true(g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL));
	g_assert_true(g_key_file_has_group(kf, "keybinds"));
	g_assert_true(g_key_file_has_group(kf, "apps"));
	g_assert_false(g_key_file_has_group(kf, "appearance"));
	g_assert_false(g_key_file_has_group(kf, "input"));
	g_assert_false(g_key_file_has_group(kf, "lattice"));
	ls_settings_free(d);
}

static void
test_export_import_roundtrip(void)
{
	LsSettings *d = ls_settings_defaults();
	g_autofree char *dir = g_dir_make_tmp("ls-exp-XXXXXX", NULL);
	g_autofree char *path = g_build_filename(dir, "all.conf", NULL);
	g_autoptr(GKeyFile) kf = g_key_file_new();
	g_assert_true(ls_export(d, path, FALSE, NULL));
	g_assert_true(g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL));
	g_autoptr(GPtrArray) ch = ls_import_diff(d, kf);
	g_assert_cmpuint(ch->len, ==, 0);
	ls_settings_free(d);
}

void
register_apply_tests(void)
{
	g_test_add_func("/apply/splice_replaces_only_regions", test_splice_replaces_only_regions);
	g_test_add_func("/apply/splice_bad_markers", test_splice_bad_markers);
	g_test_add_func("/apply/hand_edit_detect", test_hand_edit_detect);
	g_test_add_func("/apply/defaults_region_not_hand_edited", test_defaults_region_not_hand_edited);
	g_test_add_func("/apply/apply_restores_on_failure", test_apply_restores_on_failure);
	g_test_add_func("/apply/apply_success", test_apply_success);
	g_test_add_func("/apply/apply_bad_markers_writes_nothing", test_apply_bad_markers_writes_nothing);
	g_test_add_func("/porting/import_diff", test_import_diff);
	g_test_add_func("/porting/import_partial_no_removals", test_import_partial_no_removals);
	g_test_add_func("/porting/import_normalizes_combo", test_import_normalizes_combo);
	g_test_add_func("/porting/import_gestures", test_import_gestures);
	g_test_add_func("/porting/export_partial", test_export_partial);
	g_test_add_func("/porting/export_import_roundtrip", test_export_import_roundtrip);
}
