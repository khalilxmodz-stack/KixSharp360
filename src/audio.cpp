#include "kixsharp/audio.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace kixsharp {
namespace {
constexpr std::array<uint16_t, 4> kAdpcmDividers{{1024, 768, 512, 512}};
constexpr std::array<int16_t, 49> kOkiStepTable{{
    16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
    73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253,
    279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876,
    963, 1060, 1166, 1282, 1411, 1552
}};
constexpr std::array<int8_t, 8> kIndexShift{{-1, -1, -1, -1, 2, 4, 6, 8}};
}

Audio::Audio()
    : ymfm::ymfm_interface(),
      ym2151_(*this) {
    ym2151_.reset();
    sample_rate_ = std::max<uint32_t>(ym2151_.sample_rate(kMasterFmClock), 1);
    set_adpcm_rate(2);
}

bool Audio::attach(Bus& bus) {
    return bus.map_device(kYm2151Base, 0x00E91FFF, this,
                          ym_bus_read8, ym_bus_read16, ym_bus_write8, ym_bus_write16) &&
           bus.map_device(kAdpcmBase, 0x00E92003, this,
                          adpcm_bus_read8, adpcm_bus_read16, adpcm_bus_write8, adpcm_bus_write16) &&
           bus.map_device(0x00E9A000, 0x00E9BFFF, this,
                          ppi_bus_read8, ppi_bus_read16, ppi_bus_write8, ppi_bus_write16);
}

uint8_t Audio::ym_bus_read8(void* context, uint32_t offset) {
    auto& self = *static_cast<Audio*>(context);
    return (offset & 1u) ? self.read_ym2151((offset >> 1) & 1u) : 0xFFu;
}
uint16_t Audio::ym_bus_read16(void* context, uint32_t offset) {
    auto& self = *static_cast<Audio*>(context);
    return static_cast<uint16_t>(0xFF00u | self.read_ym2151((offset >> 1) & 1u));
}
void Audio::ym_bus_write8(void* context, uint32_t offset, uint8_t value) {
    if (offset & 1u)
        static_cast<Audio*>(context)->write_ym2151((offset >> 1) & 1u, value);
}
void Audio::ym_bus_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<Audio*>(context)->write_ym2151((offset >> 1) & 1u, static_cast<uint8_t>(value));
}
uint8_t Audio::adpcm_bus_read8(void* context, uint32_t offset) {
    if ((offset & 1u) == 0u) return 0xFFu;
    return static_cast<Audio*>(context)->read_adpcm((offset >> 1) & 1u);
}
uint16_t Audio::adpcm_bus_read16(void* context, uint32_t offset) {
    return static_cast<uint16_t>(0xFF00u |
        static_cast<Audio*>(context)->read_adpcm((offset >> 1) & 1u));
}
void Audio::adpcm_bus_write8(void* context, uint32_t offset, uint8_t value) {
    if (offset & 1u)
        static_cast<Audio*>(context)->write_adpcm((offset >> 1) & 1u, value);
}
void Audio::adpcm_bus_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<Audio*>(context)->write_adpcm((offset >> 1) & 1u, static_cast<uint8_t>(value));
}
uint8_t Audio::ppi_bus_read8(void* context, uint32_t offset) {
    if ((offset & 1u) == 0u) return 0xFFu;
    return static_cast<Audio*>(context)->read_ppi((offset >> 1) & 3u);
}
uint16_t Audio::ppi_bus_read16(void* context, uint32_t offset) {
    return static_cast<uint16_t>(0xFF00u |
        static_cast<Audio*>(context)->read_ppi((offset >> 1) & 3u));
}
void Audio::ppi_bus_write8(void* context, uint32_t offset, uint8_t value) {
    if (offset & 1u)
        static_cast<Audio*>(context)->write_ppi((offset >> 1) & 3u, value);
}
void Audio::ppi_bus_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<Audio*>(context)->write_ppi((offset >> 1) & 3u, static_cast<uint8_t>(value));
}
uint8_t Audio::read_ppi(uint32_t port) const {
    return ppi_registers_[port & 3u];
}
void Audio::write_ppi(uint32_t port, uint8_t value) {
    port &= 3u;
    ppi_registers_[port] = value;
    if (port == 2u) {
        set_adpcm_pan(value & 0x03u);
        set_adpcm_rate(static_cast<uint8_t>((value >> 2) & 0x03u));
    }
}

