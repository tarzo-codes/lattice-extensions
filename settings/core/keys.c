/* keys.c — key combo parsing and keysym mapping */
#include <string.h>
#include <xkbcommon/xkbcommon.h>
#include "keys.h"

static const struct { const char *name; guint bit; } mod_names[] = {
	{ "super", LS_MOD_SUPER }, { "logo", LS_MOD_SUPER }, { "mod4", LS_MOD_SUPER },
	{ "ctrl", LS_MOD_CTRL }, { "control", LS_MOD_CTRL },
	{ "alt", LS_MOD_ALT }, { "mod1", LS_MOD_ALT },
	{ "shift", LS_MOD_SHIFT },
};

static GQuark
ls_keys_error_quark(void)
{
	return g_quark_from_static_string("ls-keys-error");
}

/* canonical keysym name for user input, or NULL */
static char *
canonical_key(const char *key)
{
	xkb_keysym_t sym = xkb_keysym_from_name(key, XKB_KEYSYM_NO_FLAGS);
	char buf[64];

	if (sym == XKB_KEY_NoSymbol)
		sym = xkb_keysym_from_name(key, XKB_KEYSYM_CASE_INSENSITIVE);
	if (sym == XKB_KEY_NoSymbol)
		return NULL;
	sym = xkb_keysym_to_lower(sym);
	if (xkb_keysym_get_name(sym, buf, sizeof buf) <= 0)
		return NULL;
	/* keysyms without a name ("0x12345", "U1F600") have no XKB_KEY_ macro */
	if (g_str_has_prefix(buf, "0x"))
		return NULL;
	if (buf[0] == 'U' && strlen(buf) >= 5) {
		gboolean hex = TRUE;
		for (const char *p = buf + 1; *p; p++)
			hex = hex && g_ascii_isxdigit(*p);
		if (hex)
			return NULL;
	}
	return g_strdup(buf);
}

gboolean
ls_combo_split(const char *combo, guint *mods, char **keyname, GError **err)
{
	g_auto(GStrv) parts = NULL;
	guint n, m = 0;

	if (!combo || !*combo) {
		g_set_error(err, ls_keys_error_quark(), 1, "Empty key combo");
		return FALSE;
	}
	parts = g_strsplit(combo, "+", -1);
	n = g_strv_length(parts);
	/* "Super++" style: a trailing empty part means the key is '+' */
	if (n >= 2 && !*parts[n - 1] && !*parts[n - 2]) {
		g_free(parts[n - 2]);
		parts[n - 2] = g_strdup("plus");
		g_free(parts[n - 1]);
		parts[n - 1] = NULL;
		n--;
	}
	for (guint i = 0; i + 1 < n; i++) {
		g_autofree char *low = g_ascii_strdown(g_strstrip(parts[i]), -1);
		gboolean ok = FALSE;
		for (gsize j = 0; j < G_N_ELEMENTS(mod_names); j++)
			if (!strcmp(low, mod_names[j].name)) {
				m |= mod_names[j].bit;
				ok = TRUE;
			}
		if (!ok) {
			g_set_error(err, ls_keys_error_quark(), 2,
				"Unknown modifier \"%s\" in \"%s\"", parts[i], combo);
			return FALSE;
		}
	}
	char *key = canonical_key(g_strstrip(parts[n - 1]));
	if (!key) {
		g_set_error(err, ls_keys_error_quark(), 3,
			"Unknown key \"%s\" in \"%s\"", parts[n - 1], combo);
		return FALSE;
	}
	*mods = m;
	*keyname = key;
	return TRUE;
}

char *
ls_combo_normalize(const char *combo, GError **err)
{
	guint mods;
	g_autofree char *key = NULL;
	GString *s;

	if (!ls_combo_split(combo, &mods, &key, err))
		return NULL;
	s = g_string_new(NULL);
	if (mods & LS_MOD_SUPER) g_string_append(s, "Super+");
	if (mods & LS_MOD_CTRL)  g_string_append(s, "Ctrl+");
	if (mods & LS_MOD_ALT)   g_string_append(s, "Alt+");
	if (mods & LS_MOD_SHIFT) g_string_append(s, "Shift+");
	g_string_append(s, key);
	return g_string_free(s, FALSE);
}

char *
ls_mods_c(guint mods)
{
	GString *s = g_string_new(NULL);

	if (mods & LS_MOD_SUPER) g_string_append(s, "MODKEY|");
	if (mods & LS_MOD_CTRL)  g_string_append(s, "WLR_MODIFIER_CTRL|");
	if (mods & LS_MOD_ALT)   g_string_append(s, "WLR_MODIFIER_ALT|");
	if (mods & LS_MOD_SHIFT) g_string_append(s, "WLR_MODIFIER_SHIFT|");
	if (s->len)
		g_string_truncate(s, s->len - 1);
	else
		g_string_append(s, "0");
	return g_string_free(s, FALSE);
}

/* keymaps for "layout|options", built once (the apply thread uses them too) */
static GMutex keymap_lock;
static GHashTable *keymaps;   /* char* → struct xkb_keymap* (NULL = invalid) */

static struct xkb_keymap *
keymap_for(const char *layout, const char *options)
{
	g_autofree char *id = g_strdup_printf("%s|%s", layout ? layout : "", options ? options : "");
	struct xkb_keymap *km;
	gpointer found;

	g_mutex_lock(&keymap_lock);
	if (!keymaps)
		keymaps = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
			(GDestroyNotify)xkb_keymap_unref);
	if (g_hash_table_lookup_extended(keymaps, id, NULL, &found)) {
		g_mutex_unlock(&keymap_lock);
		return found;
	}
	struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	struct xkb_rule_names names = {
		.layout = layout && *layout ? layout : NULL,
		.options = options && *options ? options : NULL,
	};
	km = ctx ? xkb_keymap_new_from_names(ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS) : NULL;
	if (ctx)
		xkb_context_unref(ctx);
	g_hash_table_insert(keymaps, g_steal_pointer(&id), km);
	g_mutex_unlock(&keymap_lock);
	return km;
}

gboolean
ls_layout_valid(const char *layout, const char *options)
{
	return keymap_for(layout, options) != NULL;
}

/* lattice fires a bind when either the unshifted or the shifted keysym of the
 * pressed key matches, so two binds clash when they name the same physical key
 * with the same modifiers. Identify the key by keycode where the layout has it. */
char *
ls_key_identity(guint mods, const char *keyname, const char *layout, const char *options)
{
	struct xkb_keymap *km = keymap_for(layout, options);
	xkb_keysym_t sym = xkb_keysym_from_name(keyname, XKB_KEYSYM_NO_FLAGS);

	if (km && sym != XKB_KEY_NoSymbol) {
		/* a key that has the symbol unshifted wins over one that has it shifted
		 * (XF86AudioPause is its own key, and also Shift+XF86AudioPlay) */
		for (xkb_level_index_t lv = 0; lv < 2; lv++) {
			for (xkb_keycode_t kc = xkb_keymap_min_keycode(km); kc <= xkb_keymap_max_keycode(km); kc++) {
				const xkb_keysym_t *syms;
				int n = xkb_keymap_key_get_syms_by_level(km, kc, 0, lv, &syms);
				if (n == 1 && syms[0] == sym)
					return g_strdup_printf("%u:key%u", mods, kc);
			}
		}
	}
	return g_strdup_printf("%u:%s", mods, keyname);
}
