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
#include <fmt/core.h>
#include <nlohmann/json.hpp>
#include <list>
#include <vector>
#include <mutex>
#include <regex>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <chrono>
#include <ctime>
#include <cstdarg>
#include <cassert>

namespace lgr {

class LogManager
{
    using time_point = std::chrono::steady_clock::time_point;
public:
    static LogManager & getInstance()
    {
        static LogManager instance;
        return instance;
    }

    void configure(const char *logName, const std::filesystem::path &logDir, std::vector<const char *> &defaultFilters, unsigned rotate);

    int record(int &fid, const char* group, time_point t, const char* file, const int line, Severity s, const std::string &msg, bool noQueue = false);

    ~LogManager();
    LogManager(const LogManager&) = delete;
    LogManager& operator=(const LogManager&) = delete;

private:
    LogManager();

    int strToDests(const char *) const;
    void writeMessage(int dests, const char *file, int line, long ts, char s, const char *group, const char *msg);
    void fileTopTail(bool top);

private:
    // has the log been configured, all messages are queued until this happens
    bool isConfigured;
    std::mutex logMutex;

    // number of bytes to be removed from the __FILE__ macros before logging
    int srcFilePrefixLength;

    // time that logging started
    time_point startTime;
    std::string logSuffix;

    // the log file
    std::unique_ptr<std::ofstream> logFile;

    // bit masks used to enable logging destinations
    enum Dest { FILE = 0b100, STDERR = 0b10, STDOUT = 0b1 };

    // filter definitions and collection
    struct Filter
    {
        int const id;               // is also the index in the filters vector
        int const severityMask;     // summary of which categories are being recorded
        std::string const regex;    // the regex pattern from the configuration
        std::vector<int> dests;     // each entry refers to a severity category
        Filter(int i, int m, const std::string p) : id(i), severityMask(m), regex(p) { }
    };
    std::vector<Filter> filters;

