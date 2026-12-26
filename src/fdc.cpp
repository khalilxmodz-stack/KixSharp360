#include "kixsharp/fdc.hpp"

#include <algorithm>
#include <initializer_list>

namespace kixsharp {

bool FloppyController::attach(Bus& bus) {
    return bus.map_device(kFdcBase, 0x00E94003, this,
                          fdc_bus_read8, fdc_bus_read16,
                          fdc_bus_write8, fdc_bus_write16) &&
           bus.map_device(kControlBase, 0x00E94007, this,
                          control_bus_read8, control_bus_read16,
                          control_bus_write8, control_bus_write16);
}

bool FloppyController::mount_floppy(uint8_t drive, const std::string& path,
                                    bool force_write_protect) {
    if (drive >= drives_.size()) return false;
    eject(drive);
    return drives_[drive].mount_raw_auto(path, force_write_protect);
}

bool FloppyController::mount_floppy(uint8_t drive, const std::string& path,
                                    DiskGeometry geometry, bool force_write_protect) {
    if (drive >= drives_.size()) return false;
    eject(drive);
    return drives_[drive].mount_raw(path, geometry, force_write_protect);
}

void FloppyController::eject(uint8_t drive) {
    if (drive < drives_.size())
        drives_[drive].unmount();
}

bool FloppyController::drive_ready(uint8_t drive) const noexcept {
    return drive < drives_.size() && drives_[drive].mounted() && motor_on_;
}

uint8_t FloppyController::current_cylinder(uint8_t drive) const noexcept {
    return drive < cylinders_.size() ? cylinders_[drive] : 0;
}

void FloppyController::raise_seek_interrupt(uint8_t drive, uint8_t st0) {
    interrupt_st0_ = static_cast<uint8_t>(st0 | (drive & 3u));
    interrupt_pcn_ = current_cylinder(drive);
    interrupt_pending_ = true;
}

uint8_t FloppyController::main_status() const noexcept {
    uint8_t value = 0x80u;
    if (phase_ != Phase::Command || command_length_ != 0)
        value |= 0x10u; // Controller busy.
    if (phase_ == Phase::ReadData || phase_ == Phase::Result)
        value |= 0x40u; // Controller to host.
    if (phase_ == Phase::ReadData || phase_ == Phase::WriteData)
        value |= 0x20u; // Non-DMA byte transfer.
    if (phase_ != Phase::Command)
        value |= static_cast<uint8_t>(1u << selected_drive_);
    return value;
}

uint8_t FloppyController::sense_drive_status(uint8_t drive_head) const noexcept {
    const uint8_t drive = drive_head & 3u;
    const uint8_t head = static_cast<uint8_t>((drive_head >> 2) & 1u);
    uint8_t status = static_cast<uint8_t>(drive | (head << 2));
    if (drive_ready(drive)) status |= 0x20u;
    if (cylinders_[drive] == 0) status |= 0x10u;
    if (drive < drives_.size() && drives_[drive].write_protected()) status |= 0x40u;
    return status;
}

uint8_t FloppyController::read_fdc_port(uint32_t port) {
    if ((port & 1u) == 0u)
        return main_status();

    if (phase_ == Phase::ReadData) {
        if (transfer_position_ < transfer_.size()) {
            const uint8_t value = transfer_[transfer_position_++];
            if (transfer_position_ >= transfer_.size())
                finish_transfer(true, 0, 0);
            return value;
        }
        finish_transfer(true, 0, 0);
    }

    if (phase_ == Phase::Result) {
        if (result_position_ < result_.size()) {
            const uint8_t value = result_[result_position_++];
            if (result_position_ >= result_.size()) {
                result_.clear();
                result_position_ = 0;
                phase_ = Phase::Command;
                command_length_ = 0;
                command_expected_ = 0;
            }
            return value;
        }
        phase_ = Phase::Command;
        command_length_ = 0;
        command_expected_ = 0;
    }
    return 0xFFu;
}

void FloppyController::write_fdc_port(uint32_t port, uint8_t value) {
    if ((port & 1u) == 0u) return;
    if (phase_ == Phase::WriteData) {
        if (transfer_position_ < transfer_.size())
            transfer_[transfer_position_++] = value;
        if (transfer_position_ >= transfer_.size())
            finish_transfer(true, 0, 0);
        return;
    }
    if (phase_ == Phase::Command)
        accept_command_byte(value);
}

void FloppyController::accept_command_byte(uint8_t value) {
    if (command_length_ >= command_.size()) {
        command_length_ = 0;
        command_expected_ = 0;
    }
    if (command_length_ == 0) {
        command_[0] = value;
        command_length_ = 1;
        const uint8_t opcode = value & 0x1Fu;
        switch (opcode) {
        case 0x03: command_expected_ = 3; break; // SPECIFY
        case 0x04: command_expected_ = 2; break; // SENSE DRIVE STATUS
        case 0x07: command_expected_ = 2; break; // RECALIBRATE
        case 0x08: command_expected_ = 1; break; // SENSE INTERRUPT
        case 0x0A: command_expected_ = 2; break; // READ ID
        case 0x0F: command_expected_ = 3; break; // SEEK
        case 0x05: case 0x06: command_expected_ = 9; break; // WRITE/READ DATA
        default:
            set_result({0x80u});
            return;
        }
    } else if (command_length_ < command_.size()) {
        command_[command_length_++] = value;
    }

    if (command_expected_ != 0 && command_length_ >= command_expected_)
        execute_command();
}

void FloppyController::set_result(std::initializer_list<uint8_t> bytes) {
    result_.assign(bytes.begin(), bytes.end());
    result_position_ = 0;
    phase_ = Phase::Result;
}

void FloppyController::execute_command() {
    const uint8_t opcode = command_[0] & 0x1Fu;
    const uint8_t drive_head = command_length_ > 1 ? command_[1] : selected_drive_;
    const uint8_t drive = drive_head & 3u;
    selected_drive_ = drive;

    switch (opcode) {
    case 0x03: // SPECIFY: timing parameters are accepted; the controller uses byte I/O.
        phase_ = Phase::Command;
        command_length_ = 0;
        command_expected_ = 0;
        break;
    case 0x04: // SENSE DRIVE STATUS
        set_result({sense_drive_status(drive_head)});
        break;
    case 0x07: // RECALIBRATE
        if (drive < cylinders_.size())
            cylinders_[drive] = 0;
        raise_seek_interrupt(drive, 0x20u);
        phase_ = Phase::Command;
        command_length_ = 0;
        command_expected_ = 0;
        break;
    case 0x08: { // SENSE INTERRUPT STATUS
        const uint8_t st0 = interrupt_pending_ ? interrupt_st0_ : 0x80u;
        const uint8_t pcn = interrupt_pending_ ? interrupt_pcn_ : current_cylinder(drive);
        interrupt_pending_ = false;
        set_result({st0, pcn});
        break;
    }
    case 0x0A: { // READ ID
        if (!drive_ready(drive)) {
            set_result({static_cast<uint8_t>(0x48u | drive), 0x04u, 0u,
                        current_cylinder(drive), static_cast<uint8_t>((drive_head >> 2) & 1u), 1u, 2u});
        } else {
            set_result({static_cast<uint8_t>(0x00u | drive), 0u, 0u,
                        current_cylinder(drive), static_cast<uint8_t>((drive_head >> 2) & 1u), 1u, 2u});
        }
        break;
    }
    case 0x0F: // SEEK
        if (drive < cylinders_.size())
            cylinders_[drive] = command_[2];
        raise_seek_interrupt(drive, 0x20u);
        phase_ = Phase::Command;
        command_length_ = 0;
        command_expected_ = 0;
        break;
    case 0x05: // WRITE DATA
        start_read_write(true);
        break;
    case 0x06: // READ DATA
        start_read_write(false);
        break;
    default:
        set_result({0x80u});
        break;
    }
}

void FloppyController::start_read_write(bool write) {
    const uint8_t drive_head = command_[1];
    const uint8_t drive = drive_head & 3u;
    const uint8_t head = static_cast<uint8_t>((drive_head >> 2) & 1u);
    const uint16_t cylinder = command_[2];
    const uint8_t sector = command_[4];
    const uint8_t size_code = command_[5];
    const uint8_t eot = std::max<uint8_t>(command_[6], sector);
    if (!drive_ready(drive) || size_code > 7u || sector == 0u) {
        finish_transfer(false, 0x04u, 0);
        return;
    }

    const std::size_t sector_bytes = static_cast<std::size_t>(128u << size_code);
    const uint32_t sector_count = std::min<uint32_t>(
        static_cast<uint32_t>(eot - sector) + 1u, 36u);
    if (sector_count == 0u || sector_bytes > 16384u) {
        finish_transfer(false, 0x04u, 0);
        return;
    }

    transfer_.assign(sector_bytes * sector_count, 0);
    transfer_position_ = 0;
    transfer_result_ = {{static_cast<uint8_t>(drive | (head << 2)), 0, 0,
                         static_cast<uint8_t>(cylinder), head, sector, size_code}};

    if (!write) {
        for (uint32_t i = 0; i < sector_count; ++i) {
            if (!drives_[drive].read_sector(
                    cylinder, head, static_cast<uint8_t>(sector + i), size_code,
                    transfer_.data() + i * sector_bytes, sector_bytes)) {
                finish_transfer(false, 0x04u, 0);
                return;
            }
        }
        phase_ = Phase::ReadData;
    } else {
        if (drives_[drive].write_protected()) {
            finish_transfer(false, 0x02u, 0);
            return;
        }
        phase_ = Phase::WriteData;
    }
    command_length_ = 0;
    command_expected_ = 0;
}

void FloppyController::finish_transfer(bool success, uint8_t st1, uint8_t st2) {
    if (phase_ == Phase::WriteData && success) {
        const uint8_t drive_head = transfer_result_[0];
        const uint8_t drive = drive_head & 3u;
        const uint8_t head = static_cast<uint8_t>((drive_head >> 2) & 1u);
        const uint16_t cylinder = transfer_result_[3];
        const uint8_t first_sector = transfer_result_[5];
        const uint8_t size_code = transfer_result_[6];
        const std::size_t sector_bytes = static_cast<std::size_t>(128u << size_code);
        const std::size_t count = sector_bytes == 0 ? 0 : transfer_.size() / sector_bytes;
        for (std::size_t i = 0; i < count; ++i) {
            if (!drives_[drive].write_sector(cylinder, head,
                    static_cast<uint8_t>(first_sector + i), size_code,
                    transfer_.data() + i * sector_bytes, sector_bytes)) {
                success = false;
                st1 = drives_[drive].write_protected() ? 0x02u : 0x04u;
                break;
            }
        }
    }
    uint8_t st0 = transfer_result_[0];
    if (!success) st0 = static_cast<uint8_t>(0x40u | (st0 & 0x07u));
    transfer_result_[0] = st0;
    transfer_result_[1] = st1;
    transfer_result_[2] = st2;
    set_result({transfer_result_[0], transfer_result_[1], transfer_result_[2],
                transfer_result_[3], transfer_result_[4], transfer_result_[5],
                transfer_result_[6]});
    transfer_.clear();
    transfer_position_ = 0;
}

uint16_t FloppyController::read_control(uint32_t word_offset) const {
    if (word_offset == 0u) {
        uint16_t value = 0;
        for (uint8_t drive = 0; drive < drives_.size(); ++drive) {
            if (control_drives_ & (1u << drive)) {
                if (drives_[drive].mounted()) value |= 0x0080u;
                break;
            }
        }
        return value;
    }
    return 0x00FFu;
}

void FloppyController::write_control(uint32_t word_offset, uint16_t value) {
    if (word_offset == 0u) {
        const uint8_t new_control = static_cast<uint8_t>(value & 0x0Fu);
        for (uint8_t drive = 0; drive < drives_.size(); ++drive) {
            if ((control_drives_ & (1u << drive)) && !(new_control & (1u << drive))) {
                if ((value & 0x60u) == 0x20u)
                    eject(drive);
            }
        }
        control_drives_ = new_control;
    } else if (word_offset == 1u) {
        drive_control_ = static_cast<uint8_t>(value);
        selected_drive_ = static_cast<uint8_t>(value & 3u);
        motor_on_ = (value & 0x80u) != 0;
        data_rate_kbps_ = (value & 0x10u) ? 300u : 500u;
    }
}

uint8_t FloppyController::fdc_bus_read8(void* context, uint32_t offset) {
    if ((offset & 1u) == 0u) return 0xFFu;
    return static_cast<FloppyController*>(context)->read_fdc_port((offset >> 1) & 1u);
}
uint16_t FloppyController::fdc_bus_read16(void* context, uint32_t offset) {
    auto& self = *static_cast<FloppyController*>(context);
    return static_cast<uint16_t>(0xFF00u | self.read_fdc_port((offset >> 1) & 1u));
}
void FloppyController::fdc_bus_write8(void* context, uint32_t offset, uint8_t value) {
    if (offset & 1u)
        static_cast<FloppyController*>(context)->write_fdc_port((offset >> 1) & 1u, value);
}
void FloppyController::fdc_bus_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<FloppyController*>(context)->write_fdc_port((offset >> 1) & 1u, static_cast<uint8_t>(value));
}
uint8_t FloppyController::control_bus_read8(void* context, uint32_t offset) {
    const uint16_t value = static_cast<FloppyController*>(context)->read_control((offset >> 1) & 1u);
    return (offset & 1u) ? static_cast<uint8_t>(value) : static_cast<uint8_t>(value >> 8);
}
uint16_t FloppyController::control_bus_read16(void* context, uint32_t offset) {
    return static_cast<FloppyController*>(context)->read_control((offset >> 1) & 1u);
}
void FloppyController::control_bus_write8(void* context, uint32_t offset, uint8_t value) {
    auto& self = *static_cast<FloppyController*>(context);
    const uint32_t word = (offset >> 1) & 1u;
    const uint16_t old = self.read_control(word);
    const uint16_t merged = (offset & 1u)
        ? static_cast<uint16_t>((old & 0xFF00u) | value)
        : static_cast<uint16_t>((old & 0x00FFu) | (static_cast<uint16_t>(value) << 8));
    self.write_control(word, merged);
}
void FloppyController::control_bus_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<FloppyController*>(context)->write_control((offset >> 1) & 1u, value);
}

} // namespace kixsharp
