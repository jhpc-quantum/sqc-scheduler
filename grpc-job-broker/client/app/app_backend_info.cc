#include <fstream>
#include <iostream>
#include <sys/types.h>
#include <errno.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "job_broker.pb.h"
#include "job_broker_client.h"
#include "job_broker_ecode.h"
#include "job_broker_file_util.h"
#include "job_broker_logger_internal.h"
#include "app.h"

//
// Sends a 'backend_info' requests to gRPC server.
//
static bool
s_backend_info(job_broker_client& client, backend_info_kind_t kind) {
  // Sends a 'backend_info' requests.
  backend_info_reply reply;
  grpc::Status grpc_status = client.backend_info(kind, reply);
  std::int64_t result_code = reply.code();

  if (!grpc_status.ok()) {
    std::cout << "gRPC error: " << grpc_status.error_message() << std::endl;
    return false;
  }

  // Prints result.
  print_grpc_common_result(result_code, reply.message());

  if (result_code == RESULT_OK) {
    std::cout << "info: " << reply.info() << std::endl;
  }

  return (result_code == RESULT_OK);
}

//
// Prints help message for 'backend-info' sub-command.
//
static void
s_print_help_backend_info(const char* argv0) {
  std::string prog = get_path_basename(argv0);
  std::cout << "Usage: " << prog << " backend-info [OPTION...] KIND"
            << std::endl;
  std::cout << "       " << prog << " backend-info --help"
            << std::endl
            << std::endl;
  std::cout << "Options:" << std::endl;
  std::cout << "  --conf-dir=DIR       directory where JWT token file exists" << std::endl;
  std::cout << "                       (default: " << get_default_conf_dir() << ")"
            << std::endl;
  std::cout << "  --server=HOST:PORT   gRPC server (default: env $SQC_GRPC_SERVER)"
            << std::endl;
  std::cout << std::endl;
  std::cout << "Arguments:" << std::endl;
  std::cout << "  KIND                 kind of backend information (configuration or properties)"
            << std::endl;
}

//
// Main function for 'backend-info' sub command.
//
int
do_subcmd_backend_info(int argc, char* argv[], int optind) {
  std::string server = get_default_server();
  std::string conf_dir = get_default_conf_dir();

  for (; optind < argc; optind++) {
    std::string arg = argv[optind];
    if (arg == "--") {
      optind += 1;
      break;
    } else if (arg.compare(0u, 1, "-") != 0) {
      break;
    } else if (arg == "--help") {
      s_print_help_backend_info(argv[0]);
      return 0;
    } else if (parse_option_with_value(arg, "--server", server)) {
      ; // nothing to do.
    } else if (parse_option_with_value(arg, "--conf-dir", conf_dir)) {
      ; // nothing to do.
    } else {
      std::cerr << "Invalid option '" << arg << "'" << std::endl;
      return 1;
    }
  }

  if (optind + 1 != argc) {
    std::cerr << "The invalid number of arguments given to 'backend-info'" << std::endl;
    return 1;
  } else if (server.length() == 0u) {
    std::cerr << "no server specified" << std::endl;
    return 1;
  }

  backend_info_kind_t kind;
  if (::strcmp(argv[optind], "configuration") == 0) {
    kind = BACKEND_INFO_KIND_CONFIGURATION;
  } else if (::strcmp(argv[optind], "properties") == 0) {
    kind = BACKEND_INFO_KIND_PROPERTIES;
  } else {
    std::cerr << "Invalid KIND: '" << argv[optind] << "'" << std::endl;
    return 1;
  }

  job_broker_client* client = create_job_broker_client(server, conf_dir);
  if (client == nullptr) {
    return 1;
  }
  bool result = s_backend_info(*client, kind);
  delete client;
  return result ? 0 : 1;
}
