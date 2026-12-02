/* ============================================================================
 * t37_crown_select.h — P4.5 ksu_manager_uid slot selection (pure policy)
 *
 * Why this is a separate header: the scan itself is device-only (kread via the
 * configfs primitive), but the *policy* — which scanned slot may be crowned —
 * is pure and is where the second-boot bug lived. Keeping it here lets the
 * host test (tests/t37_crown_select_test.c) pin the regression cases without
 * compiling the 5k-line probe or its device headers.
 *
 * Background (ko .data layout):
 *   +0x30 ksu_manager_uid  (u32)
 *   +0x34 root_groups = struct group_info { atomic_t usage; int ngroups; }
 *
 * The discriminator requires usage >= 2. A struct group_info starts with
 * usage=1 (init_groups / GRP_INFO reference) but at boot the module's
 * root_groups is held by more than one reference, so the true slot reads
 * usage=2. The old `usage < 1` rule accepted usage=1 as well.
 *
 * REAL-DEVICE COUNTEREXAMPLE (second boot, /data/local/tmp/t37-last.log):
 *   P4.5: candidate #0 @...c26014 (off 0x12014) value=4294967295 usage=1 ngroups=0
 *   P4.5: candidate #1 @...c26370 (off 0x12370) value=4294967295 usage=2 ngroups=0
 *   P4.5: ksu_manager_uid located by scan @...c26014 (image off 0x12014)
 * 0x12014 is a different group_info (usage=1), NOT ksu_manager_uid. The old
 * rule picked it because it was the first INVALID candidate, wrote 10203
 * there, and left the real slot at 0x12370 as KSU_INVALID_UID — the manager
 * still showed "unsupported". Requiring usage>=2 rejects 0x12014.
 *
 * Even with the tightened discriminator, never pick "the first" candidate:
 * collect every INVALID/target slot and abort when more than one passes.
 * ==========================================================================*/
#ifndef T37_CROWN_SELECT_H
#define T37_CROWN_SELECT_H

#include <stdint.h>
#include <string.h>

/* Same sentinel as the ko's manager.h: u32 ksu_manager_uid when unset. */
#define KSU_INVALID_UID 0xffffffffu
#define KSU_MANAGER_UID_MIN 10000u
#define KSU_MANAGER_UID_MAX 99999u

/* Offsets recorded per class for logging; totals are counted separately so
 * an overflow can never hide a second candidate. */
#define T37_CROWN_MAX_LIST 8
/* Upper bound on value-matching slots collected by the device scan. */
#define T37_CROWN_CAND_MAX 64

static inline int t37_is_app_uid(uint32_t v)
{
	return v >= KSU_MANAGER_UID_MIN && v <= KSU_MANAGER_UID_MAX;
}

struct t37_slot_cand {
	uint64_t off;		/* image offset from module core_layout.base */
	uint32_t value;		/* u32 read at off */
	uint32_t usage;		/* u32 read at off+4 (root_groups.usage) */
	uint32_t ngroups;	/* u32 read at off+8 (root_groups.ngroups) */
};

enum t37_crown_sel {
	T37_CROWN_SEL_TARGET = 0,	/* exactly one usable slot */
	T37_CROWN_SEL_MULTI_TARGET,	/* >1 INVALID/want slot: abort */
	T37_CROWN_SEL_MULTI_OLD,	/* >1 old app-uid slot: abort */
	T37_CROWN_SEL_NOT_FOUND,	/* nothing passes the discriminator */
};

struct t37_crown_sel_out {
	uint64_t mu_off;	/* valid for T37_CROWN_SEL_TARGET */
	int is_old_uid;		/* 1 when TARGET came from the old-uid path */
	int n_target;		/* total INVALID/want candidates (may exceed list) */
	int n_old_uid;		/* total old app-uid candidates */
	uint64_t target_off[T37_CROWN_MAX_LIST];
	uint64_t old_uid_off[T37_CROWN_MAX_LIST];
};

/* A slot is usable only if its value could be ksu_manager_uid (INVALID, the
 * wanted uid, or a plausible app uid) AND the adjacent root_groups looks like
 * a live group_info:
 *   - usage >= 2   : the true slot; usage=1 is the 0x12014 false positive
 *   - usage <= 4096: a real refcount, not a stray large word
 *   - ngroups == 0 : matches root_groups at boot
 * Read failures are dropped by the caller (it cannot evaluate the slot). */
static inline int t37_cand_usable(const struct t37_slot_cand *c, uint32_t want)
{
	if (c->value != KSU_INVALID_UID && c->value != want &&
	    !t37_is_app_uid(c->value))
		return 0;
	if (c->usage < 2 || c->usage > 4096 || c->ngroups != 0)
		return 0;
	return 1;
}

static inline enum t37_crown_sel
t37_crown_select(const struct t37_slot_cand *cands, int n, uint32_t want,
		 struct t37_crown_sel_out *out)
{
	int i;

	memset(out, 0, sizeof(*out));
	for (i = 0; i < n; i++) {
		const struct t37_slot_cand *c = &cands[i];

		if (!t37_cand_usable(c, want))
			continue;
		if (c->value == KSU_INVALID_UID || c->value == want) {
			if (out->n_target < T37_CROWN_MAX_LIST)
				out->target_off[out->n_target] = c->off;
			out->n_target++;
		} else {
			if (out->n_old_uid < T37_CROWN_MAX_LIST)
				out->old_uid_off[out->n_old_uid] = c->off;
			out->n_old_uid++;
		}
	}

	/* Never guess: any ambiguity is a zero-write abort. */
	if (out->n_target > 1)
		return T37_CROWN_SEL_MULTI_TARGET;
	if (out->n_target == 1) {
		out->mu_off = out->target_off[0];
		out->is_old_uid = 0;
		return T37_CROWN_SEL_TARGET;
	}
	/* No INVALID/target slot: fall back to the unique old app-uid slot
	 * (re-crown after a manager reinstall). More than one is ambiguous. */
	if (out->n_old_uid > 1)
		return T37_CROWN_SEL_MULTI_OLD;
	if (out->n_old_uid == 1) {
		out->mu_off = out->old_uid_off[0];
		out->is_old_uid = 1;
		return T37_CROWN_SEL_TARGET;
	}
	return T37_CROWN_SEL_NOT_FOUND;
}

#endif /* T37_CROWN_SELECT_H */
