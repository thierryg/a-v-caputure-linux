// SPDX-License-Identifier: MIT
/// \file TestSupport.h
/// \brief Helpers and fakes shared by the unit tests.
#pragma once

#include "application/RecordingSession.h"
#include "audio/AudioCapture.h"
#include "capture/PacedVideoCapture.h"
#include "domain/Image.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <mutex>
#include <optional>
#include <thread>

namespace lcs::test {

/// Directory that disappears with the object.
class TempDir {
public:
    TempDir() {
        std::string pattern = (std::filesystem::temp_directory_path() / "lcs-test-XXXXXX").string();
        path_ = ::mkdtemp(pattern.data());
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::permissions(path_, std::filesystem::perms::owner_all, ec);
        std::filesystem::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }
    [[nodiscard]] std::filesystem::path operator/(const std::string& name) const {
        return path_ / name;
    }
    [[nodiscard]] std::size_t fileCount() const {
        return static_cast<std::size_t>(
            std::distance(std::filesystem::directory_iterator(path_), {}));
    }

private:
    std::filesystem::path path_;
};

inline std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}
inline void writeFile(const std::filesystem::path& path, const std::string& content) {
    std::ofstream(path, std::ios::binary) << content;
}

/// Sets an environment variable for the lifetime of the object.
class ScopedEnv {
public:
    ScopedEnv(const char* name, const std::string& value) : name_(name) {
        if (const char* old = std::getenv(name)) {
            old_ = old;
        }
        ::setenv(name, value.c_str(), 1);
    }
    ~ScopedEnv() { old_ ? ::setenv(name_, old_->c_str(), 1) : ::unsetenv(name_); }
    ScopedEnv(const ScopedEnv&) = delete;
    ScopedEnv& operator=(const ScopedEnv&) = delete;

private:
    const char* name_;
    std::optional<std::string> old_;
};

struct Rgba {
    int r = 0, g = 0, b = 0, a = 255;
    bool operator==(const Rgba&) const = default;
};
inline std::ostream& operator<<(std::ostream& out, const Rgba& c) {
    return out << '(' << c.r << ',' << c.g << ',' << c.b << ',' << c.a << ')';
}

inline Rgba pixelAt(const FrameView& view, int x, int y) {
    const std::uint8_t* p = view.row(y) + static_cast<std::size_t>(x) * kBytesPerPixel;
    const bool bgr = isBgr(view.format);
    return {p[bgr ? 2 : 0], p[1], p[bgr ? 0 : 2], hasAlpha(view.format) ? p[3] : 255};
}
inline void setPixel(Image& image, int x, int y, Rgba c) {
    std::uint8_t* p = image.data() + static_cast<std::size_t>(y) * image.stride() +
                      static_cast<std::size_t>(x) * kBytesPerPixel;
    const bool bgr = isBgr(image.format());
    p[bgr ? 2 : 0] = static_cast<std::uint8_t>(c.r);
    p[1] = static_cast<std::uint8_t>(c.g);
    p[bgr ? 0 : 2] = static_cast<std::uint8_t>(c.b);
    p[3] = static_cast<std::uint8_t>(c.a);
}
inline Image solid(Size size, Rgba color, PixelFormat format = PixelFormat::RGBA) {
    Image image(size, format);
    for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
            setPixel(image, x, y, color);
        }
    }
    return image;
}
/// Red depends on x, green on y; every pixel of a small image is distinct.
inline Image gradient(Size size, PixelFormat format = PixelFormat::RGBA) {
    Image image(size, format);
    for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
            setPixel(image, x, y,
                     {x * 255 / std::max(1, size.width - 1), y * 255 / std::max(1, size.height - 1),
                      64, 255});
        }
    }
    return image;
}

