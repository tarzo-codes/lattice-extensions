/* porting.h — import review (diff) and export of lattice.conf */
#ifndef LS_PORTING_H
#define LS_PORTING_H
#include "settings.h"

typedef enum { LS_CHANGE_ADDED, LS_CHANGE_CHANGED, LS_CHANGE_REMOVED } LsChangeKind;
typedef struct {
	LsChangeKind kind;
	char *section, *key, *old_value, *new_value;
	gboolean accepted;
} LsChange;

/* of LsChange*; [lattice] ignored; removals only for sections incoming has */
GPtrArray *ls_import_diff(const LsSettings *current, GKeyFile *incoming);
void       ls_import_apply(LsSettings *current, GPtrArray *changes); /* accepted only */
gboolean   ls_export(const LsSettings *s, const char *path, gboolean binds_and_apps_only, GError **err);

#endif