uint8_t Audio::read_ym2151(uint32_t offset) {
    return ym2151_.read(offset & 1u);
}

void Audio::write_ym2151(uint32_t offset, uint8_t value) {
    ym2151_.write(offset & 1u, value);
}

uint8_t Audio::read_adpcm(uint32_t offset) const {
    (void)offset;
    // The MSM6258 status port returns bit 7 clear while playing and set while stopped.
    return adpcm_playing_ ? 0x00u : 0x80u;
}

void Audio::write_adpcm(uint32_t offset, uint8_t value) {
    if ((offset & 1u) == 0u) {
        // Control port: STOP has priority over PLAY. RECORD is not connected on the
        // standard X68000 board, so it is intentionally ignored.
        if (value & 0x01u) {
            adpcm_playing_ = false;
        } else if (value & 0x02u) {
            if (!adpcm_playing_) {
                adpcm_signal_ = -2;
                adpcm_step_index_ = 0;
                low_nibble_pending_ = false;
                adpcm_rate_accumulator_ = 0;
            }
            adpcm_playing_ = true;
            adpcm_reset_ = false;
        } else {
            adpcm_playing_ = false;
        }
    } else {
        // Data port: latch a new byte for the high-nibble-first ADPCM decoder.
        if (!adpcm_reset_)
            push_adpcm_bytes(&value, 1);
    }
}

void Audio::set_adpcm_rate(uint8_t rate_code) {
    adpcm_rate_code_ = static_cast<uint8_t>(rate_code & 3u);
    adpcm_divider_ = kAdpcmDividers[adpcm_rate_code_];
}

void Audio::set_adpcm_pan(uint8_t pan) {
    adpcm_pan_ = static_cast<uint8_t>(pan & 3u);
}

void Audio::set_adpcm_clock_4mhz(bool enabled) {
    adpcm_clock_hz_ = enabled ? 4000000u : 8000000u;
}

void Audio::set_adpcm_reset(bool reset) {
    adpcm_reset_ = reset;
    if (reset) {
        adpcm_playing_ = false;
        adpcm_fifo_.clear();
        low_nibble_pending_ = false;
        adpcm_signal_ = -2;
        adpcm_step_index_ = 0;
        adpcm_rate_accumulator_ = 0;
    }
}

void Audio::push_adpcm_bytes(const uint8_t* bytes, std::size_t count) {
    if (bytes == nullptr || adpcm_reset_) return;
    // Bound the staging FIFO so a malformed DMA stream cannot grow host memory.
    constexpr std::size_t kMaxFifoBytes = 1u << 20;
    for (std::size_t i = 0; i < count && adpcm_fifo_.size() < kMaxFifoBytes; ++i)
        adpcm_fifo_.push_back(bytes[i]);
}

void Audio::ymfm_set_timer(uint32_t timer, int32_t duration_in_clocks) {
    if (timer >= timer_remaining_.size()) return;
    timer_remaining_[timer] = duration_in_clocks < 0
        ? -1
        : static_cast<int64_t>(duration_in_clocks);
}

void Audio::ymfm_set_busy_end(uint32_t clocks) {
    busy_remaining_ = static_cast<int64_t>(clocks);
}

bool Audio::ymfm_is_busy() {
    return busy_remaining_ > 0;
}

void Audio::ymfm_update_irq(bool asserted) {
    fm_irq_ = asserted;
}

void Audio::ymfm_external_write(ymfm::access_class type, uint32_t address, uint8_t data) {
    if (type != ymfm::ACCESS_IO || address != 0) return;

    // YM2151 CT1/CT2 outputs are connected to ADPCM clock select and FDC ready.
    set_adpcm_clock_4mhz((data & 0x02u) != 0);
    // CT1 high disconnects the FDC ready input; low reconnects the ready signal.
    floppy_ready_ = (data & 0x01u) == 0;
}

