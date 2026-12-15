//
// NAME
//   check-session-server - simple session server
//
// SYNOPSIS
//   check-session-server [-4] HOST:PORT
//
// DESCRIPTION
//   'check-session-server' is a simple server that is a counterpart
//   of 'check-session-client.py'.
//
//   'check-session-server' listens on HOST:PORT and waits for a client
//   to coneect.  Each time it receives a request from the connected
//   client, it sends back the same data (i.e. ping-pong).
//
// OPTION
//   -4   creates a listening port in IPv4 if possible.
//        This option affects only when HOST is a domain name.
//
#include <stdio.h>
#include <stdlib.h>

#include "sqc_apis.h"

typedef uint32_t proc_id_t;

static const char *program_name = "s_chk-session-server";

static sqc_result_t
s_server_recv_sized_data(sqc_session_t session, char *data, size_t data_len) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;

  if (likely(session != NULL && data != NULL)) {
    char *data_ptr = data;
    ssize_t read_rest_len = (ssize_t) data_len;

    while (read_rest_len > 0) {
      ssize_t read_result_len = 0;
      sqc_result_t read_result = sqc_session_read(&session,data_ptr,
                                                  (size_t) read_rest_len,
                                                  &read_result_len);
      if (likely(read_result == SQC_RESULT_OK)) {
        if (likely(read_result_len == read_rest_len)) {
          ret = SQC_RESULT_OK;
          break;
        } else if (likely(read_result_len > 0)) {
          read_rest_len -= read_result_len;
          data_ptr += read_result_len;
        } else {
          ret = SQC_RESULT_EOF;
          break;
        }
      } else if (read_result == SQC_RESULT_POSIX_API_ERROR && errno == EINTR) {
        continue;
      } else {
        ret = read_result;
        break;
      }
    }
  } else {
    ret = SQC_RESULT_INVALID_ARGS;
  }

  return ret;
}

static sqc_result_t
s_server_send_sized_data(sqc_session_t session, const char *data,
                         size_t data_len) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;

  if (likely(session != NULL && data != NULL)) {
    const char *data_ptr = data;
    ssize_t write_rest_len = (ssize_t) data_len;

    while (write_rest_len > 0) {
      ssize_t write_result_len = 0;
      sqc_result_t write_result = sqc_session_write(&session, data_ptr,
                                                    (size_t)write_rest_len,
                                                    &write_result_len);
      if (likely(write_result == SQC_RESULT_OK)) {
        if (likely(write_result_len == write_rest_len)) {
          ret = SQC_RESULT_OK;
          break;
        } else if (likely(write_result_len > 0)) {
          write_rest_len -= write_result_len;
          data_ptr += write_result_len;
        } else {
          ret = SQC_RESULT_EOF;
          break;
        }
      } else if (write_result == SQC_RESULT_POSIX_API_ERROR &&
                 errno == EINTR) {
        continue;
      } else {
        ret = write_result;
        break;
      }
    }
  } else {
    ret = SQC_RESULT_INVALID_ARGS;
  }

  return ret;
}

static sqc_result_t
s_server_recv_request(sqc_session_t session, proc_id_t *proc_id,
                      char **body, size_t *body_len) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;

  if (likely(session != NULL && proc_id != NULL && body_len != NULL)) {
    char header[sizeof(*proc_id) + sizeof(uint32_t)];
    sqc_result_t recv_result = s_server_recv_sized_data(session, header,
                                                        sizeof(header));
    if (likely(recv_result == SQC_RESULT_OK)) {
      *proc_id = ntohl(*(uint32_t *) header);
      *body_len = ntohl(*(uint32_t *)(header + sizeof(uint32_t)));
      *body = malloc(*body_len);
      if (likely(*body != NULL)) {
        ret = s_server_recv_sized_data(session, *body, *body_len);
      } else {
        ret = SQC_RESULT_NO_MEMORY;
      }
    } else {
      ret = recv_result;
    }
  } else {
    ret = SQC_RESULT_INVALID_ARGS;
  }

  return ret;
}

static sqc_result_t
s_server_send_response(sqc_session_t session, proc_id_t proc_id,
                       const char *body, size_t body_len) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;

  if (likely(session != NULL && body != NULL)) {
    char header[sizeof(uint32_t) * 2];
    sqc_result_t send_result = SQC_RESULT_ANY_FAILURES;
    *((uint32_t *) header) = htonl(proc_id);
    *((uint32_t *) (header + sizeof(uint32_t))) = htonl((uint32_t) body_len);
    send_result = s_server_send_sized_data(session, header,
                                           sizeof(header));
    if (likely(send_result == SQC_RESULT_OK)) {
      ret = s_server_send_sized_data(session, body, body_len);
    }
  } else {
    ret = SQC_RESULT_INVALID_ARGS;
  }

  return ret;
}

static sqc_result_t
s_server_handle_request(sqc_session_t session, proc_id_t proc_id,
                        const char *body, size_t body_len) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;

  if (likely(session != NULL && body != NULL)) {
    ret = s_server_send_response(session, proc_id, body, body_len);
  } else {
    ret = SQC_RESULT_INVALID_ARGS;
  }

  return ret;
}

