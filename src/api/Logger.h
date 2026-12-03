/*
 *   AviTab - Aviator's Virtual Tablet
 *   Copyright (C) 2018-2026 Folke Will and Avitab Contributors
 *
 *   This program is free software: you can redistribute it and/or modify
 *   it under the terms of the GNU Affero General Public License as published by
 *   the Free Software Foundation, either version 3 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU Affero General Public License for more details.
 *
 *   You should have received a copy of the GNU Affero General Public License
 *   along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once

#include <memory>
#include <filesystem>

#if defined(LOG) || defined(LOGF) || defined(LOGE) || defined(LOGS) || defined(LOGW) || defined(LOGI) || defined(LOGD) || defined(UNIMPLEMENTED)|| defined(UNTESTED)
#error "Oh dear! Some of Avitab's logging macros are already defined in the macro namespace!"
#endif

// The LOGx macros simplify the logging interface by automating the capturing
// of file and line number. The macros can be used inside classes that are
// derived from the Logger class or have a function message() in scope with the
// same prototype.

#define LOGF(M) message(__FILE__,__LINE__,logger::Logger::Severity::F,M)
#define LOGE(M) message(__FILE__,__LINE__,logger::Logger::Severity::E,M)
#define LOGS(M) message(__FILE__,__LINE__,logger::Logger::Severity::S,M)
#define LOGW(M) message(__FILE__,__LINE__,logger::Logger::Severity::W,M)
#define LOGI(M) message(__FILE__,__LINE__,logger::Logger::Severity::I,M)
#define LOGD(M) message(__FILE__,__LINE__,logger::Logger::Severity::D,M)

// These are variants which don't require derivation from a Logger object (but have more overhead).

#if defined(gLOGF) || defined(gLOGE) || defined(gLOGS) || defined(gLOGW) || defined(gLOGI) || defined(gLOGD)
#error "Oh dear! Some of Avitab's logging macros are already defined in the macro namespace!"
#endif
#define gLOGF(G,M) (logger::message(__FILE__,__LINE__,logger::Logger::Severity::F,M,G))
#define gLOGE(G,M) (logger::message(__FILE__,__LINE__,logger::Logger::Severity::E,M,G))
#define gLOGS(G,N) (logger::message(__FILE__,__LINE__,logger::Logger::Severity::S,M,G))
#define gLOGW(G,M) (logger::message(__FILE__,__LINE__,logger::Logger::Severity::W,M,G))
#define gLOGI(G,M) (logger::message(__FILE__,__LINE__,logger::Logger::Severity::I,M,G))
#define gLOGD(G,M) (logger::message(__FILE__,__LINE__,logger::Logger::Severity::D,M,G))

#define UNIMPLEMENTED(M) gLOGE("code", std::string("UNIMPLEMENTED CODE: ") + M)
#define UNTESTED(M) gLOGW("code", std::string("UNTESTED CODE: ") + M)

namespace logger {

class LogManager;

// The class Logger provides the logging services used by Avitab
// Normally the macros at the start of this header are used
// to generate logging messages, however an instance of the Logger class
// named LOG is required to be in scope where the macro is used.

// Create a Logger instance in each place where logging is required.
// The name of the Logger object will be used to figure out what level
// of filtering should be applied to messages reported through this logger.
// The default filtering will ignore info and detail messages. Additional
// filters can be set in the logger config file to enable more detailed
// or sparser logging for specific subsystems, based on the names provided
// or the Logger objects when they are instantiated.

class Logger
{
public:
    enum Severity { F, E, S, W, I, D };

    /// @brief Contruct a Logger to record activities and events of interest.
    /// @param group The name for this logger, used in filtering.
    Logger(const char *group);

    /// @brief Record a message reporting the state of play. Macros are preferred in most instances.
    /// @param file The source file for the code generating the message.
    /// @param line The line number in the source file where the message is logged.
    /// @param s The severity of the message.
    /// @param msg The message string to be logged.
    void message(const char *file, const int line, Severity s, const std::string msg) const;

    /// @brief Is logging enabled (to any destination) for the given severity
    /// @param s The severity level to check
    /// @return true if logging at this severity will generate output, false otherwise
    bool isEnabled(Severity s) const;

private:
    /// @brief The LogManager that does all the actual filtering and logging.
    std::shared_ptr<LogManager> const lmgr;

    /// @brief Name given to this logging object
    const char* const name;

    /// @brief Filter identifier provided by the LogManager.
    int fid;
};

/// @brief Configure the logging system
/// @param logDir directory to store the log file (and find the config file)
/// @param defaultFilter setting for the default filter in case none defined
void configure(const std::filesystem::path &logDir, const char *defaultFilter[]);

/// @brief Unclassified logging when no Logger object is in scope.
/// @param file The source file for the code generating the message.
/// @param line The line number in the source file where the message is logged.
/// @param s The severity of the message.
/// @param msg The message string to be logged.
/// This API has higher overhaeds than deriving from the Logger class.
void message(const char *file, const int line, Logger::Severity s, const std::string msg, const char *group = "none");


} // namespace logging
