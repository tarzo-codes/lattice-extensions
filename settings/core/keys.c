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

/* US layout: unshifted char → keysym name of the shifted char */
static const struct { char base; const char *shifted; } shift_table[] = {
	{ '1', "exclam" }, { '2', "at" }, { '3', "numbersign" }, { '4', "dollar" },
	{ '5', "percent" }, { '6', "asciicircum" }, { '7', "ampersand" },
	{ '8', "asterisk" }, { '9', "parenleft" }, { '0', "parenright" },
	{ '-', "underscore" }, { '=', "plus" }, { '[', "braceleft" },
	{ ']', "braceright" }, { '\\', "bar" }, { ';', "colon" }, { '\'', "quotedbl" },
	{ ',', "less" }, { '.', "greater" }, { '/', "question" }, { '`', "asciitilde" },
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

char *
ls_keysym_for(guint mods, const char *keyname)
{
	xkb_keysym_t sym;
	guint32 ch;

	if (!(mods & LS_MOD_SHIFT))
		return g_strdup(keyname);
	sym = xkb_keysym_from_name(keyname, XKB_KEYSYM_NO_FLAGS);
	ch = xkb_keysym_to_utf32(sym);
	if (ch && ch < 128) {
		if (g_ascii_isalpha(ch)) {
			char buf[64];
			xkb_keysym_get_name(xkb_keysym_to_upper(sym), buf, sizeof buf);
			return g_strdup(buf);
		}
		for (gsize i = 0; i < G_N_ELEMENTS(shift_table); i++)
			if (shift_table[i].base == (char)ch)
				return g_strdup(shift_table[i].shifted);
	}
	return g_strdup(keyname);
}
