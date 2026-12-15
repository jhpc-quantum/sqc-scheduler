#include "sqc_apis.h"
#include "sqc_rpc_sched_conf.h"

#include "dbmgr_db.h"
#include "dbmgr_backend_info.h"
#include "dbmgr_types_internal.h"

static sqc_hashmap_t backend_info_hashmap = NULL;

static inline void
s_dbmgr_backend_info_record_rlock(dbmgr_backend_info_t bi_ptr) {
  if (bi_ptr != NULL) {
    (void)sqc_rwlock_reader_lock(&bi_ptr->rwlck_);
  }
}


static inline void
s_dbmgr_backend_info_record_wlock(dbmgr_backend_info_t bi_ptr) {
  if (bi_ptr != NULL) {
    (void)sqc_rwlock_writer_lock(&bi_ptr->rwlck_);
  }
}


static inline void
s_dbmgr_backend_info_record_unlock(dbmgr_backend_info_t bi_ptr) {
  if (bi_ptr != NULL) {
    (void)sqc_rwlock_unlock(&bi_ptr->rwlck_);
  }
}


static inline bool
s_dbmgr_backend_info_is_valid_kind(sqc_rpc_sched_backend_info_kind_t kind) {
  return (kind == SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION ||
          kind == SQC_RPC_SCHED_BACKEND_INFO_KIND_PROPERTIES);
}


// Only IBM DACC caches backend info
static inline bool
s_dbmgr_backend_info_is_used(sqc_rpc_sched_qc_type_t qc_type) {
  return qc_type == SQC_RPC_SCHED_QC_TYPE_IBM_DACC;
}


static inline uintptr_t
s_dbmgr_backend_info_record_key(sqc_rpc_sched_qc_type_t qc_type,
                                sqc_rpc_sched_backend_info_kind_t kind) {
  return (uintptr_t)(((uint64_t)(uint32_t)qc_type << 32) | (uint64_t)(uint32_t)kind);
}


static inline sqc_result_t
s_dbmgr_backend_info_record_create(sqc_rpc_sched_qc_type_t qc_type,
                                   sqc_rpc_sched_backend_info_kind_t kind,
                                   const char *info, sqc_chrono_t fetched_time,
                                   dbmgr_backend_info_t *bi_ptr) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  size_t len;

  if (likely(bi_ptr != NULL && info != NULL && s_dbmgr_backend_info_is_valid_kind(kind))) {
    len = strlen(info);
    if (len > SQC_RPC_SCHED_BACKEND_INFO_MAX_SIZE) {
      return SQC_RESULT_TOO_LONG;
    }

    *bi_ptr = malloc(sizeof(**bi_ptr));
    if (*bi_ptr == NULL) {
      return SQC_RESULT_NO_MEMORY;
    }

    (*bi_ptr)->rwlck_ = NULL;
    if ((rc = sqc_rwlock_create(&((*bi_ptr)->rwlck_))) != SQC_RESULT_OK) {
      goto error;
    }

    memcpy((*bi_ptr)->info, info, len);
    (*bi_ptr)->info[len] = '\0';
    (*bi_ptr)->info_len = len;

    (*bi_ptr)->qc_type = qc_type;

    (*bi_ptr)->kind = kind;

    (*bi_ptr)->fetched_time = fetched_time;

    (*bi_ptr)->created_time = sqc_chrono_now();
    (*bi_ptr)->update_time = (*bi_ptr)->created_time;

    return SQC_RESULT_OK;
  } else {
    return SQC_RESULT_INVALID_ARGS;
  }

error:
  if (*bi_ptr != NULL) {
    if ((*bi_ptr)->rwlck_ != NULL) {
      sqc_rwlock_destroy(&(*bi_ptr)->rwlck_);
    }
    free((void *) *bi_ptr);
    *bi_ptr = NULL;
  }
  return rc;
}


static inline void
s_dbmgr_backend_info_record_destroy(dbmgr_backend_info_t bi_ptr) {
  if (bi_ptr != NULL) {
    if (bi_ptr->rwlck_ != NULL) {
      (void)sqc_rwlock_destroy(&(bi_ptr->rwlck_));
    }
  }

  free(bi_ptr);
}


