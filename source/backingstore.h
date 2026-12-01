
#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <utility>
#include <mutex>

class BackingStore {
private:
    using PageKey = std::pair<int, unsigned int>;

    using PageData =
        std::map<PageKey, std::vector<uint8_t>>;

    std::string filename;

    mutable std::mutex storeMutex;

    bool loadAll(PageData& pages) const;

    bool saveAll(const PageData& pages) const;

public:
    explicit BackingStore(
        const std::string& path =
            "csopesy-backing-store.txt"
    );

    bool initialize();

    bool savePage(
        int processId,
        unsigned int pageNumber,
        const std::vector<uint8_t>& data
    );

    bool loadPage(
        int processId,
        unsigned int pageNumber,
        std::vector<uint8_t>& data
    ) const;

    bool hasPage(
        int processId,
        unsigned int pageNumber
    ) const;

    bool removePage(
        int processId,
        unsigned int pageNumber
    );

    bool removeProcess(int processId);

    unsigned int getStoredPageCount() const;
};
