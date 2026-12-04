#include "cbot/base/runtime/http_client.hpp"

#include <httplib/httplib.h>

namespace cbot::base {
namespace {

void ConfigureClient(httplib::Client& cli, const HttpOptions& opts) {
  cli.set_connection_timeout(opts.connect_timeout_sec, 0);
  cli.set_read_timeout(opts.read_timeout_sec, 0);
  cli.set_write_timeout(opts.write_timeout_sec, 0);
  cli.enable_server_certificate_verification(opts.verify_ssl);
}

Result<HttpResponse> ToResult(const httplib::Result& res) {
  if (!res) {
    return Err(ErrorCode::kHttpError, httplib::to_string(res.error()));
  }
  return Ok(HttpResponse{res->status, res->body});
}

}  // namespace

Result<HttpResponse> HttpClient::Get(const std::string& base_url,
                                     const std::string& path,
                                     const HttpOptions& opts) {
  httplib::Client cli(base_url);
  ConfigureClient(cli, opts);
  return ToResult(cli.Get(path));
}

Result<HttpResponse> HttpClient::PostJson(const std::string& base_url,
                                          const std::string& path,
                                          const std::string& json_body,
                                          const HttpOptions& opts) {
  httplib::Client cli(base_url);
  ConfigureClient(cli, opts);
  return ToResult(cli.Post(path, json_body, "application/json"));
}

}  // namespace cbot::base