/// Polls until \p condition holds. \return false after five seconds.
template <typename Condition>
bool eventually(Condition condition) {
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    while (!condition()) {
        if (Clock::now() > deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;
}

/// Delivers one frame at start; further events are triggered by the test.
class FakeVideoCapture final : public IVideoCapture {
public:
    struct Control {
        std::optional<Error> startError;
        std::atomic<IFrameSink*> sink{nullptr};
        std::atomic<bool> stopped{false};
        VideoCaptureRequest request;
    };
    explicit FakeVideoCapture(std::shared_ptr<Control> control) : control_(std::move(control)) {}
    Result<VideoStreamInfo> start(const VideoCaptureRequest& request, IFrameSink& sink,
                                  std::stop_token) override {
        control_->request = request;
        if (control_->startError) {
            return *control_->startError;
        }
        const Image frame = solid({64, 48}, {10, 20, 30});
        sink.onFrame(frame.view());
        control_->sink = &sink;
        return VideoStreamInfo{frame.size()};
    }
    void stop() override { control_->stopped = true; }

private:
    std::shared_ptr<Control> control_;
};

/// Records what it is asked to write; the output file gets a marker.
class FakeWriter final : public IMediaWriter {
public:
    struct Control {
        std::optional<Error> openError;
        std::optional<Error> videoError; ///< Returned from the frame failAfter on.
        std::size_t failAfter = 0;
        std::optional<Error> audioError;
        std::optional<Error> finishError;
        std::chrono::milliseconds encodeTime{0};
        std::mutex mutex;
        std::vector<std::int64_t> indices;
        std::size_t repeated = 0;
        std::vector<float> audio;
        MediaWriterConfig config;
        std::atomic<bool> finished{false};
        std::atomic<std::uint64_t> bytes{0};
        std::uint64_t bytesPerFrame = 100;
        std::size_t frames() {
            const std::lock_guard lock(mutex);
            return indices.size();
        }
    };
    explicit FakeWriter(std::shared_ptr<Control> control) : control_(std::move(control)) {}
    Result<EncoderSelection> open(const MediaWriterConfig& config) override {
        control_->config = config;
        if (control_->openError) {
            return *control_->openError;
        }
        std::ofstream(config.path) << "video";
        return EncoderSelection{"fake", HardwareMode::SoftwareOnly, {}};
    }
    Status writeVideo(const FrameView* frame, std::int64_t index) override {
        std::this_thread::sleep_for(control_->encodeTime);
        const std::lock_guard lock(control_->mutex);
        if (control_->videoError && control_->indices.size() >= control_->failAfter) {
            return *control_->videoError;
        }
        control_->indices.push_back(index);
        control_->repeated += frame == nullptr ? 1U : 0U;
        control_->bytes += control_->bytesPerFrame;
        return {};
    }
    Status writeAudio(std::span<const float> samples) override {
        const std::lock_guard lock(control_->mutex);
        if (control_->audioError) {
            return *control_->audioError;
        }
        control_->audio.insert(control_->audio.end(), samples.begin(), samples.end());
        return {};
    }
    Status finish() override {
        control_->finished = true;
        return control_->finishError ? Status(*control_->finishError) : Status();
    }
    std::uint64_t bytesWritten() const override { return control_->bytes; }

private:
    std::shared_ptr<Control> control_;
};

/// Audio source that delivers a constant signal in 10 ms blocks.
class FakeAudioBackend final : public IAudioBackend {
public:
    float level = 0.25F;
    std::optional<Error> startError;
    std::atomic<bool> loseSource{false};
    std::vector<AudioSource> started;

    Result<std::string> serverDescription() override { return std::string("fake"); }
    Result<std::vector<AudioSource>> sources() override {
        return std::vector<AudioSource>{
            {AudioSourceKind::Microphone, "mic", "Test microphone", 0},
            {AudioSourceKind::SystemOutput, "out.monitor", "Test speakers", 0},
            {AudioSourceKind::Application, "stream:7", "Test player", 7}};
    }
    std::unique_ptr<IAudioCapture> createCapture() override {
        return std::make_unique<Capture>(*this);
    }

private:
    class Capture final : public IAudioCapture {
    public:
        explicit Capture(FakeAudioBackend& owner) : owner_(owner) {}
        ~Capture() override { Capture::stop(); }
        Status start(const AudioSource& source, const AudioFormat& format,
                     IAudioSink& sink) override {
            if (owner_.startError) {
                return *owner_.startError;
            }
            owner_.started.push_back(source);
            thread_ = std::jthread([this, format, &sink](const std::stop_token& stop) {
                const std::vector<float> block(
                    static_cast<std::size_t>(format.sampleRate / 100 * format.channels),
                    owner_.level);
                auto next = Clock::now();
                while (!stop.stop_requested()) {
                    if (owner_.loseSource) {
                        sink.onSourceLost(Error(ErrorCode::AudioDeviceLost, "unplugged"));
                        return;
                    }
                    next += std::chrono::milliseconds(10);
                    std::this_thread::sleep_until(next);
                    sink.onSamples(block);
                }
            });
            return {};
        }
        void stop() override { thread_ = {}; }

    private:
        FakeAudioBackend& owner_;
        std::jthread thread_;
    };
};

} // namespace lcs::test
