#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   April 2026
 *
 * Autodoc:   yes
 * ----------------------------------------------------------------------
 */

/**
 * @file logging_guard.h
 * @brief Common logging configuration for VneIo examples (headless I/O demos).
 *
 * Mirrors vneinteraction/examples/common/logging_guard.h. The examples always link vnelogging.
 */

#include <vertexnova/logging/logging.h>

CREATE_VNE_LOGGER_CATEGORY("vne.io.examples")

namespace vne::io::examples {

/**
 * @class LoggingGuard
 * @brief RAII guard for console logging configuration in examples.
 *
 * Initializes the logging system with console output in its constructor
 * and shuts it down in its destructor. Construct at the start of each
 * run*Example() entry point (same pattern as VneInteraction examples).
 *
 * Usage:
 * @code
 * int runMyExample() {
 *     LoggingGuard logging_guard;
 *     // ... example code ...
 *     return 0;
 * }
 * @endcode
 */
class LoggingGuard {
   public:
    LoggingGuard() {
        vne::log::LoggerConfig config;
        config.name = vne::log::kDefaultLoggerName;
        config.sink = vne::log::LogSinkType::eConsole;
        config.console_pattern = "[%l] [%n] %v";
        config.log_level = vne::log::LogLevel::eInfo;
        config.async = false;

        vne::log::Logging::configureLogger(config);
    }

    ~LoggingGuard() { vne::log::Logging::shutdown(); }

    LoggingGuard(const LoggingGuard&) = delete;
    LoggingGuard& operator=(const LoggingGuard&) = delete;
};

}  // namespace vne::io::examples
