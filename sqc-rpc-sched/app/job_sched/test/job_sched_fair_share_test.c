#include <sys/stat.h>
#include <unistd.h>

#include "unity.h"

#include "dbmgr_util.c"
#include "dbmgr_db.c"
#include "dbmgr_group_info.c"
#include "dbmgr_job_info.c"

#include "job_sched_fair_share.c"

#include "dbmgr_db_common.c"

/*
 * selects one job with min_priority 0 and asserts it is the expected one
 */
static void
s_assert_select_next(dbmgr_job_info_t expected) {
  dbmgr_job_info_t ji_ptr = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_select_next(0, &ji_ptr));
  TEST_ASSERT_EQUAL_PTR(expected, ji_ptr);
}

/*
 * asserts no job is selected with min_priority
 */
static void
s_assert_select_next_not_found(uint8_t min_priority) {
  dbmgr_job_info_t ji_ptr = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_FOUND, s_fair_share_sched_select_next(min_priority, &ji_ptr));
  TEST_ASSERT_NULL(ji_ptr);
}

#define S_GROUP_COUNT 10

/*
 * creates grp0..grp<N-1>
 * equal remaining time ties on strcmp(group_id)
 * so the round-robin ring order is ascending
 */
static void
s_create_groups(void) {
  dbmgr_group_info_t gi_ptr = NULL;
  char group_id[16];

  for (int g = 0; g < S_GROUP_COUNT; g++) {
    snprintf(group_id, sizeof(group_id), "grp%d", g);
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_create_group(group_id, 0, 0, &gi_ptr));
  }
}

typedef struct {
  const char *group_id;
  uint8_t priority;
} s_job_spec_t;

/*
 * shared job fixture for tests 3-6
 * array order == expected select_next() order
 */
static const s_job_spec_t s_shared_job_specs[] = {
  {"grp0", 9}, {"grp1", 9}, {"grp2", 9},
  {"grp3", 6}, {"grp5", 6}, {"grp7", 6},
  {"grp9", 2},
  {"grp0", 0}, {"grp4", 0}, {"grp6", 0}, {"grp8", 0},
};
#define S_SHARED_JOB_COUNT (sizeof(s_shared_job_specs) / sizeof(s_shared_job_specs[0]))

static void
s_create_shared_jobs(dbmgr_job_info_t jobs_out[S_SHARED_JOB_COUNT]) {
  s_create_groups();

  for (size_t i = 0; i < S_SHARED_JOB_COUNT; i++) {
    TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                      dbmgr_ji_create_job("user1", s_shared_job_specs[i].group_id,
                                          s_shared_job_specs[i].priority, "qprogram-data",
                                          SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                          SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                          SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                          "remark", "user-token", &jobs_out[i]));
  }
}

static void
s_enqueue_shared_jobs(dbmgr_job_info_t jobs[S_SHARED_JOB_COUNT]) {
  for (size_t i = 0; i < S_SHARED_JOB_COUNT; i++) {
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(jobs[i]));
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_enqueue(jobs[i]));
  }
}

void setUp(void) {
  remove_db_files("setUp - fair_share");
  create_db_files("setUp - fair_share");

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_db_initialize(SQC_RPC_SCHED_UT_DB_FILE));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_group_info_initialize());
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_job_info_initialize());
}

void tearDown(void) {
  s_fair_share_sched_priority_contexts_teardown();
  s_initialized = false;

  s_dbmgr_job_info_finalize();
  s_dbmgr_group_info_finalize();
  s_dbmgr_db_finalize();

  remove_db_files("tearDown - fair_share");
}

/*
 * 10 groups + initialize(): every priority gets rr_count==10, all groups in
 * its hashmap, and a ring ordered grp0..grp9 that closes after 10 nodes
 */
