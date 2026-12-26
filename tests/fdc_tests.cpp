#ifdef NDEBUG
#undef NDEBUG
#endif

#include "kixsharp/bus.hpp"
#include "kixsharp/disk.hpp"
#include "kixsharp/fdc.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace kixsharp;

static std::string make_test_image() {
    const std::string path = "/tmp/kixsharp360_fdc_test.img";
    std::vector<uint8_t> bytes(737280u, 0);
    for (std::size_t i = 0; i < 512; ++i)
        bytes[i] = static_cast<uint8_t>((i * 7u) & 0xFFu);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    out.close();
    return path;
}

static void test_raw_image_geometry_and_sector_io(const std::string& path) {
    DiskImage image;
    assert(image.mount_raw_auto(path));
    assert(image.mounted());
    assert(image.geometry().cylinders == 80);
    assert(image.geometry().heads == 2);
    assert(image.geometry().sectors_per_track == 9);
    std::array<uint8_t, 512> sector{};
    assert(image.read_sector(0, 0, 1, 2, sector.data(), sector.size()));
    assert(sector[0] == 0);
    assert(sector[1] == 7);
    sector[0] = 0xA5;
    assert(image.write_sector(0, 0, 2, 2, sector.data(), sector.size()));
    assert(image.flush());
    assert(!image.read_sector(80, 0, 1, 2, sector.data(), sector.size()));
}

static void fdc_write(Bus& bus, uint8_t value) {
    bus.write8(FloppyController::kFdcBase + 3u, value);
}
static uint8_t fdc_read(Bus& bus) {
    return bus.read8(FloppyController::kFdcBase + 3u);
}
static void fdc_command_read_sector(Bus& bus, bool write) {
    fdc_write(bus, write ? 0x05u : 0x06u);
    fdc_write(bus, 0x00u); // drive 0, head 0
    fdc_write(bus, 0x00u); // cylinder 0
    fdc_write(bus, 0x00u); // head 0
    fdc_write(bus, 0x01u); // sector 1
    fdc_write(bus, 0x02u); // 512 bytes
    fdc_write(bus, 0x01u); // EOT
    fdc_write(bus, 0x1Bu);
    fdc_write(bus, 0xFFu);
}

static void test_fdc_pio_read_and_write(const std::string& path) {
    Bus bus;
    FloppyController fdc;
    assert(fdc.attach(bus));
    assert(fdc.mount_floppy(0, path));
    bus.write16(FloppyController::kControlBase + 2u, 0x0080u); // select drive 0, motor on
    assert(fdc.drive_ready(0));

    fdc_command_read_sector(bus, false);
    std::array<uint8_t, 512> input{};
    for (uint8_t& value : input)
        value = fdc_read(bus);
    assert(input[0] == 0);
    assert(input[1] == 7);
    // Consume the seven-byte result phase before issuing the next command.
    for (unsigned i = 0; i < 7; ++i)
        (void)fdc_read(bus);

    fdc_command_read_sector(bus, true);
    std::array<uint8_t, 512> output{};
    output.fill(0x5A);
    for (uint8_t value : output)
        fdc_write(bus, value);
    for (unsigned i = 0; i < 7; ++i)
        (void)fdc_read(bus);

    std::array<uint8_t, 512> verify{};
    DiskImage verify_image;
    assert(verify_image.mount_raw_auto(path));
    assert(verify_image.read_sector(0, 0, 1, 2, verify.data(), verify.size()));
    assert(verify[0] == 0x5A);
    assert(verify[511] == 0x5A);
}

int main() {
    const std::string path = make_test_image();
    test_raw_image_geometry_and_sector_io(path);
    test_fdc_pio_read_and_write(path);
    std::remove(path.c_str());
    std::cout << "KixSharp360 disk and FDC tests passed\n";
    return 0;
}
