/* Host-side TDD for the P4.5 crown-slot selector (assets/probe/t37_crown_select.h).
 *
 * These assertions are the second-boot regression: the probe wrote 10203 into
 * 0x12014 (a usage=1 group_info lookalike) while the real ksu_manager_uid at
 * 0x12370 (usage=2) stayed INVALID. Build/run on the host:
 *
 *   cc -std=c11 -Wall -Wextra -O0 -o /tmp/t37_crown_select_test \
 *      assets/probe/tests/t37_crown_select_test.c
 *   /tmp/t37_crown_select_test
 *
 * The include is relative ("../t37_crown_select.h"), so this also compiles
 * with a bare `cc t37_crown_select_test.c` from the tests directory (no -I).
 */
#include <stdint.h>
#include <stdio.h>

#include "../t37_crown_select.h"

static int g_fail;

#define CHECK(cond) do { \
	if (!(cond)) { \
		fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		g_fail++; \
	} \
} while (0)

static struct t37_slot_cand c(uint64_t off, uint32_t value, uint32_t usage,
			      uint32_t ngroups)
{
	struct t37_slot_cand s;

	s.off = off;
	s.value = value;
	s.usage = usage;
	s.ngroups = ngroups;
	return s;
}

/* 1. Real second-boot set: INVALID usage=1 at 0x12014 (wrong group_info) and
 *    INVALID usage=2 at 0x12370 (true ksu_manager_uid). Must pick 0x12370. */
static void test_wrong_usage1_then_true_usage2(void)
{
	struct t37_slot_cand cands[2];
	struct t37_crown_sel_out out;
	enum t37_crown_sel r;

	cands[0] = c(0x12014, KSU_INVALID_UID, 1, 0);
	cands[1] = c(0x12370, KSU_INVALID_UID, 2, 0);
	r = t37_crown_select(cands, 2, 10203, &out);

	CHECK(r == T37_CROWN_SEL_TARGET);
	CHECK(out.n_target == 1);
	CHECK(out.mu_off == 0x12370);
	CHECK(out.is_old_uid == 0);
}

/* 2. Two INVALID slots both pass usage>=2: ambiguous, zero writes. */
static void test_two_valid_targets_abort(void)
{
	struct t37_slot_cand cands[2];
	struct t37_crown_sel_out out;
	enum t37_crown_sel r;

	cands[0] = c(0x12014, KSU_INVALID_UID, 2, 0);
	cands[1] = c(0x12370, KSU_INVALID_UID, 3, 0);
	r = t37_crown_select(cands, 2, 10203, &out);

	CHECK(r == T37_CROWN_SEL_MULTI_TARGET);
	CHECK(out.n_target == 2);
	CHECK(out.target_off[0] == 0x12014);
	CHECK(out.target_off[1] == 0x12370);
}

/* 3. One INVALID and one old app uid: INVALID/target wins. */
static void test_invalid_beats_old_uid(void)
{
	struct t37_slot_cand cands[2];
	struct t37_crown_sel_out out;
	enum t37_crown_sel r;

	cands[0] = c(0x9000, 10239, 2, 0);       /* old manager uid */
	cands[1] = c(0x12370, KSU_INVALID_UID, 2, 0);
	r = t37_crown_select(cands, 2, 10203, &out);

	CHECK(r == T37_CROWN_SEL_TARGET);
	CHECK(out.mu_off == 0x12370);
	CHECK(out.is_old_uid == 0);
	CHECK(out.n_target == 1);
	CHECK(out.n_old_uid == 1);
}

/* 4. Two old app uids and no target: ambiguous, zero writes. */
static void test_two_old_uids_abort(void)
{
	struct t37_slot_cand cands[2];
	struct t37_crown_sel_out out;
	enum t37_crown_sel r;

	cands[0] = c(0x9000, 10239, 2, 0);
	cands[1] = c(0xA000, 10208, 2, 0);
	r = t37_crown_select(cands, 2, 10203, &out);

	CHECK(r == T37_CROWN_SEL_MULTI_OLD);
	CHECK(out.n_target == 0);
	CHECK(out.n_old_uid == 2);
}

/* 5. Only a usage=1 INVALID lookalike: discriminator rejects it, so the
 *    signature is not found (must NOT fall through to old-uid handling). */
static void test_usage1_only_not_found(void)
{
	struct t37_slot_cand cands[1];
	struct t37_crown_sel_out out;
	enum t37_crown_sel r;

	cands[0] = c(0x12014, KSU_INVALID_UID, 1, 0);
	r = t37_crown_select(cands, 1, 10203, &out);

	CHECK(r == T37_CROWN_SEL_NOT_FOUND);
	CHECK(out.n_target == 0);
	CHECK(out.n_old_uid == 0);
	CHECK(out.mu_off == 0);
}

int main(void)
{
	test_wrong_usage1_then_true_usage2();
	test_two_valid_targets_abort();
	test_invalid_beats_old_uid();
	test_two_old_uids_abort();
	test_usage1_only_not_found();

	if (g_fail) {
		fprintf(stderr, "%d assertion(s) failed\n", g_fail);
		return 1;
	}
	printf("t37_crown_select: all assertions passed\n");
	return 0;
}
