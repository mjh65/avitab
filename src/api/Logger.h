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
#include <string>
#include <vector>
#include <filesystem>

// The LOGx macros simplify the logging interface by automating the capturing
// of file and line number. These macros can be used inside classes that are
// derived from the Logger class. The severity test in the macro allows the
// compiler to avoid elaborating the formatting arguments if the message will
// not be recorded.

#if defined(LOGF) || defined(LOGE) || defined(LOGS) || defined(LOGW) || defined(LOGI) || defined(LOGD)
#error "Oh no! Some of Avitab's logging macros are already defined in the macro namespace!"
#endif
#define LOGF(...) {if(isRecording(lgr::Severity::FATAL))logMsg(__FILE__,__LINE__,lgr::Severity::FATAL,__VA_ARGS__);}
#define LOGE(...) {if(isRecording(lgr::Severity::ERROR))logMsg(__FILE__,__LINE__,lgr::Severity::ERROR,__VA_ARGS__);}
#define LOGS(...) {if(isRecording(lgr::Severity::STATUS))logMsg(__FILE__,__LINE__,lgr::Severity::STATUS,__VA_ARGS__);}
#define LOGW(...) {if(isRecording(lgr::Severity::WARNING))logMsg(__FILE__,__LINE__,lgr::Severity::WARNING,__VA_ARGS__);}
#define LOGI(...) {if(isRecording(lgr::Severity::INFO))logMsg(__FILE__,__LINE__,lgr::Severity::INFO,__VA_ARGS__);}
#define LOGD(...) {if(isRecording(lgr::Severity::DETAIL))logMsg(__FILE__,__LINE__,lgr::Severity::DETAIL,__VA_ARGS__);}

// These are 'static' variants which don't require derivation from a Logger object.
// They can be used anywhere, but the message arguments will always be elaborated,
// even if the filtering subsequently discards the message. They require the
// symbol/macro 'LGRGRP' to have been defined before use, typically once per source
// file. LGRGRP must resolve to a C string, and indicates the name of the logging group.

#if defined(LOGFs) || defined(LOGEs) || defined(LOGSs) || defined(LOGWs) || defined(LOGIs) || defined(LOGDs)
#error "Oh no! Some of Avitab's logging macros are already defined in the macro namespace!"
#endif
#define LOGFs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::FATAL,__VA_ARGS__))
#define LOGEs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::ERROR,__VA_ARGS__))
#define LOGSs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::STATUS,__VA_ARGS__))
#define LOGWs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::WARNING,__VA_ARGS__))
#define LOGIs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::INFO,__VA_ARGS__))
#define LOGDs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::DETAIL,__VA_ARGS__))

// These are shortcut macros intended for use in development.
// These probably shouldn't be present in released code!

#if defined(UNIMPLEMENTED)|| defined(UNTESTED)
#error "Oh no! Some of Avitab's logging macros are already defined in the macro namespace!"
#endif
#define UNIMPLEMENTED(...) (lgr::logMsg("code",__FILE__,__LINE__,lgr::Severity::ERROR,"UNIMPLEMENTED: " __VA_ARGS__))
#define UNTESTED(...) (lgr::logMsg("code",__FILE__,__LINE__,lgr::Severity::WARNING,"UNTESTED: " __VA_ARGS__))



namespace lgr {

// LogManager is a singleton class that does the actual work. Details are
// not required here, just named for reference.
class LogManager;

/// @brief Used to categorise messages in reverse order of severity, and
// ascending order of volume generated. Filtering is normally applied to
// ignore high-volume messages.
enum Severity { FATAL, ERROR, STATUS, WARNING, INFO, DETAIL };

// The class Logger provides the logging functions used by the LOG* macros
// above. The easiest way to use this class is to derive from it in any
// class that will generate log messages.
// The name of the Logger object will be used to figure out what level
// of filtering should be applied to messages reported through this logger.
// The default filtering will ignore info and detail messages. Additional
// filters can be set in the logger config file to enable more detailed
// or sparser logging for specific subsystems, based on the names provided
// or the Logger objects when they are instantiated.
class Logger
{
public:
    

    /// @brief Contruct a Logger to record activities and events of interest.
    /// @param group The group name for this logger, used in filtering.
    Logger(const char *group = "null");

    /// @brief Change the group for this logger object (usually done at construction).
    /// @param group The group name for this logger, used in filtering.
    void setGroup(const char *group);

    /// @brief Record a message reporting the state of play. Macros are preferred in most instances.
    /// @param file The source file for the code generating the message.
    /// @param line The line number in the source file where the message is logged.
    /// @param s The severity of the message.
    /// @param fmt printf style format string and args
    /// @param msg The message string to be logged.
    void logMsg(const char *file, const int line, Severity s, const char* fmt, ...) const;
    void logMsg(const char *file, const int line, Severity s, const std::string &msg) const;

    /// @brief Is logging enabled (to any destination) for the given severity
    /// @param s The severity level to check
    /// @return true if logging at this severity might generate output, false otherwise
    bool isRecording(Severity s) const;

private:
    /// @brief The LogManager that does all the actual filtering and logging.
    LogManager const & lmgr;

    /// @brief Group name for this logging object
    const char * group;

    /// @brief Filter mask provided by the LogManager.
    mutable int fmask; // mutable to allow logMsg to be const.
};

/// @brief Configure the logging system
/// @param logDir directory to store the log file (and find the config file)
/// @param defaultFilters setting for the default filter in case none defined
void configure(const std::filesystem::path &logDir, std::vector<const char *> &defaultFilters);

/// @brief Unclassified logging when no Logger object is in scope.
/// @param group The group name for this message, used in filtering.
/// @param file The source file for the code generating the message.
/// @param line The line number in the source file where the message is logged.
/// @param s The severity of the message.
/// @param fmt printf style format string and args
/// @param msg The message string to be logged.
/// This API has higher overheads than deriving from the Logger class.
void logMsg(const char *group, const char *file, const int line, Severity s, const char *fmt, ...);
void logMsg(const char *group, const char *file, const int line, Severity s, std::string &msg);

} // namespace lgr
