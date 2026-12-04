#pragma once
#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <cstddef>

namespace geobot {
class MacroSearchIndex {
    std::unordered_map<std::string, std::vector<size_t>> postings;
    size_t count = 0;
public:
    void add(std::string_view name) {
        const auto id = count++;
        for (size_t i = 0; i + 3 <= name.size(); ++i) {
            auto& ids = postings[std::string(name.substr(i, 3))];
            if (ids.empty() || ids.back() != id) ids.push_back(id);
        }
    }
    template<class Match>
    std::vector<size_t> find(std::string_view query, Match matches) const {
        std::vector<size_t> result;
        if (query.size() < 3) {
            for (size_t i = 0; i < count; ++i)
                if (matches(i)) result.push_back(i);
            return result;
        }
        const std::vector<size_t>* smallest = nullptr;
        for (size_t i = 0; i + 3 <= query.size(); ++i) {
            auto it = postings.find(std::string(query.substr(i, 3)));
            if (it == postings.end()) return result;
            if (!smallest || it->second.size() < smallest->size()) smallest = &it->second;
        }
        for (auto id : *smallest) if (matches(id)) result.push_back(id);
        return result;
    }
};
}
