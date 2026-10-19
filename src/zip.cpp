#include "kirin/zip.hpp"
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace kirin::zip {
namespace {
using u16 = std::uint16_t;
using u32 = std::uint32_t;
constexpr std::uint64_t MAX_ZIP32 = std::numeric_limits<u32>::max();
constexpr std::uint64_t MAX_ENTRY_BYTES = 256ULL * 1024ULL * 1024ULL;

void put16(std::ostream& out, u16 value) {
    out.put(static_cast<char>(value & 0xff));
    out.put(static_cast<char>((value >> 8) & 0xff));
}
void put32(std::ostream& out, u32 value) {
    put16(out, static_cast<u16>(value & 0xffff));
    put16(out, static_cast<u16>(value >> 16));
}
u32 crc32(const std::vector<unsigned char>& bytes) {
    u32 crc = 0xffffffffU;
    for (unsigned char byte : bytes) {
        crc ^= static_cast<u32>(byte);
        for (int i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1U)));
    }
    return ~crc;
}
bool valid_path(const std::string& path) {
    if (path.empty() || path.front() == '/' || path.back() == '/' ||
        path.find('\\') != std::string::npos ||
        path.find(':') != std::string::npos ||
        path.find('\0') != std::string::npos ||
        path.size() > std::numeric_limits<u16>::max()) return false;
    std::size_t start = 0;
    while (start < path.size()) {
        auto end = path.find('/', start);
        if (end == std::string::npos) end = path.size();
        const auto part = path.substr(start, end - start);
        if (part.empty() || part == "." || part == "..") return false;
        start = end + 1;
    }
    return true;
}
struct Record {
    std::string name;
    u32 crc = 0;
    u32 size = 0;
    u32 offset = 0;
};
bool position32(std::ostream& stream, u32& position) {
    const auto p = stream.tellp();
    if (p < 0 || static_cast<std::uint64_t>(p) > MAX_ZIP32) return false;
    position = static_cast<u32>(p);
    return true;
}
}

bool write_archive(const std::vector<Entry>& entries,
                   const std::filesystem::path& destination,
                   std::string& error) {
    error.clear();
    if (entries.size() > std::numeric_limits<u16>::max()) {
        error = "ZIP32 only supports up to 65535 entries";
        return false;
    }
    std::set<std::string> unique;
    for (const auto& e : entries) {
        if (!valid_path(e.archive_path) || !unique.insert(e.archive_path).second) {
            error = "Invalid or duplicate ZIP path: " + e.archive_path;
            return false;
        }
        if (std::filesystem::is_symlink(std::filesystem::symlink_status(e.source)) ||
            !std::filesystem::is_regular_file(e.source)) {
            error = "Entry is not a regular, non-symlink file: " + e.source.string();
            return false;
        }
    }

    const auto temp = std::filesystem::path(destination.string() + ".tmp");
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) { error = "Cannot open temporary ZIP for writing"; return false; }
    auto fail = [&](const std::string& msg) {
        error = msg;
        out.close();
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return false;
    };

    std::vector<Record> records;
    for (const auto& e : entries) {
        std::ifstream in(e.source, std::ios::binary | std::ios::ate);
        if (!in) return fail("Cannot open input file: " + e.source.string());
        const auto count = in.tellg();
        if (count < 0 || static_cast<std::uint64_t>(count) > MAX_ENTRY_BYTES)
            return fail("File exceeds 256 MiB single-entry safety cap: " + e.source.string());
        const auto size = static_cast<std::size_t>(count);
        std::vector<unsigned char> data(size);
        in.seekg(0, std::ios::beg);
        if (size && !in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size)))
            return fail("Cannot read input file: " + e.source.string());

        Record r;
        r.name = e.archive_path;
        r.size = static_cast<u32>(size);
        r.crc = crc32(data);
        if (!position32(out, r.offset)) return fail("ZIP32 offset overflow");

        put32(out, 0x04034b50U);
        put16(out, 20); put16(out, 0x0800); put16(out, 0);
        put16(out, 0); put16(out, 33); // 1980-01-01 00:00
        put32(out, r.crc); put32(out, r.size); put32(out, r.size);
        put16(out, static_cast<u16>(r.name.size())); put16(out, 0);
        out.write(r.name.data(), static_cast<std::streamsize>(r.name.size()));
        if (size) out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(size));
        if (!out) return fail("ZIP write failure");
        records.push_back(std::move(r));
    }

    u32 directory_start = 0;
    if (!position32(out, directory_start)) return fail("ZIP32 offset overflow");
    for (const auto& r : records) {
        put32(out, 0x02014b50U);
        put16(out, 20); put16(out, 20); put16(out, 0x0800);
        put16(out, 0); put16(out, 0); put16(out, 33);
        put32(out, r.crc); put32(out, r.size); put32(out, r.size);
        put16(out, static_cast<u16>(r.name.size()));
        put16(out, 0); put16(out, 0); put16(out, 0);
        put16(out, 0); put32(out, 0); put32(out, r.offset);
        out.write(r.name.data(), static_cast<std::streamsize>(r.name.size()));
        if (!out) return fail("ZIP central directory write failure");
    }
    u32 directory_end = 0;
    if (!position32(out, directory_end)) return fail("ZIP32 offset overflow");
    put32(out, 0x06054b50U);
    put16(out, 0); put16(out, 0);
    put16(out, static_cast<u16>(records.size()));
    put16(out, static_cast<u16>(records.size()));
    put32(out, directory_end - directory_start);
    put32(out, directory_start);
    put16(out, 0);
    out.flush();
    if (!out) return fail("ZIP footer write failure");
    out.close();
    if (!out) return fail("Cannot finish ZIP file");

    std::error_code ec;
    std::filesystem::rename(temp, destination, ec);
    if (ec) {
        // Windows rename cannot replace an existing destination.
        std::filesystem::remove(destination, ec);
        ec.clear();
        std::filesystem::rename(temp, destination, ec);
        if (ec) {
            std::filesystem::remove(temp);
            error = "Cannot move ZIP into output path";
            return false;
        }
    }
    return true;
}
}