void test_fair_share_sched_initialize_builds_pq_ctx(void) {
  s_create_groups();

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());
  TEST_ASSERT_TRUE(s_initialized);

  for (int pri = 0; pri < SQC_RPC_SCHED_PQ_NUM; pri++) {
    fair_share_sched_priority_ctx_t *ctx = &s_pq_ctx[pri];
    fair_share_sched_group_entry_t *node;
    char group_id[16];
    void *val = NULL;

    TEST_ASSERT_NOT_NULL(ctx->rwlck_);
    TEST_ASSERT_NOT_NULL(ctx->group_map);
    TEST_ASSERT_NOT_NULL(ctx->head);
    TEST_ASSERT_EQUAL(S_GROUP_COUNT, ctx->rr_count);

    // every group registered, with a matching group_id and a fresh empty queue
    for (int g = 0; g < S_GROUP_COUNT; g++) {
      fair_share_sched_group_entry_t *entry;
      dbmgr_job_info_t got_job = NULL;

      snprintf(group_id, sizeof(group_id), "grp%d", g);
      TEST_ASSERT_EQUAL(SQC_RESULT_OK, sqc_hashmap_find_no_lock(&ctx->group_map, group_id, &val));
      TEST_ASSERT_NOT_NULL(val);

      entry = (fair_share_sched_group_entry_t *)val;
      TEST_ASSERT_EQUAL_STRING(group_id, entry->group_id);

      // freshly registered group's queue must start empty
      (void)sqc_bbq_get(&entry->group_q, &got_job, dbmgr_job_info_t, 0LL);
      TEST_ASSERT_NULL(got_job);
    }

    // ring:
    // - ascending group_id order
    // - closes after S_GROUP_COUNT nodes (last->next == head)
    // - each node is the same entry the hashmap holds
    node = ctx->head;
    for (int g = 0; g < S_GROUP_COUNT; g++) {
      void *hashmap_val = NULL;

      snprintf(group_id, sizeof(group_id), "grp%d", g);
      TEST_ASSERT_EQUAL_STRING(group_id, node->group_id);

      TEST_ASSERT_EQUAL(SQC_RESULT_OK, sqc_hashmap_find_no_lock(&ctx->group_map, group_id, &hashmap_val));
      TEST_ASSERT_EQUAL_PTR(hashmap_val, node);

      node = node->next;
    }
    TEST_ASSERT_EQUAL_PTR(ctx->head, node);
  }
}

/*
 * 10 groups + initialize() then finalize(): every priority's rwlck_/
 * group_map/head/cursor go back to NULL and rr_count to 0
 */
void test_fair_share_sched_finalize_releases_pq_ctx(void) {
  s_create_groups();

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());
  TEST_ASSERT_TRUE(s_initialized);

  s_fair_share_sched_finalize();

  TEST_ASSERT_FALSE(s_initialized);
  for (int pri = 0; pri < SQC_RPC_SCHED_PQ_NUM; pri++) {
    fair_share_sched_priority_ctx_t *ctx = &s_pq_ctx[pri];

    TEST_ASSERT_NULL(ctx->rwlck_);
    TEST_ASSERT_NULL(ctx->group_map);
    TEST_ASSERT_NULL(ctx->head);
    TEST_ASSERT_NULL(ctx->cursor);
    TEST_ASSERT_EQUAL(0, ctx->rr_count);
  }
}

/*
 * enqueue() all 11 shared jobs: each stays QUEUED in DB and is put on its
 * (priority, group) queue
 */
void test_fair_share_sched_enqueue_puts_job_on_group_queue(void) {
  dbmgr_job_info_t jobs[S_SHARED_JOB_COUNT];
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

  s_create_shared_jobs(jobs);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  s_enqueue_shared_jobs(jobs);

  for (size_t i = 0; i < S_SHARED_JOB_COUNT; i++) {
    fair_share_sched_priority_ctx_t *ctx = &s_pq_ctx[s_shared_job_specs[i].priority];
    fair_share_sched_group_entry_t *entry = NULL;
    dbmgr_job_info_t got_job = NULL;
    void *val = NULL;

    TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(jobs[i], &status));
    TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_QUEUED, status);

    TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                      sqc_hashmap_find_no_lock(&ctx->group_map, s_shared_job_specs[i].group_id, &val));
    entry = (fair_share_sched_group_entry_t *)val;
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, sqc_bbq_get(&entry->group_q, &got_job, dbmgr_job_info_t, 0LL));
    TEST_ASSERT_EQUAL_PTR(jobs[i], got_job);
  }
}