void Audio::advance_fm_clocks(uint32_t clocks) {
    if (busy_remaining_ > 0)
        busy_remaining_ = std::max<int64_t>(0, busy_remaining_ - clocks);

    uint32_t remaining = clocks;
    while (remaining > 0) {
        int64_t nearest = remaining;
        for (const int64_t timer : timer_remaining_)
            if (timer >= 0) nearest = std::min(nearest, timer);

        if (nearest > 0) {
            for (int64_t& timer : timer_remaining_)
                if (timer >= 0) timer -= nearest;
            remaining -= static_cast<uint32_t>(nearest);
        }

        bool fired = false;
        for (uint32_t timer = 0; timer < timer_remaining_.size(); ++timer) {
            if (timer_remaining_[timer] == 0) {
                timer_remaining_[timer] = -1;
                if (m_engine != nullptr)
                    m_engine->engine_timer_expired(timer);
                fired = true;
            }
        }
        if (nearest == 0 && !fired) break;
    }
}

int16_t Audio::decode_adpcm_nibble(uint8_t nibble) {
    const int32_t step = kOkiStepTable[static_cast<std::size_t>(adpcm_step_index_)];
    int32_t difference = step >> 3;
    if (nibble & 1u) difference += step >> 2;
    if (nibble & 2u) difference += step >> 1;
    if (nibble & 4u) difference += step;
    if (nibble & 8u) difference = -difference;

    adpcm_signal_ = std::clamp(adpcm_signal_ + difference, -2048, 2047);
    const int32_t next_index = adpcm_step_index_ + kIndexShift[nibble & 7u];
    adpcm_step_index_ = std::clamp(next_index, 0, 48);
    return static_cast<int16_t>(adpcm_signal_ << 4);
}

int16_t Audio::next_adpcm_sample() {
    if (adpcm_reset_ || !adpcm_playing_ || adpcm_fifo_.empty()) return 0;
    uint8_t nibble = 0;
    if (!low_nibble_pending_) {
        current_adpcm_byte_ = adpcm_fifo_.front();
        adpcm_fifo_.pop_front();
        nibble = static_cast<uint8_t>(current_adpcm_byte_ >> 4);
        low_nibble_pending_ = true;
    } else {
        nibble = static_cast<uint8_t>(current_adpcm_byte_ & 0x0Fu);
        low_nibble_pending_ = false;
    }
    return decode_adpcm_nibble(nibble);
}

int16_t Audio::saturate16(int32_t value) {
    return static_cast<int16_t>(std::clamp(value, -32768, 32767));
}

void Audio::render_stereo(int16_t* output, std::size_t frames) {
    if (output == nullptr) return;
    const uint32_t safe_rate = std::max<uint32_t>(sample_rate_, 1);
    const uint32_t fm_clocks_per_sample = std::max<uint32_t>(kMasterFmClock / safe_rate, 1);
    const uint32_t adpcm_rate = std::max<uint32_t>(
        1, (adpcm_clock_hz_ / 2u) / std::max<uint16_t>(adpcm_divider_, 1));

    for (std::size_t i = 0; i < frames; ++i) {
        ymfm::ym2151::output_data fm{};
        ym2151_.generate(&fm, 1);
        advance_fm_clocks(fm_clocks_per_sample);

        adpcm_rate_accumulator_ += adpcm_rate;
        int16_t adpcm = 0;
        if (adpcm_rate_accumulator_ >= safe_rate) {
            adpcm_rate_accumulator_ -= safe_rate;
            adpcm = next_adpcm_sample();
        } else if (!adpcm_reset_ && adpcm_playing_ && (!adpcm_fifo_.empty() || low_nibble_pending_)) {
            adpcm = static_cast<int16_t>(adpcm_signal_ << 4);
        }

        int32_t left = fm.data[0];
        int32_t right = fm.data[1];
        if (adpcm_pan_ != 1u && adpcm_pan_ != 3u) left += adpcm;
        if (adpcm_pan_ != 2u && adpcm_pan_ != 3u) right += adpcm;
        output[i * 2] = saturate16(left);
        output[i * 2 + 1] = saturate16(right);
    }
}

} // namespace kixsharp
