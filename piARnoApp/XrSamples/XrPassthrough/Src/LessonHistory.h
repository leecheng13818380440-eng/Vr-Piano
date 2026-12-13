#pragma once
#include "GhostLesson.h"
#include <cstdio>
#include <ctime>
#include <fstream>
#ifdef _WIN32
#include <filesystem>
#endif

namespace ghost {

// The exercise IDs in history.v1 are stable across releases.
struct Record {
    long long timestamp;
    Exercise exercise;
    int count, first, direct, keys, fingers, unclear, review;
    bool normal=false;
};

class History {
public:
    static constexpr size_t limit = 100;
    const std::deque<Record>& rows() const { return entries; }
    int latest(Exercise exercise) const {
        for(size_t i=0;i<entries.size();++i)
            if(entries[i].exercise==exercise) return int(i);
        return -1;
    }
    bool saved() const { return persisted; }

    void open(const std::string& file) {
        path = file;
        entries.clear();
        persisted = true;
        std::ifstream input(path);
        std::string line;
        while (std::getline(input, line)) {
            std::istringstream in(line);
            Record r{};
            int id;
            std::string extra;
            if (!(in >> r.timestamp >> id >> r.count >> r.first >> r.direct
                     >> r.keys >> r.fingers >> r.unclear >> r.review))
                continue;
            if (in >> extra) {
                if (extra!="normal" || in >> extra) continue;
                r.normal=true;
            }
            if (id < 0 || id > static_cast<int>(Exercise::Star) || r.timestamp <= 0 || r.count < 1 || r.count > 256 ||
                r.direct < 0 || r.direct > r.first || r.first > r.count || r.keys < 0 ||
                r.fingers < 0 || r.unclear < 0 || r.review < 0 || r.review > 5) continue;
            r.exercise = static_cast<Exercise>(id);
            if (entries.size() < limit) entries.push_back(r);
        }
    }

    std::string encode(bool local=false) const {
        std::ostringstream out;
        for (const auto& r : entries)
            out << r.timestamp << ' ' << static_cast<int>(r.exercise) << ' ' << r.count << ' '
                << r.first << ' ' << r.direct << ' ' << r.keys << ' ' << r.fingers << ' '
                << r.unclear << ' ' << r.review << (local && r.normal ? " normal" : "") << '\n';
        return out.str();
    }

    // Called only on the Follow -> Complete transition, never during rendering.
    void finish(const Lesson& lesson, std::time_t now) {
        if (lesson.phase() != Phase::Complete) return;
        const auto& s = lesson.summary();
        entries.push_front({static_cast<long long>(now), lesson.exercise(), int(lesson.noteCount()),
            s.firstCorrect, s.direct, s.wrongKeys, s.wrongFingers, s.unclear, s.reviewFinger(), !lesson.strict()});
        if (entries.size() > limit) entries.pop_back();
        persisted = writeSnapshot();
    }

private:
    std::string path;
    std::deque<Record> entries;
    bool persisted = true;

    bool writeSnapshot() const {
        if (path.empty()) return false;
        const auto tmp = path + ".tmp";
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << encode(true);
        out.close();
        if (!out) return false;
#ifdef _WIN32
        std::error_code error;
        std::filesystem::rename(tmp, path, error);
        return !error;
#else
        return std::rename(tmp.c_str(), path.c_str()) == 0;
#endif
    }
};

} // namespace ghost
