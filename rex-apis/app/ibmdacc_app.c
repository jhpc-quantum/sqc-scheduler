#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "rexapis.h"

// Message of a failed call; err is NULL on no memory
#define ERR_MSG(err) ((err) != NULL ? (err)->message : "(no message)")

int main(void) {
    int ret;

    uint32_t qc_type = REXAPIS_QC_TYPE_IBM_DACC;
    // Endpoint URL of the Quantum System API
    const char base_url[] = "";
    // IBM Cloud API key; empty uses kApiKey in ibm_dacc_config.hpp
    const char token[] = "";
    const char qprogram[] =
        "OPENQASM 3.0; include 'stdgates.inc'; qubit[2] qubits; bit[2] bits; "
        "h qubits[0]; cx qubits[0], qubits[1]; bits = measure qubits;";
    uint32_t circuit_fmt = REXAPIS_CIRCUIT_FMT_QASM;
    uint32_t shots = 1024;
    // IBM DACC requires client-side transpilation
    uint32_t transpiler = REXAPIS_TRANSPILER_NONE;
    const char remark[] = "test IBM DACC job";
    uint32_t polling_interval = 5000;
    uint32_t max_polling_count = 720;

    printf("IBM DACC app start\n");

    int rc = -1;
    rexapis_client_t *cli = NULL;
    rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
    rexapis_submit_request_t req = REXAPIS_SUBMIT_REQUEST_INIT;
    rexapis_error_t *err = NULL;
    char *info = NULL;
    char *qc_job_id = NULL;
    uint32_t status = REXAPIS_JOB_STATUS_UNKNOW;
    char *qc_status = NULL;
    char *result = NULL;
    size_t result_len = 0;
    int succeeded = 0;

    opts.qc_type = qc_type;
    opts.base_url = base_url;
    opts.default_token = token;
    ret = rexapis_client_create(&opts, &cli, &err);
    if (ret != REXAPIS_RESULT_OK) {
        printf("Failed to rexapis_client_create: %s\n", ERR_MSG(err));
        goto cleanup;
    }

    // Only IBM DACC supports backend information
    ret = rexapis_get_backend_info(cli, NULL, REXAPIS_BACKEND_INFO_CONFIGURATION, &info, NULL, &err);
    if (ret == REXAPIS_RESULT_OK) {
        printf("rexapis_get_backend_info succeeded: %s\n", info);
    } else {
        printf("Failed to rexapis_get_backend_info: %s\n", ERR_MSG(err));
        goto cleanup;
    }

    req.qprogram = qprogram;
    req.circuit_fmt = circuit_fmt;
    req.shots = shots;
    req.transpiler = transpiler;
    req.remark = remark;
    ret = rexapis_submit_job(cli, NULL, &req, &qc_job_id, &err);
    if (ret == REXAPIS_RESULT_OK) {
        printf("rexapis_submit_job succeeded: %s\n", qc_job_id);
    } else {
        printf("Failed to rexapis_submit_job: %s\n", ERR_MSG(err));
        goto cleanup;
    }

//    ret = rexapis_cancel_job(cli, NULL, qc_job_id, &err);
//    if (ret == REXAPIS_RESULT_OK) {
//        printf("rexapis_cancel_job succeeded: %s\n", qc_job_id);
//    } else {
//        printf("Failed to rexapis_cancel_job: %s\n", ERR_MSG(err));
//        goto cleanup;
//    }

    for (uint32_t i = 0; i < max_polling_count; i++) {
        ret = rexapis_get_job_status(cli, NULL, qc_job_id, &status, &qc_status, &err);
        if (ret != REXAPIS_RESULT_OK) {
            printf("Failed to rexapis_get_job_status: %s\n", ERR_MSG(err));
            goto cleanup;
        }

        printf("rexapis_get_job_status succeeded: status=%s, qc_status=%s\n", rexapis_job_status_name(status), qc_status);
        if (status == REXAPIS_JOB_STATUS_SUCCEEDED) {
            succeeded = 1;
            break;
        } else if (status != REXAPIS_JOB_STATUS_RUNNING) {
            printf("Job execution is finished: status=%s, qc_status=%s\n", rexapis_job_status_name(status), qc_status);
            goto cleanup;
        }

        // Free the status of this poll before the next one
        free(qc_status);
        qc_status = NULL;
        usleep(polling_interval * 1000);
    }

    if (!succeeded) {
        printf("rexapis_get_job_status polling timed out\n");
        goto cleanup;
    }

    ret = rexapis_get_job_result(cli, NULL, qc_job_id, &result, &result_len, &err);
    if (ret == REXAPIS_RESULT_OK) {
        printf("rexapis_get_job_result succeeded: %s\n", result);
    } else {
        printf("Failed to rexapis_get_job_result: %s\n", ERR_MSG(err));
        goto cleanup;
    }

//    ret = rexapis_delete_job(cli, NULL, qc_job_id, &err);
//    if (ret == REXAPIS_RESULT_OK) {
//        printf("rexapis_delete_job succeeded: %s\n", qc_job_id);
//    } else {
//        printf("Failed to rexapis_delete_job: %s\n", ERR_MSG(err));
//        goto cleanup;
//    }

    rc = 0;

cleanup:
    fflush(stdout);
    free(info);
    free(qc_job_id);
    free(qc_status);
    free(result);
    rexapis_error_destroy(err);
    rexapis_client_destroy(cli);

    return rc;
}
