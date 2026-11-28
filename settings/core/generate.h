/* generate.h — C text for the config.h regions */
#ifndef LS_GENERATE_H
#define LS_GENERATE_H
#include "settings.h"

extern const char *const ls_region_names[];   /* NULL-terminated */
char *ls_generate_region(const LsSettings *s, const char *name); /* body, no markers */
char *ls_c_escape(const char *s);
/* human description of an action, e.g. "Open terminal", "Send window to tag 3" */
char *ls_action_describe(const char *action);
/* TRUE if action string is in the vocabulary; *app set for spawn:NAME */
gboolean ls_action_parse(const char *action, char **func, char **arg, GError **err);

#endif