static inline sqc_result_t
s_dbmgr_backend_info_record_find(sqc_rpc_sched_qc_type_t qc_type,
                                 sqc_rpc_sched_backend_info_kind_t kind,
                                 dbmgr_backend_info_t *bi_ptr) {
  if (likely(backend_info_hashmap != NULL)) {
    if (likely(bi_ptr != NULL)) {
      return sqc_hashmap_find(&backend_info_hashmap,
                              (void *)s_dbmgr_backend_info_record_key(qc_type, kind),
                              (void **)bi_ptr);
    }

    return SQC_RESULT_INVALID_ARGS;
  } else {
    return SQC_RESULT_NOT_STARTED;
  }
}


static inline sqc_result_t
s_dbmgr_backend_info_record_add(dbmgr_backend_info_t bi_ptr) {
  void *add_val = bi_ptr;

  if (likely(backend_info_hashmap != NULL)) {
    if (likely(bi_ptr != NULL)) {
      // Pass a copy since sqc_hashmap_add() overwrites it with the old value
      return sqc_hashmap_add(&backend_info_hashmap,
                             (void *)s_dbmgr_backend_info_record_key(bi_ptr->qc_type,
                                                                     bi_ptr->kind),
                             &add_val, false);
    }

    return SQC_RESULT_INVALID_ARGS;
  } else {
    return SQC_RESULT_NOT_STARTED;
  }
}


static inline sqc_result_t
s_dbmgr_backend_info_record_update(dbmgr_backend_info_t bi_ptr, const char *info,
                                   sqc_chrono_t fetched_time) {
  size_t len;

  if (likely(bi_ptr != NULL && info != NULL)) {
    len = strlen(info);
    if (len > SQC_RPC_SCHED_BACKEND_INFO_MAX_SIZE) {
      return SQC_RESULT_TOO_LONG;
    }

    s_dbmgr_backend_info_record_wlock(bi_ptr);
    {
      memcpy(bi_ptr->info, info, len);
      bi_ptr->info[len] = '\0';
      bi_ptr->info_len = len;

      bi_ptr->fetched_time = fetched_time;

      bi_ptr->update_time = sqc_chrono_now();

      // Update DB under the record lock (failure is not fatal for the cache)
      if (dbmgr_db_backend_info_upsert_record(bi_ptr->qc_type, bi_ptr->kind, bi_ptr->info,
                                              bi_ptr->fetched_time, bi_ptr->created_time,
                                              bi_ptr->update_time) != SQC_RESULT_OK) {
        sqc_msg_error("Failed to save backend info to DB: qc_type=%d, kind=%d\n",
                      (int)bi_ptr->qc_type, (int)bi_ptr->kind);
      }
    }
    s_dbmgr_backend_info_record_unlock(bi_ptr);

    return SQC_RESULT_OK;
  } else {
    return SQC_RESULT_INVALID_ARGS;
  }
}


static void
s_dbmgr_backend_info_record_freeup(void *bi_ptr) {
  s_dbmgr_backend_info_record_destroy((dbmgr_backend_info_t)bi_ptr);
}


static inline sqc_result_t
s_dbmgr_backend_info_add_empty_record(sqc_rpc_sched_qc_type_t qc_type,
                                      sqc_rpc_sched_backend_info_kind_t kind) {
  dbmgr_backend_info_t bi_ptr = NULL;
  sqc_result_t rc;

  rc = s_dbmgr_backend_info_record_find(qc_type, kind, &bi_ptr);
  if (rc != SQC_RESULT_NOT_FOUND) {
    return rc; // OK: already loaded from DB
  }

  // Empty record (info_len == 0) is treated as a cache miss
  rc = s_dbmgr_backend_info_record_create(qc_type, kind, "", 0, &bi_ptr);
  if (rc != SQC_RESULT_OK) {
    return rc;
  }

  rc = s_dbmgr_backend_info_record_add(bi_ptr);
  if (rc != SQC_RESULT_OK) {
    s_dbmgr_backend_info_record_destroy(bi_ptr);
  }

  return rc;
}


