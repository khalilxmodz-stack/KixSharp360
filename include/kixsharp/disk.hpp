#pragma once

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace kixsharp {

struct DiskGeometry {
    uint16_t cylinders = 80;
    uint8_t heads = 2;
    uint8_t sectors_per_track = 9;
    uint16_t bytes_per_sector = 512;

    uint64_t byte_size() const noexcept {
        return static_cast<uint64_t>(cylinders) * heads *
               sectors_per_track * bytes_per_sector;
    }
};

class DiskImage {
public:
    DiskImage() = default;
    ~DiskImage();
    DiskImage(const DiskImage&) = delete;
    DiskImage& operator=(const DiskImage&) = delete;

    bool mount_raw(const std::string& path, DiskGeometry geometry,
                   bool force_write_protect = false);
    bool mount_raw_auto(const std::string& path, bool force_write_protect = false);
    void unmount() noexcept;
    bool flush();

    bool read_sector(uint16_t cylinder, uint8_t head, uint8_t sector,
                     uint8_t size_code, uint8_t* output, std::size_t capacity);
    bool write_sector(uint16_t cylinder, uint8_t head, uint8_t sector,
                      uint8_t size_code, const uint8_t* input, std::size_t size);

    bool mounted() const noexcept { return file_.is_open(); }
    bool write_protected() const noexcept { return write_protected_; }
    const DiskGeometry& geometry() const noexcept { return geometry_; }
    const std::string& path() const noexcept { return path_; }

private:
    static bool infer_geometry(uint64_t bytes, DiskGeometry& geometry) noexcept;
    bool sector_offset(uint16_t cylinder, uint8_t head, uint8_t sector,
                       uint8_t size_code, uint64_t& offset,
                       std::size_t& sector_bytes) const noexcept;

    std::fstream file_;
    DiskGeometry geometry_{};
    std::string path_;
    bool write_protected_ = true;
};

} // namespace kixsharp
