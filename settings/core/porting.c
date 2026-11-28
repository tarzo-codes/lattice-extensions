/* porting.c — import review (diff) and export of lattice.conf files */
#include <string.h>
#include "porting.h"
#include "keys.h"

static void
change_free(gpointer p)
{
	LsChange *c = p;
	g_free(c->section);
	g_free(c->key);
	g_free(c->old_value);
	g_free(c->new_value);
	g_free(c);
}

static void
add_change(GPtrArray *out, LsChangeKind k, const char *sec, const char *key,
	const char *oldv, const char *newv)
{
	LsChange *c = g_new0(LsChange, 1);
	c->kind = k;
	c->section = g_strdup(sec);
	c->key = g_strdup(key);
	c->old_value = g_strdup(oldv);
	c->new_value = g_strdup(newv);
	c->accepted = k != LS_CHANGE_REMOVED;
	g_ptr_array_add(out, c);
}

/* compare one section as key→value maps (keybind keys normalised) */
static void
diff_section(GPtrArray *out, const char *sec, GKeyFile *cur, GKeyFile *in, gboolean combos)
{
	g_autoptr(GHashTable) a = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
	g_autoptr(GHashTable) b = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
	g_autoptr(GPtrArray) order = g_ptr_array_new_with_free_func(g_free);
	GKeyFile *src[2] = { cur, in };
	GHashTable *dst[2] = { a, b };

	if (!g_key_file_has_group(in, sec))
		return;
	for (int i = 0; i < 2; i++) {
		g_auto(GStrv) keys = g_key_file_get_keys(src[i], sec, NULL, NULL);
		for (char **k = keys; k && *k; k++) {
			char *v = g_key_file_get_string(src[i], sec, *k, NULL);
			char *nk = combos ? ls_combo_normalize(*k, NULL) : NULL;
			if (!nk)
				nk = g_strdup(*k);
			if (v)
				g_strstrip(v);
			if (i == 1 && !g_hash_table_contains(b, nk))
				g_ptr_array_add(order, g_strdup(nk));
			g_hash_table_replace(dst[i], nk, v ? v : g_strdup(""));
		}
	}
	for (guint i = 0; i < order->len; i++) {
		const char *k = g_ptr_array_index(order, i);
		const char *nv = g_hash_table_lookup(b, k);
		const char *ov = g_hash_table_lookup(a, k);
		if (!ov)
			add_change(out, LS_CHANGE_ADDED, sec, k, NULL, nv);
		else if (strcmp(ov, nv))
			add_change(out, LS_CHANGE_CHANGED, sec, k, ov, nv);
	}
	g_auto(GStrv) ckeys = g_key_file_get_keys(cur, sec, NULL, NULL);
	for (char **k = ckeys; k && *k; k++)
		if (!g_hash_table_contains(b, *k))
			add_change(out, LS_CHANGE_REMOVED, sec, *k, g_hash_table_lookup(a, *k), NULL);
}

/* appearance/input: a key missing from the file is "not mentioned", not removed */
static void
diff_values(GPtrArray *out, const char *sec, GKeyFile *cur, GKeyFile *in)
{
	g_auto(GStrv) keys = g_key_file_get_keys(in, sec, NULL, NULL);
	for (char **k = keys; k && *k; k++) {
		g_autofree char *nv = g_key_file_get_string(in, sec, *k, NULL);
		g_autofree char *ov = g_key_file_get_string(cur, sec, *k, NULL);
		if (!ov)
			continue; /* unknown setting: ignore */
		if (nv && strcmp(g_strstrip(nv), g_strstrip(ov)))
			add_change(out, LS_CHANGE_CHANGED, sec, *k, ov, nv);
	}
}

GPtrArray *
ls_import_diff(const LsSettings *current, GKeyFile *incoming)
{
	GPtrArray *out = g_ptr_array_new_with_free_func(change_free);
	g_autoptr(GKeyFile) cur = ls_settings_to_keyfile(current, FALSE);

	diff_section(out, "apps", cur, incoming, FALSE);
	diff_section(out, "keybinds", cur, incoming, TRUE);
	diff_section(out, "gestures", cur, incoming, FALSE);
	diff_values(out, "appearance", cur, incoming);
	diff_values(out, "input", cur, incoming);
	return out;
}

void
ls_import_apply(LsSettings *s, GPtrArray *changes)
{
	g_autoptr(GKeyFile) kf = ls_settings_to_keyfile(s, FALSE);
	LsSettings *n;

	for (guint i = 0; i < changes->len; i++) {
		LsChange *c = g_ptr_array_index(changes, i);
		if (!c->accepted)
			continue;
		if (c->kind == LS_CHANGE_REMOVED)
			g_key_file_remove_key(kf, c->section, c->key, NULL);
		else
			g_key_file_set_string(kf, c->section, c->key, c->new_value);
	}
	n = ls_settings_from_keyfile(kf, NULL);
	/* swap contents so callers' pointer stays valid */
	LsSettings tmp = *s;
	*s = *n;
	*n = tmp;
	ls_settings_free(n);
}

gboolean
ls_export(const LsSettings *s, const char *path, gboolean binds_and_apps_only, GError **err)
{
	g_autoptr(GKeyFile) kf = ls_settings_to_keyfile(s, binds_and_apps_only);
	g_key_file_set_comment(kf, NULL, NULL,
		" lattice settings export — import it in Lattice Settings → Import/Export", NULL);
	return g_key_file_save_to_file(kf, path, err);
}