/*
 * one select_next() returns jobs[0] (grp0@priority9:
 * highest priority, first in ring)
 */
void test_fair_share_sched_select_next_returns_first_job(void) {
  dbmgr_job_info_t jobs[S_SHARED_JOB_COUNT];

  s_create_shared_jobs(jobs);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());
  s_enqueue_shared_jobs(jobs);

  // grp0@priority9: highest priority, first in ring
  s_assert_select_next(jobs[0]);
}

/*
 * 7 select_next() calls drain priorities 9/6/2 in jobs[0..6] order
 * priority-0 jobs must still be sitting in their queues
 */
void test_fair_share_sched_select_next_prefers_higher_priority(void) {
  dbmgr_job_info_t jobs[S_SHARED_JOB_COUNT];
  const size_t higher_priority_count = 7; /* priority 9 (3) + 6 (3) + 2 (1) */

  s_create_shared_jobs(jobs);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());
  s_enqueue_shared_jobs(jobs);

  for (size_t i = 0; i < higher_priority_count; i++) {
    s_assert_select_next(jobs[i]);
  }

  // the priority-0 jobs must still be untouched
  for (size_t i = higher_priority_count; i < S_SHARED_JOB_COUNT; i++) {
    fair_share_sched_priority_ctx_t *ctx = &s_pq_ctx[s_shared_job_specs[i].priority];
    fair_share_sched_group_entry_t *entry = NULL;
    dbmgr_job_info_t got_job = NULL;
    void *val = NULL;

    TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                      sqc_hashmap_find_no_lock(&ctx->group_map, s_shared_job_specs[i].group_id, &val));
    entry = (fair_share_sched_group_entry_t *)val;
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, sqc_bbq_get(&entry->group_q, &got_job, dbmgr_job_info_t, 0LL));
    TEST_ASSERT_EQUAL_PTR(jobs[i], got_job);
  }
}

/*
 * 11 select_next() calls match s_shared_job_specs order exactly (priority
 * descending, round-robin, empty groups skipped)
 * a 12th finds nothing
 */
void test_fair_share_sched_select_next_round_robins_within_priority(void) {
  dbmgr_job_info_t jobs[S_SHARED_JOB_COUNT];

  s_create_shared_jobs(jobs);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());
  s_enqueue_shared_jobs(jobs);

  for (size_t i = 0; i < S_SHARED_JOB_COUNT; i++) {
    s_assert_select_next(jobs[i]);
  }

  /* all queues empty */
  s_assert_select_next_not_found(0);
}

/*
 * min_priority 6 selects only priority 9/6 jobs (jobs[0..5])
 * priority 2/0 jobs stay queued and are selected with min_priority 0
 */
void test_fair_share_sched_select_next_honors_min_priority(void) {
  dbmgr_job_info_t jobs[S_SHARED_JOB_COUNT];
  dbmgr_job_info_t ji_ptr = NULL;
  const size_t min_priority_count = 6; /* priority 9 (3) + 6 (3) */

  s_create_shared_jobs(jobs);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());
  s_enqueue_shared_jobs(jobs);

  for (size_t i = 0; i < min_priority_count; i++) {
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_select_next(6, &ji_ptr));
    TEST_ASSERT_EQUAL_PTR(jobs[i], ji_ptr);
  }

  s_assert_select_next_not_found(6);

  // lower priority jobs are still queued
  for (size_t i = min_priority_count; i < S_SHARED_JOB_COUNT; i++) {
    s_assert_select_next(jobs[i]);
  }
}

/* requeue(), has_queued(): preempted jobs */

/*
 * creates a job of the group/priority with the creation time, QUEUED in DB
 */
