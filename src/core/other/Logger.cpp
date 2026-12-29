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

#include "Logger.h"
#include <list>
#include <vector>
#include <mutex>
#include <regex>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <chrono>
#include <ctime>
#include <cassert>

namespace lgr {

class LogManager
{
public:
    static LogManager & getInstance()
    {
        static LogManager instance;
        return instance;
    }

    void configure(const char *logName, const std::filesystem::path &logDir, std::vector<const char *> &defaultFilters, unsigned rotate);

    LogManager(const LogManager&) = delete;
    LogManager& operator=(const LogManager&) = delete;

private:
    LogManager();

private:
    // has the log been configured, messages are cached until this happens
    bool isConfigured;

    // number of bytes to be removed from the __FILE__ macros before logging
    int srcFilePrefixLength;

    // time that logging started
    std::chrono::steady_clock::time_point startTime;
    std::string logSuffix;

    // the log file
    std::unique_ptr<std::ofstream> logFile;

    // bit masks used to enable logging destinations
    enum Dest { FILE = 0b100, STDERR = 0b10, STDOUT = 0b1 };

    // filter definitions and collection
    struct Filter
    {
        int const id;               // is also the index in the filters vector
        std::string const pattern;  // the pattern string from the configuration
        std::vector<int> dests;     // each entry refers to a severity category
        Filter(int id, const std::string pattern, bool console);
        void Configure(int severity, std::string config);
    };
    std::vector<Filter> filters;

