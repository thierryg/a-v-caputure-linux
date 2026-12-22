// SPDX-License-Identifier: MIT
#include "TestSupport.h"
#include "audio/AudioServer.h"

namespace lcs {
namespace {

using namespace test;

/// Backend whose server can appear and disappear.
class SwitchableBackend final : public IAudioBackend {
public:
    SwitchableBackend(std::string name, std::shared_ptr<bool> up)
        : name_(std::move(name)), up_(std::move(up)) {}
    Result<std::string> serverDescription() override {
        if (*up_)
            return name_;
        return Error(ErrorCode::AudioUnavailable, name_ + " is down");
    }
    Result<std::vector<AudioSource>> sources() override {
        return std::vector<AudioSource>{{AudioSourceKind::Microphone, name_, name_, 0}};
    }
    std::unique_ptr<IAudioCapture> createCapture() override {
        return FakeAudioBackend().createCapture();
    }

private:
    std::string name_;
    std::shared_ptr<bool> up_;
};

struct AudioServers : testing::Test {
    std::shared_ptr<bool> pulse = std::make_shared<bool>(true);
    std::shared_ptr<bool> pipewire = std::make_shared<bool>(true);
    std::vector<AudioServerFactory> factories{
        {AudioServer::PulseAudio,
         [this] { return std::make_unique<SwitchableBackend>("P", pulse); }},
        {AudioServer::PipeWire,
         [this] { return std::make_unique<SwitchableBackend>("W", pipewire); }},
        {AudioServer::Jack, nullptr}};
};

TEST_F(AudioServers, AutomaticUsesTheFirstReachableServer) {
    const auto backend = selectAudioBackend(AudioServer::Automatic, factories);
    EXPECT_EQ(*backend->serverDescription(), "P");
    *pulse = false;
    EXPECT_EQ(*backend->serverDescription(), "W") << "a change is noticed without a restart";
    EXPECT_EQ(backend->sources()->front().id, "W");
    *pulse = true;
    EXPECT_EQ(*backend->serverDescription(), "P");
}

TEST_F(AudioServers, AutomaticExplainsWhyNothingWorks) {
    *pulse = *pipewire = false;
    const auto backend = selectAudioBackend(AudioServer::Automatic, factories);
    const auto sources = backend->sources();
    ASSERT_FALSE(sources);
    EXPECT_NE(sources.error().message().find("P is down"), std::string::npos);
    EXPECT_NE(sources.error().message().find("W is down"), std::string::npos);
}

TEST_F(AudioServers, AnExplicitChoiceNeverFallsBack) {
    *pipewire = false;
    EXPECT_FALSE(selectAudioBackend(AudioServer::PipeWire, factories)->serverDescription());
}

TEST_F(AudioServers, AMissingBackendIsReportedNotNull) {
    for (const auto server : {AudioServer::Jack, AudioServer::Alsa}) {
        const auto backend = selectAudioBackend(server, factories);
        ASSERT_NE(backend, nullptr);
        EXPECT_EQ(backend->serverDescription().error().code(), ErrorCode::UnsupportedFeature);
        EXPECT_FALSE(backend->sources());
        EXPECT_NE(backend->createCapture(), nullptr);
    }
}

TEST_F(AudioServers, EveryServerHasAFactoryEntry) {
    EXPECT_EQ(audioServerFactories().size(), allValues<AudioServer>().size() - 1);
}

} // namespace
} // namespace lcs
