/* apply.h — write settings into lattice's config.h and rebuild lattice */
#ifndef LS_APPLY_H
#define LS_APPLY_H
#include <gio/gio.h>
#include "settings.h"

/* replace the bodies of all five regions; error (and NULL) on missing,
 * doubled or out-of-order markers */
char      *ls_splice(const char *config_text, const LsSettings *s, GError **err);
/* names (char*) of regions whose text differs from both the last recorded
 * hash and the defaults' output */
GPtrArray *ls_hand_edited_regions(const char *config_text, const char *state_hash_path);
gboolean   ls_record_hashes(const char *config_text, const char *state_hash_path, GError **err);
/* default $XDG_STATE_HOME/lattice/regions.sha256 */
char      *ls_state_hash_path(void);
/* settings source with ~ expanded */
char      *ls_source_dir(const LsSettings *s);

/* splice into <source>/config.h, back up to config.h.bak, run make install,
 * restore the backup on failure, record hashes on success */
void     ls_apply_async(const LsSettings *s, GCancellable *c, GAsyncReadyCallback cb, gpointer data);
gboolean ls_apply_finish(GAsyncResult *r, char **log, GError **err);

#endif