    // message backlog list (for pre-configuration records)
    struct Backlog
    {
        std::chrono::steady_clock::time_point logTime;
        const char* name;
        const char* file;
        const int line;
        Severity severity;
        const std::string message;
        Backlog(const char* name, const char* file, const int line, Severity s, const std::string &msg);
    };
    std::list<Backlog> pending;
    std::mutex logMutex;
};

LogManager::LogManager()
:   isConfigured(false),
    srcFilePrefixLength(0)
{
    // work out how much of the __FILE__ macro should be removed
    // from the log to leave only the relevant relative path
    std::string filePP(__FILE__);
    std::replace(filePP.begin(), filePP.end(), '\\', '/');
    std::string fileRel("src/core/other/Logger.cpp");
    auto p = filePP.find(fileRel);
    if (p != std::string::npos) {
        srcFilePrefixLength = (int)p;
    }

    // get the start time 
    startTime = std::chrono::steady_clock::now();
    auto t = time(nullptr);
    auto tm = localtime(&t);
    if (tm) {
        char sfx[16];
        auto n = strftime(sfx, 16, "_%y%m%d%H%M%S", tm);
        if (n) {
            logSuffix = sfx;
        }
    }

    // TODO - put an entry in the backlog recording the logging start time

}

void LogManager::configure(const char *logName, const std::filesystem::path &logDir, std::vector<const char *> &defaultFilters, unsigned rotate)
{
    assert(!isConfigured);
    if (isConfigured) return;

    std::filesystem::path logp = logDir / logName;

    // Deal with log rotation first, erase older logs above the maximum to be kept
    if (rotate > 0) {
        std::vector<std::filesystem::path> oldLogs;
        auto blen = logp.string().size();
        std::regex sfxre("^_\\d{12}\\.log$");
        for (auto const& dir_entry : std::filesystem::directory_iterator{logDir}) {
            auto dps = dir_entry.path().string();
            if (dps.find(logp.string()) == 0) {
                // initial path matches, does the suffix look like one of our log files?
                auto sfx = dps.substr(blen);
                if (std::regex_match(sfx, sfxre)) {
                    oldLogs.push_back(dps);
                }
            }
        }
        std::sort(oldLogs.begin(), oldLogs.end());
        while (oldLogs.size() > rotate) {
            std::filesystem::path lf(oldLogs[0]);
            try {
                std::filesystem::remove(lf);
            } catch (...) { }
            oldLogs.erase(oldLogs.begin());
        }

        // the log file name is date/time suffixed when log rotation is used
        logp += logSuffix;
    }

    // Open the log file
    logp += ".log";
    std::unique_ptr<std::ofstream> lf(new std::ofstream(logp));
    if (lf->good()) {
        std::swap(logFile, lf);
    }

#if 0
    // Configure the filters using the json object provided
    // Iterate through the json object and extract the filter configurations into a map, keyed by the pattern
    // Do most of this in a try/catch block in case of incorrectly structured json data
    std::map<std::string, std::vector<std::string>> jsfilters;
    try {
        const nlohmann::json& fa(prefs.at("/filters"_json_pointer)); // fa is the array of configurators
        for (auto& fci : fa.items()) {
            try {
                auto fc = fci.value(); // fc is a filter configuration
                nlohmann::json pattern(fc.at("/pattern"_json_pointer));   // pattern is a required key
                std::vector<std::string> dests;
                for (auto s : { "/FATAL", "/ERROR", "/STATUS", "/WARN", "/INFO", "/DETAIL" }) {
                    nlohmann::json::json_pointer k(s);
                    dests.push_back(fc.contains(k) ? fc.at(k) : "");    // severity keys are optional
                }
                jsfilters[pattern] = dests;
            }
            catch (...) {}
        }
    }
    catch (...) {}

    // the json data has been extracted into a map
    // separate out the default pattern "*" first
    Filter fDef((int)filters.size(), "*", hasStdio);
    auto dfi = jsfilters.find("*");
    if (dfi != jsfilters.end()) {
        for (int s = 0; s <= Severity::DETAIL; ++s) {
            fDef.Configure(s, (*dfi).second[s]);
        }
        jsfilters.erase(dfi);
    }
    filters.push_back(fDef);

    // now create a new Filter for each additional configuration supplied
    for (auto fi : jsfilters) {
        Filter f((int)filters.size(), fi.first, hasStdio);
        f.dests = fDef.dests; // filter severity destinations start as copy of default
        for (int s = 0; s <= Severity::DETAIL; ++s) {
            f.Configure(s, fi.second[s]);
        }
        filters.push_back(f);
    }

    // mark configuration as complete so that future logging gets handled immediately
    isConfigured = true;

    // now process any messages that were reported before
    // configuration had been completed
    for (auto& cm : cache) {
        (void)Log(UnknownFilterId, cm.name, cm.file, cm.line, cm.severity, cm.message);
    }
    cache.clear();
#endif
}

void configure(const char *logName, const std::filesystem::path &logDir, std::vector<const char *> &defaultFilters, unsigned rotate)
{
    LogManager::getInstance().configure(logName, logDir, defaultFilters, rotate);
}

void logMsg(const char *group, const char *file, const int line, Severity s, const char *fmt, ...)
{
    assert(0);
}

void logMsg(const char *group, const char *file, const int line, Severity s, const std::string &msg)
{
    assert(0);
}





Logger::Logger(const char *g)
:   lmgr(LogManager::getInstance()),
    group(g),
    fmask(UNCONFIGURED)
{
}

void Logger::logMsg(const char *file, const int line, Severity s, const char* fmt, ...) const
{
    assert(0);
}

void Logger::logMsg(const char *file, const int line, Severity s, const std::string &msg) const
{
    assert(0);
}


}





#if 0

// original navitab code

class LogManager
{
public:
    /// @brief Get a shared pointer to the log manager, created on first use.
    /// @return A shared pointer to the log manager
    static std::shared_ptr<LogManager> GetLogManager();

    /// @brief Configure the log manager.
    /// @param useStdio True if a console is available for log message output.
    /// @param logFile The filesystem path for the log file.
    /// @param prefs The json object for logging from the preferences file.
    void Configure(bool useStdio, std::filesystem::path logFile, bool append, const nlohmann::json& prefs);

    /// @brief Log some text reporting the state of play.
    /// @param filterId Identifies the filter to be applied, may be modified for next use.
    /// @param name Name of the logger
    /// @param file The source file for the code generating the message.
    /// @param line The line number in the source file where the message is logged.
    /// @param s The severity of the message.
    /// @param msg The message string to be logged.
    /// @return Filter identifier to be used in subsequent Log() method calls.
    int Log(int filterId, const char *name, const char *file, const int line, Severity s, const std::string msg);

    enum { UnknownFilterId = -1 };
    ~LogManager();

private:
    LogManager();

private:
    // has the log been configured, messages are cached until this happens
    bool isConfigured;

