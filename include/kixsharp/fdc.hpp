#pragma once

#include "kixsharp/bus.hpp"
#include "kixsharp/disk.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace kixsharp {

class FloppyController {
public:
    static constexpr uint32_t kFdcBase = 0x00E94000;
    static constexpr uint32_t kControlBase = 0x00E94004;

    FloppyController() = default;
    bool attach(Bus& bus);

    bool mount_floppy(uint8_t drive, const std::string& path,
                      bool force_write_protect = false);
    bool mount_floppy(uint8_t drive, const std::string& path,
                      DiskGeometry geometry, bool force_write_protect = false);
    void eject(uint8_t drive);
    bool drive_ready(uint8_t drive) const noexcept;
    bool interrupt_pending() const noexcept { return interrupt_pending_; }
    uint8_t selected_drive() const noexcept { return selected_drive_; }

    uint8_t read_fdc_port(uint32_t port);
    void write_fdc_port(uint32_t port, uint8_t value);
    uint16_t read_control(uint32_t word_offset) const;
    void write_control(uint32_t word_offset, uint16_t value);

private:
    enum class Phase : uint8_t { Command, ReadData, WriteData, Result };

    static uint8_t fdc_bus_read8(void*, uint32_t);
    static uint16_t fdc_bus_read16(void*, uint32_t);
    static void fdc_bus_write8(void*, uint32_t, uint8_t);
    static void fdc_bus_write16(void*, uint32_t, uint16_t);
    static uint8_t control_bus_read8(void*, uint32_t);
    static uint16_t control_bus_read16(void*, uint32_t);
    static void control_bus_write8(void*, uint32_t, uint8_t);
    static void control_bus_write16(void*, uint32_t, uint16_t);

    void accept_command_byte(uint8_t value);
    void execute_command();
    void start_read_write(bool write);
    void finish_transfer(bool success, uint8_t st1, uint8_t st2);
    void set_result(std::initializer_list<uint8_t> bytes);
    uint8_t main_status() const noexcept;
    uint8_t sense_drive_status(uint8_t drive_head) const noexcept;
    uint8_t current_cylinder(uint8_t drive) const noexcept;
    void raise_seek_interrupt(uint8_t drive, uint8_t st0);

    std::array<DiskImage, 4> drives_{};
    std::array<uint8_t, 4> cylinders_{};
    std::array<uint8_t, 9> command_{};
    uint8_t command_length_ = 0;
    uint8_t command_expected_ = 0;
    Phase phase_ = Phase::Command;
    std::vector<uint8_t> transfer_;
    std::size_t transfer_position_ = 0;
    std::vector<uint8_t> result_;
    std::size_t result_position_ = 0;
    std::array<uint8_t, 7> transfer_result_{};
    uint8_t selected_drive_ = 0;
    uint8_t control_drives_ = 0;
    uint8_t drive_control_ = 0;
    uint8_t interrupt_st0_ = 0x80;
    uint8_t interrupt_pcn_ = 0;
    bool interrupt_pending_ = false;
    bool motor_on_ = false;
    uint16_t data_rate_kbps_ = 500;
};

} // namespace kixsharp
