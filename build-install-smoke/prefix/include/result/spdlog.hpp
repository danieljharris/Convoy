#pragma once

#include <result/result.hpp>
#include <result/status_log.hpp>

#include <spdlog/spdlog.h>

namespace result::log {

namespace spdlog_sink_detail {

struct SpdlogStatusLevels {
  spdlog::level::level_enum debug = spdlog::level::debug;
  spdlog::level::level_enum warn = spdlog::level::warn;
  spdlog::level::level_enum error = spdlog::level::err;
};

inline SpdlogStatusLevels& levels() {
  static SpdlogStatusLevels instance;
  return instance;
}

inline void spdlog_status_handler(StatusLevel level, const StatusIssue& issue,
                                  std::source_location where) {
  spdlog::source_loc loc{where.file_name(), static_cast<int>(where.line()),
                         where.function_name()};
  auto logger = spdlog::default_logger();
  const auto& cfg = levels();
  switch (level) {
    case StatusLevel::Ok:
      logger->log(loc, cfg.debug, "{}", issue.message);
      break;
    case StatusLevel::Warn:
      logger->log(loc, cfg.warn, "{}", issue.message);
      break;
    case StatusLevel::Error:
      logger->log(loc, cfg.error, "{}", issue.message);
      break;
    default:
      break;
  }
}

}  // namespace spdlog_sink_detail

/// Route default-status status events to spdlog via logger->log(source_loc, …)
/// so pattern placeholders %s / %g / %# / %! reflect the captured call site.
inline void install_spdlog_status_sink(
    spdlog::level::level_enum warn_level = spdlog::level::warn,
    spdlog::level::level_enum error_level = spdlog::level::err,
    spdlog::level::level_enum debug_level = spdlog::level::debug) {
  spdlog_sink_detail::levels().debug = debug_level;
  spdlog_sink_detail::levels().warn = warn_level;
  spdlog_sink_detail::levels().error = error_level;
  set_status_handler(&spdlog_sink_detail::spdlog_status_handler);
}

}  // namespace result::log