    // are the normal stdio streams available for use?
    bool hasStdio;

    // the log file
    std::unique_ptr<std::ofstream> logFile;

    // number of bytes to be removed from the __FILE__ macros before logging
    int srcFilePrefixLength;

    // bit masks used to enable logging destinations
    enum Dest { FILE = 0b100, STDERR = 0b10, STDOUT = 0b1 };

    // filter definitions and collection
    struct Filter
    {
        int const id;               // is also the index in the filters vector
        std::string const pattern;  // the pattern string from the configuration
        std::vector<int> dests;     // each entry refers to a severity category
        Filter(int id, const std::string pattern, bool console);
        void Configure(int severity, std::string config);
    };
    std::vector<Filter> filters;

    // message cache definition and list
    struct Cache
    {
        const char* name;
        const char* file;
        const int line;
        Severity severity;
        const std::string message;
        Cache(const char* name, const char* file, const int line, Severity s, const std::string msg);
    };
    std::list<Cache> cache;
};


LogManager::LogManager()
:   isConfigured(false),
    srcFilePrefixLength(0),
    hasStdio(false)
{
    // work out how much of the __FILE__ macro should be removed
    // from the log to leave only the relevant relative path
    std::string filePP(__FILE__);
    std::replace(filePP.begin(), filePP.end(), '\\', '/');
    std::string fileRel("src/core/logmanager.cpp");
    auto p = filePP.find(fileRel);
    if (p != std::string::npos) {
        srcFilePrefixLength = (int)p;
    }
}

LogManager::~LogManager()
{
    auto now = navitab::LocalTime("%Y-%m-%d %H:%M:%S");
    std::string msg(fmt::format("Avitab logging ended at {}", now));
    if (logFile) {
        (*logFile) << msg << std::endl;
    } else {
        std::cout << msg << std::endl;
    }
}

void LogManager::configure(bool useStdio, std::filesystem::path path, bool append, const nlohmann::json& prefs)
{
}

int LogManager::log(int filterId, const char* name, const char* file, const int line, Severity s, const std::string msg)
{
    // If the log manager is not yet configured then this message is
    // added to the cache and will be processed later.
    if (!isConfigured) {
        Cache cm(name, file, line, s, msg);
        cache.push_back(cm);
        return UnknownFilterId;
    }

    // If the filter ID is < 0 then we need to find the filter whose
    // pattern is the longest one that matches the logger's name
    if (filterId < 0) {
        std::pair<int, int> candidate({ 0,0 });
        for (auto& f : filters) {
            if (std::string(name).find(f.pattern) == 0) {
                // this filter's pattern matches. use it if it is longer than the current option
                if (f.pattern.size() > candidate.second) {
                    candidate = { f.id, (int)f.pattern.size() };
                }
            }
        }
        filterId = candidate.first;
    }

    // Now format the arguments into a line for the log, and then send it to the configured destinations
    auto& f = filters[filterId];
    int dests = f.dests[s];
    if (!dests) return filterId;    // short-circuit if this message is being discarded

    auto now = navitab::LocalTime("%H:%M:%S");
    const char* sch = "FESWID";
    const char* src = file + srcFilePrefixLength;
    auto logline = fmt::format("{}|{}|{:<12}|{:<32}|{:>3}|{}", now, sch[s], name, src, line, msg);
    if (dests & Dest::STDERR) std::cerr << logline << std::endl;
    if (dests & Dest::STDOUT) std::cout << logline << std::endl;
    if (logFile && (dests & Dest::FILE)) (*logFile) << logline << std::endl;
    if (s == Severity::FATAL) throw navitab::LogFatal(msg);
    return filterId;
}

LogManager::Filter::filter(int i, const std::string p, bool console)
:   id(i), pattern(p)
{
    // the logger severity codes are used to index the lists of log destinations
    dests.resize(1 + Severity::DETAIL);
    // by default fatal, errors and warnings get sent to stderr,
    // status goes to stdout, info and detail are discarded
    dests[Severity::FATAL] = Dest::FILE | Dest::STDERR;
    dests[Severity::ERROR] = Dest::FILE | Dest::STDERR;
    if (console) {
        dests[Severity::STATUS] = Dest::FILE | Dest::STDOUT;
        dests[Severity::WARNING] = Dest::FILE | Dest::STDERR;
    }
    else {
        dests[Severity::STATUS] = Dest::FILE;
        dests[Severity::WARNING] = Dest::FILE;
    }
    dests[Severity::INFO] = 0;
    dests[Severity::DETAIL] = 0;
}

