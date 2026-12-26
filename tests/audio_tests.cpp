#ifdef NDEBUG
#undef NDEBUG
#endif

#include "kixsharp/audio.hpp"
#include "kixsharp/bus.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>

using kixsharp::Audio;
using kixsharp::Bus;

int main() {
    Audio audio;
    assert(audio.sample_rate() > 0);

    Bus bus;
    Audio mapped_audio;
    assert(mapped_audio.attach(bus));
    bus.write16(Audio::kYm2151Base, 0x0020u);
    bus.write16(Audio::kYm2151Base + 2, 0x00C7u);
    bus.write16(Audio::kYm2151Base, 0x0008u);
    bus.write16(Audio::kYm2151Base + 2, 0x0078u);

    // YM2151 address/data ports accept register writes and expose the status port.
    // ADPCM status is stopped before PLAY, and the two low-byte ports follow
    // the X68000 map: control at E92001, data at E92003.
    assert(audio.read_adpcm(0) == 0x80u);
    audio.write_adpcm(0, 0x02u);
    assert(audio.read_adpcm(0) == 0x00u);
    audio.write_adpcm(1, 0x17u);
    assert(audio.adpcm_fifo_size() == 1u);
    audio.write_adpcm(0, 0x01u);
    assert(audio.read_adpcm(0) == 0x80u);
    audio.set_adpcm_reset(true);
    audio.set_adpcm_reset(false);

    audio.write_ym2151(0, 0x20);
    audio.write_ym2151(1, 0xC7);
    audio.write_ym2151(0, 0x08);
    audio.write_ym2151(1, 0x78);
    assert((audio.read_ym2151(1) & 0x80u) != 0); // BUSY is set immediately after the write.
    std::array<int16_t, 16> busy_samples{};
    audio.render_stereo(busy_samples.data(), busy_samples.size() / 2u);
    assert((audio.read_ym2151(1) & 0x80u) == 0); // The busy flag clears as chip clocks advance.

    // PPI sample-rate and pan controls follow the X68000 wiring.
    audio.set_adpcm_rate(0);
    audio.set_adpcm_pan(0);
    audio.set_adpcm_clock_4mhz(false);

    const std::array<uint8_t, 4> adpcm{{0x17, 0x28, 0x39, 0x4A}};
    audio.write_adpcm(0, 0x02u); // Start the MSM6258 before supplying test samples.
    audio.push_adpcm_bytes(adpcm.data(), adpcm.size());
    assert(audio.adpcm_fifo_size() == adpcm.size());

    std::array<int16_t, 512> stereo{};
    audio.render_stereo(stereo.data(), stereo.size() / 2);
    bool non_zero = false;
    for (int16_t sample : stereo) non_zero = non_zero || sample != 0;
    assert(non_zero);

    audio.set_adpcm_reset(true);
    assert(audio.adpcm_fifo_size() == 0);
    assert((audio.read_adpcm(0) & 0x80u) != 0);

    std::cout << "KixSharp360 audio tests passed\n";
    return 0;
}
