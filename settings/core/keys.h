/* keys.h — key combo parsing and keysym mapping */
#ifndef LS_KEYS_H
#define LS_KEYS_H
#include <glib.h>

enum { LS_MOD_SUPER = 1, LS_MOD_CTRL = 2, LS_MOD_ALT = 4, LS_MOD_SHIFT = 8 };

/* "alt+SUPER+1" → "Super+Alt+1"; NULL + error for unknown keys/modifiers */
char *ls_combo_normalize(const char *combo, GError **err);
/* split a normalised combo; *keyname is newly allocated */
gboolean ls_combo_split(const char *combo, guint *mods, char **keyname, GError **err);
/* C expression for the modifiers, e.g. "MODKEY|WLR_MODIFIER_SHIFT" or "0" */
char *ls_mods_c(guint mods);
/* TRUE if xkbcommon can build a keymap for this layout and options */
gboolean ls_layout_valid(const char *layout, const char *options);
/* "mods:key<keycode>" — equal for combos lattice treats as the same key */
char *ls_key_identity(guint mods, const char *keyname, const char *layout, const char *options);

#endif