    // message backlog list (for pre-configuration records)
    struct Backlog
    {
        time_point logTime;
        const char* group;
        const char* file;
        const int line;
        Severity severity;
        const std::string message;
        Backlog(const char* g, const char* f, const int l, Severity s, const std::string &m);
    };
    std::list<std::shared_ptr<Backlog>> pending;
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
}

LogManager::~LogManager()
{
    fileTopTail(false);
}

int LogManager::strToDests(const char *fstr) const
{
    if (strlen(fstr) == 0) return 0;
    if (strchr(fstr, 'N')) return 0;
    int dests = 0;
    if (strchr(fstr, 'F')) dests |= Dest::FILE;
    if (strchr(fstr, '1')) dests |= Dest::STDOUT;
    if (strchr(fstr, '2')) dests |= Dest::STDERR;
    return dests;
}

void LogManager::configure(const char *appName, const std::filesystem::path &logDir, std::vector<const char *> &defaultFilter, unsigned rotate)
{
    assert(!isConfigured);
    if (isConfigured) return;

    // Create the default vector of destinations for each severity.
    std::vector<int> defaultDests;
    // FATAL messages are always sent to stderr and the file
    defaultDests.push_back(Dest::STDERR | Dest::FILE);
    // populate from ERROR in turn from the provided defaults
    for (auto& f: defaultFilter) {
        defaultDests.push_back(strToDests(f));
    }
    // remaining severities are configured to be ignored
    while (defaultDests.size() <= lgrDETAIL) {
        defaultDests.push_back(0);
    }

    // Build the filters table first so we know whether a log file is actually used.
    std::filesystem::path cfgp = logDir / (std::string(appName) + "_log_filters.json");
    std::ifstream cfs(cfgp);
    auto filtersCfg = nlohmann::json::array();
    try {
        cfs >> filtersCfg;
    } catch (...) {

    }

    // Extract the well-formed filters from the json
    std::vector<std::vector<std::string>> jsonFilters;
    if (filtersCfg.is_array()) {
        for (auto& fci : filtersCfg.items()) {
            try {
                std::vector<std::string> filter;
                auto fc = fci.value(); // fc is a filter configuration
                nlohmann::json re(fc.at("/regex"_json_pointer));   // regex is a required key
                filter.push_back(re);
                filter.push_back(""); // no override for FATAL messages
                for (auto s : { "/error", "/warning", "/status", "/info", "/detail" }) {
                    nlohmann::json::json_pointer k(s);
                    filter.push_back(fc.contains(k) ? fc.at(k) : "");    // severity keys are optional
                }
                jsonFilters.push_back(filter);
            }
            catch (...) { }
        }
    }

    // Convert each successfully extracted json filter into an Filter object
    for (auto & fi : jsonFilters) {
        try {
            std::regex fre(fi[0]); // this will throw if the pattern is not a good regex
            int active = 0;
            auto dsts = defaultDests; // filter severity destinations start as copy of defaults
            for (int s = 0; s <= Severity::lgrDETAIL; ++s) {
                if (fi[s+1].size()) {
                    // override default
                    dsts[s] = strToDests(fi[s+1].c_str());
                }
                active |= dsts[s] ? (1 << s) : 0;
            }
            Filter f((int)filters.size(), active, fi[0]);
            f.dests = dsts;
            filters.push_back(f);
        } catch(...) { }
    }

    // Append the catch-all filter 
    int active = 0;
    for (int s = 0; s <= Severity::lgrDETAIL; ++s) {
        active |= defaultDests[s] ? (1 << s) : 0;
    }
    Filter catchAll((int)filters.size(), active, ".*");
    catchAll.dests = defaultDests;
    filters.push_back(catchAll);

    // log file won't be created if not used by any filter
    bool anyLoggingToFile = false;
    for (auto &f: filters) {
        for (auto &d: f.dests) {
            if (d & Dest::FILE) {
                anyLoggingToFile = true;
                break;
            }
        }
        if (anyLoggingToFile) break;
    }

    if (anyLoggingToFile) {
        std::filesystem::path logp = logDir / appName;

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
        fileTopTail(true);
    }

    // Self-logging of status and filter info!
    int fid = Logger::INVALID_FILTER;
    (void)record(fid, "logger", startTime, "", 0, Severity::lgrINFO, fmt::format("Logger configured with {} filters", filters.size()), true);
    for (int i = 0; i < filters.size(); ++i) {
        auto &f = filters[i];
        auto m = fmt::format("Filter {}: regex /{}/, ", i, f.regex);
        static const char *sstr[] = { "", "error", "warning", "status", "info", "detail" };
        for (int s = Severity::lgrERROR; s <= Severity::lgrDETAIL; ++s) {
            m += sstr[s]; m += "->";
            m += (f.dests[s] & Dest::FILE) ? "file+" : "";
            m += (f.dests[s] & Dest::STDOUT) ? "stdout+" : "";
            m += (f.dests[s] & Dest::STDERR) ? "stderr+" : "";
            m += (f.dests[s] == 0) ? "dev/null+" : "";
            m.back() = ',';
        }
        m.back() = '.';
        (void)record(fid, "logger", startTime, "", 0, Severity::lgrINFO, m, true);
    }

    // Now process any messages that were recorded before configuration was ready
    while (1) {
        std::shared_ptr<Backlog> m;
        {
            std::lock_guard<std::mutex> lock(logMutex);
            if (pending.empty()) {
                // don't queue any further messages
                isConfigured = true;
                break;
            }
            m = pending.front();
            pending.pop_front();
        }
        int fid = Logger::INVALID_FILTER;
        (void)record(fid, m->group, m->logTime, m->file, m->line, m->severity, m->message, true);
    }
}

int LogManager::record(int &fid, const char* group, time_point tp, const char* file, const int line, Severity s, const std::string &msg, bool noQueue)
{
    std::lock_guard<std::mutex> lock(logMutex);

    // If the log manager is not yet configured then this message is
    // added to the cache and will be processed later.
    if (!isConfigured && !noQueue) {
        auto m = std::make_shared<Backlog>(group, file, line, s, msg);
        pending.push_back(m);
        fid = Logger::INVALID_FILTER;
        return Logger::INVALID_MASK;
    }

    // If the filter ID is < 0 then we need to find the first filter whose regex
    // matches the group name
    if ((fid < 0) || (fid >= filters.size())) {
        fid = filters.size() - 1;
        for (auto& f : filters) {
            try {
                std::regex fre(f.regex);
                if (std::regex_match(group, fre)) {
                    fid = f.id;
                    break;
                }
            } catch (...) { }
        }
    }
    assert((fid >= 0) && (fid < filters.size()));

    // Now format the arguments into a line for the log, and then send it to the configured destinations
    auto& f = filters[fid];
    int dests = f.dests[s];
    if (dests) {
        auto d = std::chrono::duration_cast<std::chrono::milliseconds>(tp - startTime);
        const char* sch = "FEWSID";
        if (strlen(file) >= srcFilePrefixLength) {
            file += srcFilePrefixLength;
        }
        writeMessage(dests, file, line, d.count(), sch[s], group, msg.c_str());
        if (s == Severity::lgrFATAL) throw std::runtime_error(msg);
    }
    return f.severityMask;
}

void LogManager::writeMessage(int dests, const char *file, int line, long ts, char s, const char *group, const char *msg)
{
    auto fileLine = fmt::format("{}:{}", file, line).c_str();
    auto w = strlen(fileLine);
    if (w > 48) fileLine += (w - 48);
    auto logline = fmt::format("{:<48}|{:>7}|{}|{:<8}|{}", fileLine, ts, s, group, msg);
    if (dests & Dest::STDERR) std::cerr << logline << std::endl;
    if (dests & Dest::STDOUT) std::cout << logline << std::endl;
    if (logFile && (dests & Dest::FILE)) (*logFile) << logline << std::endl;
}

void LogManager::fileTopTail(bool top)
{
    if (logFile) {
        time_t now = time(nullptr);
        tm* local = localtime(&now);
        char tf[24];
        strftime(tf, sizeof(tf), "%Y-%m-%d %H:%M:%S", local);
        char msg[40];
        snprintf(msg, sizeof(msg), "Log %s at %s", top ? "opened" : "closed", tf);
        writeMessage(Dest::FILE, "", 0, 0, 'S', "", msg);
    }
}

LogManager::Backlog::Backlog(const char* g, const char* f, const int l, Severity s, const std::string &m)
:   logTime(std::chrono::steady_clock::now()),
    group(g), file(f), line(l), severity(s), message(m)
{
}

Logger::Logger(const char *g)
:   lmgr(LogManager::getInstance()),
    group(g),
    fid(INVALID_FILTER),
    fmask(INVALID_MASK)
{
}

void Logger::logMsg(const char *file, const int line, Severity s, const char* fmt, ...) const
{
    char message[Logger::MAX_LOG_MSG_LEN];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof(message), fmt, ap);
    va_end(ap);
    fmask = lmgr.record(fid, group, std::chrono::steady_clock::now(), file, line, s, message);
}

void Logger::logMsg(const char *file, const int line, Severity s, const std::string &msg) const
{
    fmask = lmgr.record(fid, group, std::chrono::steady_clock::now(), file, line, s, msg);
}

void configure(const char *logName, const std::filesystem::path &logDir, std::vector<const char *> &defaultFilters, unsigned rotate)
{
    LogManager::getInstance().configure(logName, logDir, defaultFilters, rotate);
}

void logMsg(const char *group, const char *file, const int line, Severity s, const char *fmt, ...)
{
    char message[Logger::MAX_LOG_MSG_LEN];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof(message), fmt, ap);
    va_end(ap);
    int fid = Logger::INVALID_FILTER;
    (void)LogManager::getInstance().record(fid, group, std::chrono::steady_clock::now(), file, line, s, message);
}

void logMsg(const char *group, const char *file, const int line, Severity s, const std::string &msg)
{
    int fid = Logger::INVALID_FILTER;
    (void)LogManager::getInstance().record(fid, group, std::chrono::steady_clock::now(), file, line, s, msg);
}

}