static dbmgr_job_info_t
s_create_queued_job(const char *group_id, uint8_t priority, sqc_chrono_t created_time) {
  dbmgr_job_info_t ji_ptr = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", group_id, priority, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &ji_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(ji_ptr));
  ji_ptr->created_time = created_time;

  return ji_ptr;
}

/*
 * requeued jobs are selected in creation order, before the groups' jobs of the
 * same priority, and after higher priority jobs; their priority is unchanged
 */
void test_fair_share_sched_requeue_selected_first_in_creation_order(void) {
  dbmgr_job_info_t job_new;
  dbmgr_job_info_t job_old_a;
  dbmgr_job_info_t job_old_b;
  dbmgr_job_info_t job_high;
  uint8_t priority = 0;

  s_create_groups();
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  // a job submitted after the preempted ones
  job_new = s_create_queued_job("grp0", 3, 300);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_enqueue(job_new));
  job_high = s_create_queued_job("grp1", 5, 400);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_enqueue(job_high));

  // preempted jobs come back in any order
  job_old_b = s_create_queued_job("grp2", 3, 200);
  job_old_a = s_create_queued_job("grp3", 3, 100);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_requeue(job_old_b));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_requeue(job_old_a));

  TEST_ASSERT_EQUAL_PTR(job_old_a, s_pq_ctx[3].requeue_head->ji_ptr);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_priority(job_old_a, &priority));
  TEST_ASSERT_EQUAL(3, priority);

  s_assert_select_next(job_high);
  s_assert_select_next(job_old_a);
  s_assert_select_next(job_old_b);
  s_assert_select_next(job_new);
  s_assert_select_next_not_found(0);
  TEST_ASSERT_NULL(s_pq_ctx[3].requeue_head);
}

/* a requeued job with the same creation time goes after the ones already requeued */
void test_fair_share_sched_requeue_same_created_time_keeps_arrival_order(void) {
  dbmgr_job_info_t job_first;
  dbmgr_job_info_t job_second;

  s_create_groups();
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  job_first = s_create_queued_job("grp0", 0, 100);
  job_second = s_create_queued_job("grp1", 0, 100);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_requeue(job_first));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_requeue(job_second));

  s_assert_select_next(job_first);
  s_assert_select_next(job_second);
}

/*
 * has_queued() sees group queues and requeue lists down to min_priority and
 * takes no job; a job left in a requeue list is freed by the teardown
 */
void test_fair_share_sched_has_queued(void) {
  dbmgr_job_info_t job_mid;
  dbmgr_job_info_t job_high;
  fair_share_sched_group_entry_t *entry = NULL;
  void *val = NULL;

  s_create_groups();
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  TEST_ASSERT_FALSE(s_fair_share_sched_has_queued(0));

  job_mid = s_create_queued_job("grp4", 5, 100);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_enqueue(job_mid));

  TEST_ASSERT_FALSE(s_fair_share_sched_has_queued(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  TEST_ASSERT_TRUE(s_fair_share_sched_has_queued(5));
  TEST_ASSERT_TRUE(s_fair_share_sched_has_queued(0));

  // still queued
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, sqc_hashmap_find_no_lock(&s_pq_ctx[5].group_map, "grp4", &val));
  entry = (fair_share_sched_group_entry_t *)val;
  TEST_ASSERT_EQUAL(1, sqc_bbq_size(&entry->group_q));

  job_high = s_create_queued_job("grp0", SQC_RPC_SCHED_MAX_PRIORITY, 200);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_requeue(job_high));
  TEST_ASSERT_TRUE(s_fair_share_sched_has_queued(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  TEST_ASSERT_TRUE(s_fair_share_sched_has_queued(SQC_RPC_SCHED_MAX_PRIORITY));
  TEST_ASSERT_NOT_NULL(s_pq_ctx[SQC_RPC_SCHED_MAX_PRIORITY].requeue_head);
}

/* restore_jobs(): recovers jobs left over from a previous run */

/*
 * a leftover RUNNING job -> CANCELLED after initialize()
 * an untouched CREATED job is left unchanged
 */
void test_fair_share_sched_restore_jobs_cancels_running_jobs(void) {
  dbmgr_group_info_t gi_ptr = NULL;
  dbmgr_job_info_t job_running = NULL;
  dbmgr_job_info_t job_created = NULL;
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_create_group("grp0", 0, 0, &gi_ptr));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_running));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_created));

  /* CREATED -> QUEUED -> RUNNING: simulate a leftover RUNNING job */
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(job_running));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_running(job_running));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(job_running, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_CANCELLED, status);

  /* untouched job must stay CREATED */
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(job_created, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_CREATED, status);
}

