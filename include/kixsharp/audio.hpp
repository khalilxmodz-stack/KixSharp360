#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>

#include "kixsharp/bus.hpp"
#include "ymfm_opm.h"

namespace kixsharp {

/*
 * X68000 sound subsystem milestone:
 * - YM2151 OPM FM synthesis via the BSD-3-Clause ymfm core.
 * - MSM6258-compatible 4-bit ADPCM decoder with the X68000 clock/divider
 *   and PPI pan controls.
 *
 * Host audio is pulled in interleaved signed 16-bit stereo samples.
 */
class Audio final : public ymfm::ymfm_interface {
public:
    static constexpr uint32_t kYm2151Base = 0x00E90000;
    static constexpr uint32_t kAdpcmBase = 0x00E92000;
    static constexpr uint32_t kMasterFmClock = 4000000;

    Audio();
    bool attach(Bus& bus);

    uint8_t read_ym2151(uint32_t offset);
    void write_ym2151(uint32_t offset, uint8_t value);
    uint8_t read_adpcm(uint32_t offset) const;
    void write_adpcm(uint32_t offset, uint8_t value);

    void set_adpcm_rate(uint8_t rate_code);
    void set_adpcm_pan(uint8_t pan);
    void set_adpcm_clock_4mhz(bool enabled);
    void set_adpcm_reset(bool reset);
    void push_adpcm_bytes(const uint8_t* bytes, std::size_t count);

    void render_stereo(int16_t* output, std::size_t frames);
    uint32_t sample_rate() const noexcept { return sample_rate_; }
    bool fm_irq() const noexcept { return fm_irq_; }
    bool floppy_ready_line() const noexcept { return floppy_ready_; }
    bool adpcm_playing() const noexcept { return adpcm_playing_; }
    std::size_t adpcm_fifo_size() const noexcept { return adpcm_fifo_.size(); }

protected:
    void ymfm_set_timer(uint32_t timer, int32_t duration_in_clocks) override;
    void ymfm_set_busy_end(uint32_t clocks) override;
    bool ymfm_is_busy() override;
    void ymfm_update_irq(bool asserted) override;
    void ymfm_external_write(ymfm::access_class type, uint32_t address, uint8_t data) override;

    static uint8_t ym_bus_read8(void*, uint32_t);
    static uint16_t ym_bus_read16(void*, uint32_t);
    static void ym_bus_write8(void*, uint32_t, uint8_t);
    static void ym_bus_write16(void*, uint32_t, uint16_t);
    static uint8_t adpcm_bus_read8(void*, uint32_t);
    static uint16_t adpcm_bus_read16(void*, uint32_t);
    static void adpcm_bus_write8(void*, uint32_t, uint8_t);
    static void adpcm_bus_write16(void*, uint32_t, uint16_t);
    static uint8_t ppi_bus_read8(void*, uint32_t);
    static uint16_t ppi_bus_read16(void*, uint32_t);
    static void ppi_bus_write8(void*, uint32_t, uint8_t);
    static void ppi_bus_write16(void*, uint32_t, uint16_t);
    uint8_t read_ppi(uint32_t port) const;
    void write_ppi(uint32_t port, uint8_t value);

private:
    void advance_fm_clocks(uint32_t clocks);
    int16_t decode_adpcm_nibble(uint8_t nibble);
    int16_t next_adpcm_sample();
    static int16_t saturate16(int32_t value);

    ymfm::ym2151 ym2151_;
    uint32_t sample_rate_ = 62500;
    uint32_t adpcm_clock_hz_ = 8000000;
    uint16_t adpcm_divider_ = 512;
    uint8_t adpcm_rate_code_ = 2;
    uint8_t adpcm_pan_ = 0;
    bool adpcm_reset_ = false;
    bool adpcm_playing_ = false;
    std::array<uint8_t, 4> ppi_registers_{{0xFF, 0xFF, 0xFF, 0x9B}};
    bool fm_irq_ = false;
    bool floppy_ready_ = false;

    std::array<int64_t, 2> timer_remaining_{{-1, -1}};
    int64_t busy_remaining_ = 0;

    std::deque<uint8_t> adpcm_fifo_;
    bool low_nibble_pending_ = false;
    uint8_t current_adpcm_byte_ = 0;
    int32_t adpcm_signal_ = 0;
    int32_t adpcm_step_index_ = 0;
    uint64_t adpcm_rate_accumulator_ = 0;
};

} // namespace kixsharp
