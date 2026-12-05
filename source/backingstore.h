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

    // In-memory copy of the file's pages, so page in / page out does not have to
    // read the whole file every time. Only used after this object has written to
    // the file (initialize, savePage, removePage, removeProcess). Until then, every
    // read goes to the file like before.
    PageData cache;
    bool cacheValid = false;

    bool ensureCache();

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