/*
 * 3 leftover QUEUED jobs (same group/priority, created A,B,C) are
 * re-enqueued and selected in creation order
 */
void test_fair_share_sched_restore_jobs_reenqueues_queued_jobs_in_creation_order(void) {
  dbmgr_group_info_t gi_ptr = NULL;
  dbmgr_job_info_t job_a = NULL;
  dbmgr_job_info_t job_b = NULL;
  dbmgr_job_info_t job_c = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_create_group("grp0", 0, 0, &gi_ptr));

  /* same group/priority so round-robin can't affect creation-time order */
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_a));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_b));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_c));

  /* simulate leftover QUEUED jobs from a previous run */
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(job_a));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(job_b));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(job_c));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  s_assert_select_next(job_a);
  s_assert_select_next(job_b);
  s_assert_select_next(job_c);
}

/*
 * a leftover PREEMPTING job -> QUEUED (run cleared) and re-enqueued in
 * creation order with the leftover QUEUED jobs
 */
void test_fair_share_sched_restore_jobs_requeues_preempting_jobs(void) {
  dbmgr_group_info_t gi_ptr = NULL;
  dbmgr_job_info_t job_preempting = NULL;
  dbmgr_job_info_t job_queued = NULL;
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;
  size_t qc_job_id_len = 1;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_create_group("grp0", 0, 0, &gi_ptr));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_preempting));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_queued));

  /* QUEUED -> RUNNING -> PREEMPTING: simulate a stop during the preemption */
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(job_preempting));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_running(job_preempting));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_set_qc_job_id(job_preempting, "qc-job-id"));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_preempting(job_preempting));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(job_queued));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(job_preempting, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_QUEUED, status);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_qc_job_id_len(job_preempting, &qc_job_id_len));
  TEST_ASSERT_EQUAL(0, qc_job_id_len);

  /* created first, so selected first */
  s_assert_select_next(job_preempting);
  s_assert_select_next(job_queued);
  s_assert_select_next_not_found(0);
}

/*
 * leftover QUEUED jobs that may use a user token -> CANCELLED
 * a normal QUEUED job is re-enqueued and actually selected
 */
void test_fair_share_sched_restore_jobs_cancels_queued_jobs_needing_user_token(void) {
  dbmgr_group_info_t gi_ptr = NULL;
  dbmgr_job_info_t job_user_token = NULL;
  dbmgr_job_info_t job_both_token = NULL;
  dbmgr_job_info_t job_slurm_user_token = NULL;
  dbmgr_job_info_t job_normal = NULL;
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_create_group("grp0", 0, 0, &gi_ptr));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_user_token));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_both_token));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_slurm_user_token));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &job_normal));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(job_user_token));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(job_both_token));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(job_slurm_user_token));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(job_normal));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  /* token unavailable after restart: must be cancelled */
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(job_user_token, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_CANCELLED, status);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(job_both_token, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_CANCELLED, status);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(job_slurm_user_token, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_CANCELLED, status);

  /* re-enqueued, stays QUEUED */
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(job_normal, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_QUEUED, status);

  s_assert_select_next(job_normal);
  s_assert_select_next_not_found(0);
}

/*
 * Negative test cases for private methods
 */

/* enqueue(): error paths */

/* NULL job -> SQC_RESULT_INVALID_ARGS (no initialize() needed) */
void test_negative_fair_share_sched_enqueue_rejects_null_job(void) {
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, s_fair_share_sched_enqueue(NULL));
}