void LogManager::Filter::configure(int severity, std::string config)
{
    if (config.empty()) return; // empty strings have no effect, default remains
    dests[severity] = 0;
    if (config.find('N') != std::string::npos) return;
    if (config.find('F') != std::string::npos) dests[severity] |= Dest::FILE;
    if (config.find('1') != std::string::npos) dests[severity] |= Dest::STDOUT;
    if (config.find('2') != std::string::npos) dests[severity] |= Dest::STDERR;
}

LogManager::Cache::cache(const char* n, const char* f, const int l, Severity s, const std::string m)
:   name(n),
    file(f),
    line(l),
    severity(s),
    message(m)
{
}



#endif

#if 0

// original avitab code

static const char *srcname(const char *path) {
    const char *pc = path + strlen(path) - 1;
    while ((pc >= path) && (*pc != '/') && (*pc != '\\')) {
        --pc;
    }
    return pc + 1;
}

namespace {

std::mutex logMutex;

std::ofstream logFile;
bool toStdOut = false;

void log(const std::string format, va_list args) {
    std::lock_guard<std::mutex> lock(logMutex);

    if (logFile) {
        char buf[8192];
        vsnprintf(buf, sizeof(buf), format.c_str(), args);

        std::stringstream logStr;
        logStr << platform::getLocalTime("%H:%M:%S") << " " << buf;
        logFile << logStr.str() << std::endl;
        if (toStdOut) {
            std::cout << logStr.str() << std::endl;
        }
        std::flush(logFile);
    }
}

}

void logger::init(const std::filesystem::path &path) {
    logFile.open(path /"AviTab.log");
    info("AviTab logger initialized, this is " AVITAB_VERSION_STR " [" AVITAB_COMMIT_ID "]");
}

void logger::setStdOut(bool logToStdOut) {
    toStdOut = logToStdOut;
}

void logger::verbose(const std::string format, ...) {
    va_list args;
    va_start(args, format);
    log("v: " + format, args);
    va_end(args);
}

void logger::info(const std::string format, ...) {
    va_list args;
    va_start(args, format);
    log("i: " + format, args);
    va_end(args);
}

void logger::warn(const std::string format, ...) {
    va_list args;
    va_start(args, format);
    log("w: " + format, args);
    va_end(args);
}

void logger::error(const std::string format, ...) {
    va_list args;
    va_start(args, format);
    log("e: " + format, args);
    va_end(args);
}

#define MAX_LOG_SIZE 1024

void logger::log_info(bool enable, const char *file, const char *function, const int line, const char *format, ... ) {
    if (enable) {
        char message[MAX_LOG_SIZE];
        va_list ap;
        va_start(ap, format);
        vsnprintf(message, sizeof(message), format, ap);
        logger::info("%s::%s():%d %s", srcname(file), function, line, message);
        va_end(ap);
    }
}

void logger::log_verbose(bool enable, const char *file, const char *function, const int line, const char *format, ... ) {
    if (enable) {
        char message[MAX_LOG_SIZE];
        va_list ap;
        va_start(ap, format);
        vsnprintf(message, sizeof(message), format, ap);
        logger::verbose("%s::%s():%d %s", srcname(file), function, line,
                        message);
        va_end(ap);
    }
}

void logger::log_warn(const char *file, const char *function, const int line, const char *format, ... ) {
    char message[MAX_LOG_SIZE];
    va_list ap;
    va_start(ap, format);
    vsnprintf(message, sizeof(message), format, ap);
    logger::warn("%s::%s():%d %s", srcname(file), function, line, message);
    va_end(ap);
}

void logger::log_error(const char *file, const char *function, const int line, const char *format, ... ) {
    char message[MAX_LOG_SIZE];
    va_list ap;
    va_start(ap, format);
    vsnprintf(message, sizeof(message), format, ap);
    logger::error("%s::%s():%d %s", srcname(file), function, line, message);
    va_end(ap);
}

#endif