static sqc_result_t
s_dbmgr_backend_info_initialize(void) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  sqc_rpc_sched_qc_type_t qc_type;
  if ((rc = sqc_hashmap_create(&backend_info_hashmap,
                               SQC_HASHMAP_TYPE_ONE_WORD,
                               s_dbmgr_backend_info_record_freeup)) != SQC_RESULT_OK) {
    sqc_perror(rc);
  }

  // Skip the DB so that the backend_info table is not required
  qc_type = sqc_rpc_sched_conf_get_qc_type();
  if (!s_dbmgr_backend_info_is_used(qc_type)) {
    sqc_msg_info("Backend info is not used: qc_type=%d\n", (int)qc_type);
    return SQC_RESULT_OK;
  }

  if ((rc = dbmgr_db_backend_info_deserialize_all(&backend_info_hashmap)) == SQC_RESULT_OK) {
    sqc_msg_info("Backend info deserialized successfully\n");
  } else {
    sqc_msg_error("Failed to deserialize the backend info: %s\n", sqc_error_get_string(rc));
    return rc;
  }

  // Pre-create records for the configured qc_type so that set only updates
  if ((rc = s_dbmgr_backend_info_add_empty_record(
           qc_type, SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION)) != SQC_RESULT_OK ||
      (rc = s_dbmgr_backend_info_add_empty_record(
           qc_type, SQC_RPC_SCHED_BACKEND_INFO_KIND_PROPERTIES)) != SQC_RESULT_OK) {
    sqc_msg_error("Failed to create the backend info record: qc_type=%d, err_msg=%s\n",
                  (int)qc_type, sqc_error_get_string(rc));
  }

  return rc;
}


static void
s_dbmgr_backend_info_finalize(void) {
  sqc_hashmap_destroy(&backend_info_hashmap, true);
  backend_info_hashmap = NULL;
}


/*
 * export
 */


sqc_result_t
dbmgr_bi_get(const sqc_rpc_sched_qc_type_t qc_type,
             const sqc_rpc_sched_backend_info_kind_t kind,
             char **info, sqc_chrono_t *fetched_time) {
  dbmgr_backend_info_t bi_ptr = NULL;
  sqc_result_t rc;

  if (info != NULL && *info == NULL && fetched_time != NULL &&
      s_dbmgr_backend_info_is_valid_kind(kind)) {
    rc = s_dbmgr_backend_info_record_find(qc_type, kind, &bi_ptr);
    if (rc != SQC_RESULT_OK) {
      return rc;
    }

    s_dbmgr_backend_info_record_rlock(bi_ptr);
    {
      if (bi_ptr->info_len == 0) {
        rc = SQC_RESULT_NOT_FOUND; // not fetched yet
      } else {
        *info = strdup(bi_ptr->info);
        *fetched_time = bi_ptr->fetched_time;
        rc = (*info != NULL) ? SQC_RESULT_OK : SQC_RESULT_NO_MEMORY;
      }
    }
    s_dbmgr_backend_info_record_unlock(bi_ptr);

    return rc;
  } else {
    return SQC_RESULT_INVALID_ARGS;
  }
}


sqc_result_t
dbmgr_bi_set(const sqc_rpc_sched_qc_type_t qc_type,
             const sqc_rpc_sched_backend_info_kind_t kind,
             const char *info, const sqc_chrono_t fetched_time) {
  dbmgr_backend_info_t bi_ptr = NULL;
  sqc_result_t rc;

  if (info == NULL || s_dbmgr_backend_info_is_valid_kind(kind) == false) {
    return SQC_RESULT_INVALID_ARGS;
  }

  // Records are pre-created in initialize; NOT_FOUND means another qc_type
  rc = s_dbmgr_backend_info_record_find(qc_type, kind, &bi_ptr);
  if (rc != SQC_RESULT_OK) {
    return rc;
  }

  // Also saves to DB under the record lock
  rc = s_dbmgr_backend_info_record_update(bi_ptr, info, fetched_time);
  if (rc != SQC_RESULT_OK) {
    return rc;
  }

  return SQC_RESULT_OK;
}
