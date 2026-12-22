// SPDX-License-Identifier: MIT
/// Records from the private sound system of audio-session.sh. LCS_AUDIO names the backend.
#include "TestSupport.h"
#include "audio/AudioServer.h"

#include <algorithm>
#include <cmath>
#ifdef LCS_HAVE_JACK
#include <jack/jack.h>
#endif

namespace lcs {
namespace {

using namespace test;
using namespace std::chrono_literals;

class Recorder final : public IAudioSink {
public:
    void onSamples(std::span<const float> samples) override {
        const std::lock_guard lock(mutex_);
        samples_.insert(samples_.end(), samples.begin(), samples.end());
    }
    void onSourceLost(const Error& error) override {
        const std::lock_guard lock(mutex_);
        lost_ = error;
    }
    std::vector<float> take() {
        const std::lock_guard lock(mutex_);
        return std::exchange(samples_, {});
    }
    std::optional<Error> lost() {
        const std::lock_guard lock(mutex_);
        return lost_;
    }

private:
    std::mutex mutex_;
    std::vector<float> samples_;
    std::optional<Error> lost_;
};

float peak(const std::vector<float>& samples) {
    float result = 0;
    for (const float s : samples)
        result = std::max(result, std::fabs(s));
    return result;
}
struct Tone {
    double frequency = 0;
    int periods = 0;
    int breaks = 0; ///< Periods of another length, where the sound server dropped or added data.
};
/// Measures the first channel from its rising zero crossings. A sound server without real-time
/// priority skips cycles on a busy computer; such breaks are counted and not averaged into the
/// pitch. A wrong sample rate changes every period and is still found.
Tone measure(const std::vector<float>& samples, int channels, int rate) {
    const auto step = static_cast<std::size_t>(channels);
    std::vector<double> lengths;
    double previous = -1;
    for (std::size_t i = step; i < samples.size(); i += step) {
        const double before = samples[i - step];
        const double after = samples[i];
        if (before < 0 && after >= 0) {
            const double position =
                static_cast<double>(i / step) - after / (after - before); // Interpolated.
            if (previous >= 0)
                lengths.push_back(position - previous);
            previous = position;
        }
    }
    Tone tone;
    if (lengths.empty())
        return tone;
    auto sorted = lengths;
    std::ranges::sort(sorted);
    const double median = sorted[sorted.size() / 2];
    double sum = 0;
    for (const double length : lengths) {
        if (std::fabs(length - median) < median * 0.03) {
            sum += length;
            ++tone.periods;
        } else {
            ++tone.breaks;
        }
    }
    tone.frequency = static_cast<double>(tone.periods) * rate / sum;
    return tone;
}

#ifdef LCS_HAVE_JACK
/// JACK client that plays the tone on the playback ports.
class Player {
public:
    explicit Player(const char* name)
        : client_(jack_client_open(name, JackNoStartServer, nullptr)) {
        if (!client_)
            return;
        rate_ = jack_get_sample_rate(client_);
        port_ = jack_port_register(client_, "out", JACK_DEFAULT_AUDIO_TYPE, JackPortIsOutput, 0);
        jack_set_process_callback(
            client_,
            [](jack_nframes_t n, void* self) {
                auto& p = *static_cast<Player*>(self);
                auto* out = static_cast<float*>(jack_port_get_buffer(p.port_, n));
                for (jack_nframes_t i = 0; i < n; ++i)
                    out[i] =
                        0.36F * static_cast<float>(std::sin(
                                    2 * M_PI * 440 * static_cast<double>(p.position_++) / p.rate_));
                return 0;
            },
            this);
        jack_activate(client_);
        jack_connect(client_, (std::string(name) + ":out").c_str(), "system:playback_1");
        jack_connect(client_, (std::string(name) + ":out").c_str(), "system:playback_2");
    }
    ~Player() {
        if (client_)
            jack_client_close(client_);
    }
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

private:
    jack_client_t* client_;
    jack_port_t* port_ = nullptr;
    double rate_ = 0;
    std::uint64_t position_ = 0;
};
#endif

struct Audio : testing::Test {
    AudioServer server = AudioServer::Automatic;
    std::unique_ptr<IAudioBackend> backend;
#ifdef LCS_HAVE_JACK
    std::unique_ptr<Player> player;
#endif
    void SetUp() override {
        const char* name = std::getenv("LCS_AUDIO");
        ASSERT_NE(name, nullptr);
        server = fromString<AudioServer>(name).value();
        backend = selectAudioBackend(server, audioServerFactories());
        const auto description = backend->serverDescription();
        if (!description && description.error().code() == ErrorCode::UnsupportedFeature)
            GTEST_SKIP() << description.error().message();
        ASSERT_TRUE(description) << description.error().describe();
        std::printf("server: %s\n", description->c_str());
#ifdef LCS_HAVE_JACK
        if (server == AudioServer::Jack)
            player = std::make_unique<Player>("tone");
#endif
    }
    void expectTone(const AudioSource& source, AudioFormat format) {
        Recorder recorder;
        const auto capture = backend->createCapture();
        const Status status = capture->start(source, format, recorder);
        ASSERT_TRUE(status) << status.error().describe();
        // A virtual PulseAudio sink first finishes a block of up to two seconds.
        std::size_t received = 0;
        ASSERT_TRUE(eventually([&] {
            const auto samples = recorder.take();
            received += samples.size();
            return received > 20000 && peak(samples) > 0.2F; // The player may start later.
        })) << received
            << " samples without the tone";
        std::this_thread::sleep_for(1s);
        capture->stop();
        const auto samples = recorder.take();
        EXPECT_EQ(samples.size() % static_cast<std::size_t>(format.channels), 0U);
        // The ALSA file device has no clock; every other source runs in real time.
        if (server != AudioServer::Alsa) {
            EXPECT_NEAR(static_cast<double>(samples.size()) / format.channels / format.sampleRate,
                        1.0, 0.25);
        }
        const Tone tone = measure(samples, format.channels, format.sampleRate);
        std::printf("tone: %.2f Hz, %d periods, %d breaks\n", tone.frequency, tone.periods,
                    tone.breaks);
        EXPECT_NEAR(tone.frequency, 440, 1);
        EXPECT_GT(tone.periods, 300);
        // The ALSA file device repeats data with small buffers; arecord shows the same breaks.
        if (server != AudioServer::Alsa) {
            EXPECT_LE(tone.breaks, tone.periods / 20);
        }
        EXPECT_GT(peak(samples), 0.2F);
        EXPECT_LE(peak(samples), 1.0F);
        EXPECT_FALSE(recorder.lost());
        std::this_thread::sleep_for(50ms);
        EXPECT_TRUE(recorder.take().empty()) << "samples after stop()";
    }
};

TEST_F(Audio, RecordsWhatTheSystemPlays) {
    if (server == AudioServer::Alsa) {
        Recorder recorder;
        const Status status = backend->createCapture()->start(
            {AudioSourceKind::SystemOutput, "default", "", 0}, {}, recorder);
        ASSERT_FALSE(status) << "no loopback device is configured";
        EXPECT_EQ(status.error().code(), ErrorCode::UnsupportedFeature);
        EXPECT_NE(status.error().message().find("snd-aloop"), std::string::npos);
        return;
    }
    expectTone({AudioSourceKind::SystemOutput, "default", "System", 0}, {48000, 2});
    expectTone({AudioSourceKind::SystemOutput, "default", "System", 0}, {44100, 1});
}

TEST_F(Audio, RecordsTheMicrophone) {
    if (server == AudioServer::Alsa) {
        expectTone({AudioSourceKind::Microphone, "default", "", 0}, {48000, 2});
        expectTone({AudioSourceKind::Microphone, "default", "", 0},
                   {48000, 1}); // The file device distorts other rates.
        return;
    }
    Recorder recorder; // The virtual microphones are silent: samples must arrive, but no signal.
    const auto capture = backend->createCapture();
    const Status status =
        capture->start({AudioSourceKind::Microphone, "default", "", 0}, {}, recorder);
    ASSERT_TRUE(status) << status.error().describe();
    std::vector<float> samples;
    EXPECT_TRUE(eventually([&] {
        const auto more = recorder.take();
        samples.insert(samples.end(), more.begin(), more.end());
        return samples.size() > 50000;
    }));
    EXPECT_LT(peak(samples), 0.01F) << "the default microphone recorded another source";
}

TEST_F(Audio, ListsAndRecordsNamedSources) {
    const auto sources = backend->sources();
    ASSERT_TRUE(sources) << sources.error().describe();
    std::map<AudioSourceKind, int> kinds;
    for (const auto& source : *sources) {
        std::printf("source: %d %s (%s)\n", static_cast<int>(source.kind), source.id.c_str(),
                    source.description.c_str());
        EXPECT_FALSE(source.id.empty());
        EXPECT_FALSE(source.description.empty());
        ++kinds[source.kind];
    }
    if (server == AudioServer::Alsa)
        return; // The private configuration has no card.
    EXPECT_GE(kinds[AudioSourceKind::Microphone], 1);
    EXPECT_GE(kinds[AudioSourceKind::SystemOutput], 1);
    EXPECT_EQ(kinds[AudioSourceKind::Application], 1);
    for (const auto& source : *sources) {
        const bool tone = source.kind == AudioSourceKind::Application ||
                          source.id.starts_with("speakers") || source.id == "playback";
        if (tone)
            expectTone(source, {48000, 2});
    }
}

TEST_F(Audio, ReportsAMissingSource) {
    Recorder recorder;
    EXPECT_FALSE(backend->createCapture()->start(
        {AudioSourceKind::Microphone, "does-not-exist", "", 0}, {}, recorder));
    EXPECT_FALSE(backend->createCapture()->start(
        {AudioSourceKind::Application, "stream:999999", "", 999999}, {}, recorder));
}

TEST_F(Audio, AutomaticSelectionFindsThisServer) {
    const auto description =
        selectAudioBackend(AudioServer::Automatic, audioServerFactories())->serverDescription();
    ASSERT_TRUE(description);
    EXPECT_EQ(*description, *backend->serverDescription());
}

} // namespace
} // namespace lcs