/*
 * job with an unregistered group_id -> SQC_RESULT_ANY_RUNTIME_ERROR
 * DB status stays QUEUED; the caller handles the failure
 */
void test_negative_fair_share_sched_enqueue_rejects_unknown_group(void) {
  dbmgr_job_info_t ji_ptr = NULL;
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

  s_create_groups();
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "ghost-group", 0, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &ji_ptr));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(ji_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_ANY_RUNTIME_ERROR, s_fair_share_sched_enqueue(ji_ptr));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(ji_ptr, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_QUEUED, status);
}

/*
 * queue filled to SQC_RPC_SCHED_PQ_LEN -> enqueue returns SQC_RESULT_TIMEDOUT
 * DB status stays QUEUED; the caller handles the failure
 */
void test_negative_fair_share_sched_enqueue_returns_timedout_when_queue_full(void) {
  dbmgr_group_info_t gi_ptr = NULL;
  dbmgr_job_info_t ji_ptr = NULL;
  dbmgr_job_info_t dummy_job = (dbmgr_job_info_t)0x1;
  const uint8_t priority = 3;
  fair_share_sched_priority_ctx_t *ctx = &s_pq_ctx[priority];
  fair_share_sched_group_entry_t *entry = NULL;
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;
  void *val = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_create_group("grp0", 0, 0, &gi_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, sqc_hashmap_find_no_lock(&ctx->group_map, "grp0", &val));
  entry = (fair_share_sched_group_entry_t *)val;
  for (size_t i = 0; i < (size_t)SQC_RPC_SCHED_PQ_LEN; i++) {
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, sqc_bbq_put(&entry->group_q, &dummy_job, dbmgr_job_info_t, 0LL));
  }

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", priority, "qprogram-data",
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "user-token", &ji_ptr));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(ji_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_TIMEDOUT, s_fair_share_sched_enqueue(ji_ptr));

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(ji_ptr, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_QUEUED, status);
}

/* select_next(): error paths */

/* NULL ji_ptr -> SQC_RESULT_INVALID_ARGS (no initialize() needed) */
void test_negative_fair_share_sched_select_next_rejects_null_job(void) {
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, s_fair_share_sched_select_next(0, NULL));
}

/* min_priority above the max priority -> SQC_RESULT_INVALID_ARGS */
void test_negative_fair_share_sched_select_next_rejects_invalid_min_priority(void) {
  dbmgr_job_info_t ji_ptr = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    s_fair_share_sched_select_next(SQC_RPC_SCHED_MAX_PRIORITY + 1, &ji_ptr));
  TEST_ASSERT_NULL(ji_ptr);
}

/* requeue(), has_queued(): error paths */

/* NULL job -> SQC_RESULT_INVALID_ARGS (no initialize() needed) */
void test_negative_fair_share_sched_requeue_rejects_null_job(void) {
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, s_fair_share_sched_requeue(NULL));
}

/* min_priority above the max priority -> false */
void test_negative_fair_share_sched_has_queued_rejects_invalid_min_priority(void) {
  TEST_ASSERT_FALSE(s_fair_share_sched_has_queued(SQC_RPC_SCHED_MAX_PRIORITY + 1));
}

/* initialize(): error/boundary paths */

/*
 * no groups in DB -> initialize() returns non-OK, s_initialized stays false
 * (exact rc is a dbmgr-layer quirk, see job-sched-ut.md)
 */
void test_negative_fair_share_sched_initialize_returns_error_when_no_groups(void) {
  TEST_ASSERT_NOT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());
  TEST_ASSERT_FALSE(s_initialized);
}

/* a second initialize() call returns OK without rebuilding s_pq_ctx */
void test_fair_share_sched_initialize_is_idempotent(void) {
  fair_share_sched_group_entry_t *head_before;

  s_create_groups();
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());
  head_before = s_pq_ctx[0].head;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_fair_share_sched_initialize());

  TEST_ASSERT_EQUAL_PTR(head_before, s_pq_ctx[0].head);
}

