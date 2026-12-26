#include "kixsharp/disk.hpp"

#include <array>
#include <limits>

namespace kixsharp {

DiskImage::~DiskImage() {
    (void)flush();
    unmount();
}

bool DiskImage::infer_geometry(uint64_t bytes, DiskGeometry& geometry) noexcept {
    struct Candidate { uint64_t bytes; DiskGeometry geometry; };
    static constexpr std::array<Candidate, 9> candidates{{
        {327680,   {40, 2, 8, 512}},
        {368640,   {40, 2, 9, 512}},
        {655360,   {80, 2, 8, 512}},
        {737280,   {80, 2, 9, 512}},
        {1228800,  {80, 2, 15, 512}},
        {1261568,  {77, 2, 8, 1024}},
        {1474560,  {80, 2, 18, 512}},
        {1638400,  {80, 2, 20, 512}},
        {2949120,  {80, 2, 36, 512}}
    }};
    for (const Candidate& candidate : candidates) {
        if (candidate.bytes == bytes) {
            geometry = candidate.geometry;
            return true;
        }
    }
    return false;
}

bool DiskImage::mount_raw_auto(const std::string& path, bool force_write_protect) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    input.seekg(0, std::ios::end);
    const std::streamoff length = input.tellg();
    if (length <= 0) return false;
    DiskGeometry geometry{};
    if (!infer_geometry(static_cast<uint64_t>(length), geometry))
        return false;
    return mount_raw(path, geometry, force_write_protect);
}

bool DiskImage::mount_raw(const std::string& path, DiskGeometry geometry,
                          bool force_write_protect) {
    unmount();
    if (geometry.cylinders == 0 || geometry.heads == 0 ||
        geometry.sectors_per_track == 0 || geometry.bytes_per_sector == 0)
        return false;

    file_.open(path, std::ios::binary | std::ios::in | std::ios::out);
    bool read_only = false;
    if (!file_) {
        file_.clear();
        file_.open(path, std::ios::binary | std::ios::in);
        read_only = true;
    }
    if (!file_) {
        file_.clear();
        return false;
    }

    file_.seekg(0, std::ios::end);
    const std::streamoff length = file_.tellg();
    if (length < 0 || static_cast<uint64_t>(length) != geometry.byte_size()) {
        file_.close();
        return false;
    }

    geometry_ = geometry;
    path_ = path;
    write_protected_ = force_write_protect || read_only;
    file_.clear();
    return true;
}

void DiskImage::unmount() noexcept {
    if (file_.is_open())
        file_.close();
    file_.clear();
    path_.clear();
    write_protected_ = true;
}

bool DiskImage::flush() {
    if (!file_.is_open()) return false;
    file_.flush();
    return file_.good();
}

bool DiskImage::sector_offset(uint16_t cylinder, uint8_t head, uint8_t sector,
                              uint8_t size_code, uint64_t& offset,
                              std::size_t& sector_bytes) const noexcept {
    if (!mounted() || cylinder >= geometry_.cylinders ||
        head >= geometry_.heads || sector == 0 ||
        sector > geometry_.sectors_per_track || size_code > 7)
        return false;
    sector_bytes = static_cast<std::size_t>(128u << size_code);
    if (sector_bytes != geometry_.bytes_per_sector)
        return false;
    const uint64_t lba =
        (static_cast<uint64_t>(cylinder) * geometry_.heads + head) *
        geometry_.sectors_per_track + (sector - 1u);
    offset = lba * geometry_.bytes_per_sector;
    return offset + sector_bytes <= geometry_.byte_size();
}

bool DiskImage::read_sector(uint16_t cylinder, uint8_t head, uint8_t sector,
                            uint8_t size_code, uint8_t* output,
                            std::size_t capacity) {
    uint64_t offset = 0;
    std::size_t sector_bytes = 0;
    if (output == nullptr ||
        !sector_offset(cylinder, head, sector, size_code, offset, sector_bytes) ||
        capacity < sector_bytes)
        return false;
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    file_.read(reinterpret_cast<char*>(output), static_cast<std::streamsize>(sector_bytes));
    return file_.good() && static_cast<std::size_t>(file_.gcount()) == sector_bytes;
}

bool DiskImage::write_sector(uint16_t cylinder, uint8_t head, uint8_t sector,
                             uint8_t size_code, const uint8_t* input,
                             std::size_t size) {
    uint64_t offset = 0;
    std::size_t sector_bytes = 0;
    if (write_protected_ || input == nullptr ||
        !sector_offset(cylinder, head, sector, size_code, offset, sector_bytes) ||
        size < sector_bytes)
        return false;
    file_.clear();
    file_.seekp(static_cast<std::streamoff>(offset), std::ios::beg);
    file_.write(reinterpret_cast<const char*>(input), static_cast<std::streamsize>(sector_bytes));
    if (!file_.good()) return false;
    file_.flush();
    return file_.good();
}

} // namespace kixsharp
