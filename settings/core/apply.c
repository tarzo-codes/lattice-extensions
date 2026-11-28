/* apply.c — splice generated regions into lattice's config.h, detect hand
 * edits, and rebuild/install lattice with make */
#include <string.h>
#include "apply.h"
#include "generate.h"

static GQuark
ls_apply_error_quark(void)
{
	return g_quark_from_static_string("ls-apply-error");
}

typedef struct { gsize body_start, body_end; } Region; /* offsets into text */

/* locate every region; TRUE only if each begin/end appears exactly once, in order */
static gboolean
find_regions(const char *text, Region out[], GError **err)
{
	int i = 0;
	for (const char *const *n = ls_region_names; *n; n++, i++) {
		g_autofree char *b = g_strdup_printf("/* lattice-settings:begin %s */\n", *n);
		g_autofree char *e = g_strdup_printf("/* lattice-settings:end %s */", *n);
		const char *pb = strstr(text, b), *pe;

		if (!pb || strstr(pb + 1, b)) {
			g_set_error(err, ls_apply_error_quark(), 1,
				"config.h must contain the line \"/* lattice-settings:begin %s */\" exactly once", *n);
			return FALSE;
		}
		pe = strstr(pb, e);
		if (!pe || strstr(pe + 1, e) || strstr(text, e) != pe) {
			g_set_error(err, ls_apply_error_quark(), 2,
				"config.h must contain \"/* lattice-settings:end %s */\" exactly once, after its begin line", *n);
			return FALSE;
		}
		out[i].body_start = (pb - text) + strlen(b);
		out[i].body_end = pe - text;
	}
	return TRUE;
}

char *
ls_splice(const char *config_text, const LsSettings *s, GError **err)
{
	Region r[8];
	GString *o;
	gsize pos = 0;
	int i = 0, order[8], n;

	if (!find_regions(config_text, r, err))
		return NULL;
	for (n = 0; ls_region_names[n]; n++)
		order[n] = n;
	/* emit in file order, whatever order the regions appear in */
	for (int a = 0; a < n; a++)
		for (int b = a + 1; b < n; b++)
			if (r[order[b]].body_start < r[order[a]].body_start) {
				int t = order[a]; order[a] = order[b]; order[b] = t;
			}
	for (int a = 0; a + 1 < n; a++)
		if (r[order[a]].body_end > r[order[a + 1]].body_start) {
			g_set_error(err, ls_apply_error_quark(), 3, "lattice-settings regions in config.h overlap");
			return NULL;
		}
	o = g_string_new(NULL);
	for (i = 0; i < n; i++) {
		Region *x = &r[order[i]];
		g_autofree char *body = ls_generate_region(s, ls_region_names[order[i]]);
		g_string_append_len(o, config_text + pos, x->body_start - pos);
		g_string_append(o, body);
		pos = x->body_end;
	}
	g_string_append(o, config_text + pos);
	return g_string_free(o, FALSE);
}

static char *
sha256(const char *s, gsize len)
{
	return g_compute_checksum_for_data(G_CHECKSUM_SHA256, (const guchar *)s, len);
}

char *
ls_state_hash_path(void)
{
	const char *st = g_getenv("XDG_STATE_HOME");
	g_autofree char *base = st && *st ? g_strdup(st)
		: g_build_filename(g_get_home_dir(), ".local", "state", NULL);
	return g_build_filename(base, "lattice", "regions.sha256", NULL);
}

gboolean
ls_record_hashes(const char *config_text, const char *state_hash_path, GError **err)
{
	Region r[8];
	GString *o;
	g_autofree char *dir = g_path_get_dirname(state_hash_path);
	int i = 0;

	if (!find_regions(config_text, r, err))
		return FALSE;
	o = g_string_new(NULL);
	for (const char *const *n = ls_region_names; *n; n++, i++) {
		g_autofree char *h = sha256(config_text + r[i].body_start, r[i].body_end - r[i].body_start);
		g_string_append_printf(o, "%s %s\n", *n, h);
	}
	g_mkdir_with_parents(dir, 0755);
	gboolean ok = g_file_set_contents(state_hash_path, o->str, -1, err);
	g_string_free(o, TRUE);
	return ok;
}

