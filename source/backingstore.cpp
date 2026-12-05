#include "backingstore.h"

#include <fstream>
#include <sstream>
#include <iomanip>

BackingStore::BackingStore(const std::string& path)
    : filename(path)
{
}

bool BackingStore::initialize()
{
    std::lock_guard<std::mutex> lock(storeMutex);

    cache.clear();

    if (!saveAll(cache)) {
        cacheValid = false;
        return false;
    }

    cacheValid = true;

    return true;
}

// Load the file into the in-memory copy once (caller must hold storeMutex)
bool BackingStore::ensureCache()
{
    if (cacheValid)
        return true;

    if (!loadAll(cache))
        return false;

    cacheValid = true;

    return true;
}

// Read all stored pages from the backing store
bool BackingStore::loadAll(PageData& pages) const
{
    std::ifstream file(filename);

    if (!file.is_open())
        return false;

    pages.clear();

    std::string line;

    while (std::getline(file, line)) {

        if (line.empty())
            continue;

        std::istringstream stream(line);

        int processId;
        unsigned int pageNumber;
        unsigned int dataSize;

        if (!(stream >> processId
                     >> pageNumber
                     >> dataSize)) {
            return false;
        }

        if (processId < 0 ||
            dataSize == 0 ||
            dataSize > 65536) {
            return false;
        }

        std::vector<uint8_t> data;

        data.reserve(dataSize);

        // Read page contents as hexadecimal bytes
        for (unsigned int i = 0; i < dataSize; i++) {

            unsigned int byte;

            if (!(stream >> std::hex >> byte) ||
                byte > 255) {
                return false;
            }

            data.push_back(
                static_cast<uint8_t>(byte)
            );
        }

        std::string extra;

        if (stream >> extra)
            return false;

        PageKey key = {processId, pageNumber};

        if (!pages.emplace(key, std::move(data)).second)
            return false;
    }

    return !file.bad();
}

// Write all stored pages to the backing store
bool BackingStore::saveAll(const PageData& pages) const
{
    std::ofstream file(filename, std::ios::trunc);

    if (!file.is_open())
        return false;

    for (const auto& entry : pages) {

        int processId = entry.first.first;

        unsigned int pageNumber =
            entry.first.second;

        const std::vector<uint8_t>& data =
            entry.second;

        // Build the whole line first, then write it in one go
        static const char HEX[] = "0123456789abcdef";

        std::string line =
            std::to_string(processId) + " " +
            std::to_string(pageNumber) + " " +
            std::to_string(data.size());

        line.reserve(line.size() + data.size() * 3 + 1);

        // Store actual page contents in hexadecimal
        for (uint8_t byte : data) {
            line += ' ';
            line += HEX[byte >> 4];
            line += HEX[byte & 0x0F];
        }

        line += '\n';

        file << line;

        if (!file)
            return false;
    }

    file.close();

    return !file.fail();
}

// Save an evicted page
bool BackingStore::savePage(
    int processId,
    unsigned int pageNumber,
    const std::vector<uint8_t>& data)
{
    std::lock_guard<std::mutex> lock(storeMutex);

    if (processId < 0 ||
        data.empty() ||
        data.size() > 65536) {
        return false;
    }

    if (!ensureCache())
        return false;

    // Insert or update the page
    cache[{processId, pageNumber}] = data;

    return saveAll(cache);
}

// Retrieve a previously evicted page
bool BackingStore::loadPage(
    int processId,
    unsigned int pageNumber,
    std::vector<uint8_t>& data) const
{
    std::lock_guard<std::mutex> lock(storeMutex);

    if (cacheValid) {
        auto it = cache.find({processId, pageNumber});

        if (it == cache.end())
            return false;

        data = it->second;

        return true;
    }

    PageData pages;

    if (!loadAll(pages))
        return false;

    auto it = pages.find({processId, pageNumber});

    if (it == pages.end())
        return false;

    data = it->second;

    return true;
}

// Check whether a page exists in the backing store
bool BackingStore::hasPage(
    int processId,
    unsigned int pageNumber) const
{
    std::lock_guard<std::mutex> lock(storeMutex);

    PageData pages;

    if (!loadAll(pages))
        return false;

    return pages.find({processId, pageNumber})
           != pages.end();
}

// Remove a specific page
bool BackingStore::removePage(
    int processId,
    unsigned int pageNumber)
{
    std::lock_guard<std::mutex> lock(storeMutex);

    if (!ensureCache())
        return false;

    if (cache.erase({processId, pageNumber}) == 0)
        return false;

    return saveAll(cache);
}

// Remove all stored pages belonging to a process
bool BackingStore::removeProcess(int processId)
{
    std::lock_guard<std::mutex> lock(storeMutex);

    if (!ensureCache())
        return false;

    bool removedAny = false;

    for (auto it = cache.begin();
         it != cache.end();) {

        if (it->first.first == processId) {
            it = cache.erase(it);
            removedAny = true;
        }
        else {
            ++it;
        }
    }

    // Nothing to remove: no need to rewrite the file
    if (!removedAny)
        return true;

    return saveAll(cache);
}

// Count the total number of stored pages
unsigned int BackingStore::getStoredPageCount() const
{
    std::lock_guard<std::mutex> lock(storeMutex);

    PageData pages;

    if (!loadAll(pages))
        return 0;

    return static_cast<unsigned int>(pages.size());
}