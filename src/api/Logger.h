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

#if defined(LOGF) || defined(LOGE) || defined(LOGW) || defined(LOGS) || defined(LOGI) || defined(LOGD)
#error "Oh no! Some of Avitab's logging macros are already defined in the macro namespace!"
#endif
#define LOGF(...) {if(isRecording(lgr::Severity::lgrFATAL))  logMsg(__FILE__,__LINE__,lgr::Severity::lgrFATAL,  __VA_ARGS__);}
#define LOGE(...) {if(isRecording(lgr::Severity::lgrERROR))  logMsg(__FILE__,__LINE__,lgr::Severity::lgrERROR,  __VA_ARGS__);}
#define LOGW(...) {if(isRecording(lgr::Severity::lgrWARNING))logMsg(__FILE__,__LINE__,lgr::Severity::lgrWARNING,__VA_ARGS__);}
#define LOGS(...) {if(isRecording(lgr::Severity::lgrSTATUS)) logMsg(__FILE__,__LINE__,lgr::Severity::lgrSTATUS, __VA_ARGS__);}
#define LOGI(...) {if(isRecording(lgr::Severity::lgrINFO))   logMsg(__FILE__,__LINE__,lgr::Severity::lgrINFO,   __VA_ARGS__);}
#define LOGD(...) {if(isRecording(lgr::Severity::lgrDETAIL)) logMsg(__FILE__,__LINE__,lgr::Severity::lgrDETAIL, __VA_ARGS__);}

// These are 'static' variants which don't require derivation from a Logger object.
// They can be used anywhere, but the message arguments will always be elaborated,
// even if the filtering subsequently discards the message. They require the
// symbol/macro 'LGRGRP' to have been defined before use, typically once per source
// file. LGRGRP must resolve to a C string, and indicates the name of the logging group.

#if defined(LOGFs) || defined(LOGEs) || defined(LOGWs) || defined(LOGSs) || defined(LOGIs) || defined(LOGDs)
#error "Oh no! Some of Avitab's logging macros are already defined in the macro namespace!"
#endif
#define LOGFs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::lgrFATAL,__VA_ARGS__))
#define LOGEs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::lgrERROR,__VA_ARGS__))
#define LOGWs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::lgrWARNING,__VA_ARGS__))
#define LOGSs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::lgrSTATUS,__VA_ARGS__))
#define LOGIs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::lgrINFO,__VA_ARGS__))
#define LOGDs(...) (lgr::logMsg(LGRGRP,__FILE__,__LINE__,lgr::Severity::lgrDETAIL,__VA_ARGS__))

// These are shortcut macros intended for use during development.
// These probably shouldn't be present in released code!

#if defined(UNIMPLEMENTED)|| defined(UNTESTED)
#error "Oh no! Some of Avitab's logging macros are already defined in the macro namespace!"
#endif
#define UNIMPLEMENTED(...) (lgr::logMsg("code",__FILE__,__LINE__,lgr::Severity::lgrERROR,"UNIMPLEMENTED: " __VA_ARGS__))
#define UNTESTED(...) (lgr::logMsg("code",__FILE__,__LINE__,lgr::Severity::lgrWARNING,"UNTESTED: " __VA_ARGS__))



namespace lgr {

// LogManager is a singleton class that does the actual work. Details are
// not required here, just named for reference.
class LogManager;

/// @brief Used to categorise messages in reverse order of severity, and
// ascending order of volume generated. Default filtering is normally set to
// ignore high-volume (INFO and DETAIL) messages.
// FATAL messages report an unrecoverable situation and will also throw an exception
// ERROR messages report a recovered abnormal situation which may have knock-on effects
// WARNING messages report a localised abnormal situation
// STATUS messages report relatively infrequent high-level activity
// INFO messages report summarised activity at a class or function level
// DETAIL messages report in-depth conditions of an algorithm
enum Severity { lgrFATAL, lgrERROR, lgrWARNING, lgrSTATUS, lgrINFO, lgrDETAIL };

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
    Logger(const char *group = "undef");

    /// @brief Change the group for this logger object (if not set in constructor).
    /// @param group The group name for this logger, used in filtering.
    void setLogGroup(const char *group);

    /// @brief Record a message reporting internal state. Wrapper macros are preferred in most instances.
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

public:
    static constexpr const size_t MAX_LOG_MSG_LEN = 400;
    static constexpr const int INVALID_FILTER = -1;
    static constexpr const int INVALID_MASK = -1;

private:
    /// @brief The LogManager that does all the actual filtering and logging.
    LogManager & lmgr;

    /// @brief Group name for this logging object
    const char * group;

    /// @brief Filter ID provided by the LogManager.
    mutable int fid; // mutable to allow logMsg to be const.

    /// @brief Filter mask provided by the LogManager.
    mutable int fmask; // mutable to allow logMsg to be const.
};

inline void Logger::setLogGroup(const char *g)
{
    group = g;
    fid = INVALID_FILTER;
    fmask = INVALID_MASK;
}

inline bool Logger::isRecording(Severity s) const
{
    if (fmask == INVALID_MASK) return true;
    return ((fmask & (1 << static_cast<int>(s))) != 0);
}


/// @brief Unclassified logging when no Logger object is in scope.
/// @param group The group name for this message, used in filtering.
/// @param file The source file for the code generating the message.
/// @param line The line number in the source file where the message is logged.
/// @param s The severity of the message.
/// @param fmt printf style format string and args
/// @param msg The message string to be logged.
/// This API has higher overheads than deriving from the Logger class.
void logMsg(const char *group, const char *file, const int line, Severity s, const char *fmt, ...);
void logMsg(const char *group, const char *file, const int line, Severity s, const std::string &msg);

/// @brief Configure the logging system
/// @param appName name of the app: used for the log and filter settings file
/// @param logDir directory path: where to store the log file and find the filter settings file
/// @param rotate number of previous log files to keep
/// @param defaultFilter default output destinations for the severities ERROR -> DETAIL (FATAL not included)
void configure(const char *appName, const std::filesystem::path &logDir, std::vector<const char *> &defaultFilter, unsigned rotate = 0);

} // namespace lgr