static sqc_result_t
s_server_communicate_with_client(sqc_session_t session) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;

  if (likely(session != NULL)) {
    bool session_ok = true;
    sqc_msg_notice("a client connected\n");

    while (session_ok) {
      proc_id_t proc_id = 0u;
      char *body = NULL;
      size_t body_len = 0u;
      sqc_result_t recv_result = s_server_recv_request(session, &proc_id,
                                                       &body, &body_len);
      if (likely(recv_result == SQC_RESULT_OK)) {
        sqc_result_t handle_result = SQC_RESULT_ANY_FAILURES;
        sqc_msg_info("received a request: proc_id=%u, body_len=%u\n",
                     (unsigned int) proc_id, (unsigned int) body_len);
        handle_result = s_server_handle_request(session, proc_id,
                                                body, body_len);
        if (likely(handle_result == SQC_RESULT_OK)) {
          sqc_msg_info("send a response: proc_id=%u, body_len=%u\n",
                       (unsigned int) proc_id, (unsigned int) body_len);
        } else {
          ret = (handle_result == SQC_RESULT_EOF) ?
            SQC_RESULT_OK : handle_result;
          session_ok = false;
        }
      } else {
        ret = (recv_result == SQC_RESULT_EOF) ? SQC_RESULT_OK : recv_result;
        session_ok = false;
      }
      free(body);
    }
  } else {
    ret = SQC_RESULT_INVALID_ARGS;
  }

  return ret;
}

static void
s_server_listen_loop(sqc_endpoint_t endpoint) {
  if (endpoint != NULL) {
    for (;;) {
      int new_fd = -1;
      struct sockaddr_storage addr;
      socklen_t addrlen = sizeof(addr);

      sqc_result_t accept_result = sqc_endpoint_accept(&endpoint, &new_fd,
                                                       &addr, &addrlen);
      if (likely(accept_result == SQC_RESULT_OK && new_fd >= 0)) {
        sqc_session_t session = NULL;
        sqc_result_t create_result = sqc_session_create_server(&session, 0u,
                                                               new_fd, &addr,
                                                               addrlen);
        if (likely(create_result == SQC_RESULT_OK && session != NULL)) {
          sqc_result_t comm_result = s_server_communicate_with_client(session);
          if (likely(comm_result == SQC_RESULT_OK)) {
            sqc_msg_notice("clinet disconnected");
          }
          sqc_session_destroy(&session);
        } else {
          sqc_msg_error("failed to create a session for a client\n");
        }
      } else {
        sqc_msg_error("failed to accept a connection from a client\n");
      }
    }
  }
}

static int
s_server_main(const char *spec, bool prefer_ipv4) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;
  sqc_endpoint_t endpoint = NULL;

  if (likely(spec != NULL)) {
    sqc_result_t create_result =
      sqc_endpoint_create(&endpoint, 0, SQC_ENDPOINT_TYPE_INET_ACCEPTOR,
                          spec, prefer_ipv4);
    if (likely(create_result == SQC_RESULT_OK)) {
      ret = sqc_endpoint_bind(&endpoint);
      if (likely(ret == SQC_RESULT_OK)) {
        sqc_msg_notice("server started\n");
        s_server_listen_loop(endpoint);
      }
    }
  } else {
    ret = SQC_RESULT_INVALID_ARGS;
  }

  if (unlikely(ret != SQC_RESULT_OK)) {
    sqc_msg_error("error: %s\n", sqc_error_get_string(ret));
  }
  sqc_msg_notice("server stopped\n");

  free(endpoint);
  return (ret == SQC_RESULT_OK) ? 0 : 1;
}

int
main(int argc, char *argv[]) {
  bool prefer_ipv4 = false;
  int arg_index = 1;
  int exit_code = 0;

  while (arg_index < argc) {
    char *arg = argv[arg_index];
    if (arg[0] == '-') {
      if (strcmp(arg, "-4") == 0) {
        prefer_ipv4 = true;
      } else if (arg[1] == '\0') {
        break;
      } else {
        fprintf(stderr, "invalid option '%s'\n", arg);
        exit(1);
      }
    } else {
      break;
    }
    arg_index++;
  }

  if (likely(arg_index + 1 == argc)) {
    char *spec = argv[arg_index];
    sqc_result_t ret = sqc_log_initialize(SQC_LOG_EMIT_TO_UNKNOWN,
                                          program_name, false, false, sqc_log_get_log_level(), 5, 0);
    if (likely(ret == SQC_RESULT_OK)) {
      exit_code = s_server_main(spec, prefer_ipv4);
    } else {
      fprintf(stderr, "failed to initialize logger: %s\n",
              sqc_error_get_string(ret));
      exit_code = 1;
    }
  } else {
    fprintf(stderr, "      %s [-4] ADDRESS:PORT\n", argv[0]);
    exit_code = 1;
  }

  return exit_code;
}