GPtrArray *
ls_hand_edited_regions(const char *config_text, const char *state_hash_path)
{
	GPtrArray *out = g_ptr_array_new_with_free_func(g_free);
	g_autoptr(GHashTable) saved = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
	g_autofree char *hashes = NULL;
	Region r[8];
	LsSettings *d;
	int i = 0;

	if (!find_regions(config_text, r, NULL))
		return out; /* splice will report the marker problem */
	if (g_file_get_contents(state_hash_path, &hashes, NULL, NULL)) {
		g_auto(GStrv) lines = g_strsplit(hashes, "\n", -1);
		for (char **l = lines; *l; l++) {
			g_auto(GStrv) kv = g_strsplit(*l, " ", 2);
			if (kv[0] && kv[1])
				g_hash_table_insert(saved, g_strdup(kv[0]), g_strdup(kv[1]));
		}
	}
	d = ls_settings_defaults();
	for (const char *const *n = ls_region_names; *n; n++, i++) {
		gsize len = r[i].body_end - r[i].body_start;
		g_autofree char *h = sha256(config_text + r[i].body_start, len);
		g_autofree char *def = ls_generate_region(d, *n);
		const char *want = g_hash_table_lookup(saved, *n);

		if (want && !strcmp(want, h))
			continue;
		if (strlen(def) == len && !memcmp(def, config_text + r[i].body_start, len))
			continue;
		g_ptr_array_add(out, g_strdup(*n));
	}
	ls_settings_free(d);
	return out;
}

char *
ls_source_dir(const LsSettings *s)
{
	const char *src = s->source && *s->source ? s->source : "~/lattice";
	if (src[0] == '~' && (src[1] == '/' || !src[1]))
		return g_build_filename(g_get_home_dir(), src + 1, NULL);
	return g_strdup(src);
}

/* ---- async apply ---- */

typedef struct {
	LsSettings *s;   /* private copy of the settings for the worker thread */
	char *srcdir;
	char *new_text;
	char *log;
} ApplyJob;

static void
job_free(gpointer p)
{
	ApplyJob *j = p;
	ls_settings_free(j->s);
	g_free(j->srcdir);
	g_free(j->new_text);
	g_free(j->log);
	g_free(j);
}

static void
apply_thread(GTask *task, gpointer src, gpointer data, GCancellable *c)
{
	ApplyJob *j = data;
	g_autofree char *cfg = g_build_filename(j->srcdir, "config.h", NULL);
	g_autofree char *bak = g_build_filename(j->srcdir, "config.h.bak", NULL);
	g_autofree char *old = NULL, *out = NULL;
	g_autoptr(GError) err = NULL;
	g_autoptr(GSubprocessLauncher) l = NULL;
	g_autoptr(GSubprocess) p = NULL;

	if (!g_file_get_contents(cfg, &old, NULL, &err)) {
		g_task_return_new_error(task, ls_apply_error_quark(), 10,
			"Cannot read %s: %s. Set [lattice] source to your lattice checkout.", cfg, err->message);
		return;
	}
	j->new_text = ls_splice(old, j->s, &err);
	if (!j->new_text) {
		g_task_return_error(task, g_steal_pointer(&err));
		return;
	}
	if (!g_file_set_contents(bak, old, -1, &err) || !g_file_set_contents(cfg, j->new_text, -1, &err)) {
		g_task_return_error(task, g_steal_pointer(&err));
		return;
	}
	l = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_MERGE);
	g_subprocess_launcher_set_cwd(l, j->srcdir);
	p = g_subprocess_launcher_spawn(l, &err, "make", "install", NULL);
	if (p)
		g_subprocess_communicate_utf8(p, NULL, c, &out, NULL, &err);
	j->log = g_strdup(out ? out : "");
	if (!p || err || !g_subprocess_get_if_exited(p) || g_subprocess_get_exit_status(p) != 0) {
		g_file_set_contents(cfg, old, -1, NULL);  /* restore */
		if (err)
			g_task_return_error(task, g_steal_pointer(&err));
		else
			g_task_return_new_error(task, ls_apply_error_quark(), 11,
				"Building lattice failed; config.h was restored. See the build log.");
		return;
	}
	g_autofree char *hp = ls_state_hash_path();
	ls_record_hashes(j->new_text, hp, NULL);
	g_task_return_boolean(task, TRUE);
}

void
ls_apply_async(const LsSettings *s, GCancellable *c, GAsyncReadyCallback cb, gpointer data)
{
	GTask *task = g_task_new(NULL, c, cb, data);
	ApplyJob *j = g_new0(ApplyJob, 1);
	g_autoptr(GKeyFile) kf = ls_settings_to_keyfile(s, FALSE);

	j->s = ls_settings_from_keyfile(kf, NULL); /* private copy for the thread */
	j->srcdir = ls_source_dir(s);
	g_task_set_task_data(task, j, job_free);
	g_task_run_in_thread(task, apply_thread);
	g_object_unref(task);
}

gboolean
ls_apply_finish(GAsyncResult *r, char **log, GError **err)
{
	ApplyJob *j = g_task_get_task_data(G_TASK(r));
	if (log)
		*log = g_strdup(j->log ? j->log : "");
	return g_task_propagate_boolean(G_TASK(r), err);
}
