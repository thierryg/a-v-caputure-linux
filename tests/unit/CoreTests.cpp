// SPDX-License-Identifier: MIT
#include "TestSupport.h"
#include "core/Handle.h"
#include "core/Logger.h"
#include "core/ProjectInfo.h"

#include <fcntl.h>
#include <set>

namespace lcs {
namespace {

TEST(Error, DescribesCategoryAndMessage) {
    const Error error(ErrorCode::PermissionDenied, "no access");
    EXPECT_EQ(error.category(), ErrorCategory::Permission);
    EXPECT_NE(error.describe().find("no access"), std::string::npos);
    EXPECT_GT(error.describe().size(), error.message().size());
}

TEST(Error, EveryCodeHasATextAndACategory) {
    std::set<std::string> texts;
    for (int i = 0; i <= static_cast<int>(ErrorCode::Internal); ++i) {
        const auto code = static_cast<ErrorCode>(i);
        EXPECT_FALSE(toString(categoryOf(code)).empty());
        EXPECT_TRUE(texts.insert(Error(code, "").describe()).second)
            << "duplicate text for code " << i;
    }
}

TEST(Result, HoldsValueOrError) {
    Result<std::string> good = std::string("abc");
    ASSERT_TRUE(good.ok());
    EXPECT_EQ(*good, "abc");
    EXPECT_EQ(good->size(), 3U);
    const Result<std::string> bad = Error(ErrorCode::Timeout, "late");
    ASSERT_FALSE(bad);
    EXPECT_EQ(bad.error().code(), ErrorCode::Timeout);
}

TEST(Result, MovesMoveOnlyValuesOut) {
    Result<std::unique_ptr<int>> result = std::make_unique<int>(7);
    const std::unique_ptr<int> value = std::move(result).value();
    EXPECT_EQ(*value, 7);
}

TEST(Result, StatusDefaultsToSuccess) {
    EXPECT_TRUE(Status().ok());
    const Status failed = Error(ErrorCode::Internal, "x");
    EXPECT_FALSE(failed);
    EXPECT_EQ(failed.error().message(), "x");
}

TEST(UniqueFd, ClosesOnDestructionAndTransfersOwnership) {
    int raw = -1;
    {
        UniqueFd first(::open("/dev/null", O_RDONLY | O_CLOEXEC));
        raw = first.get();
        ASSERT_TRUE(first.valid());
        const UniqueFd second = std::move(first);
        EXPECT_FALSE(first.valid()); // NOLINT(bugprone-use-after-move)
        EXPECT_EQ(second.get(), raw);
        EXPECT_NE(::fcntl(raw, F_GETFD), -1);
    }
    EXPECT_EQ(::fcntl(raw, F_GETFD), -1);
}

TEST(UniqueFd, ReleaseKeepsTheDescriptorOpen) {
    UniqueFd fd(::open("/dev/null", O_RDONLY | O_CLOEXEC));
    const int raw = fd.release();
    EXPECT_FALSE(fd.valid());
    EXPECT_EQ(::close(raw), 0);
}

TEST(Logger, ParsesLevelsCaseInsensitively) {
    for (const auto level :
         {LogLevel::Error, LogLevel::Warning, LogLevel::Info, LogLevel::Debug, LogLevel::Trace}) {
        EXPECT_EQ(parseLogLevel(toString(level)), level);
    }
    EXPECT_EQ(parseLogLevel("debug"), LogLevel::Debug);
    EXPECT_FALSE(parseLogLevel("loud"));
}

TEST(Logger, FiltersByLevelAndKeepsRecentRecords) {
    auto& logger = Logger::instance();
    const auto previous = logger.level();
    logger.setLevel(LogLevel::Info);
    std::vector<LogRecord> seen;
    const int id = logger.addSink([&seen](const LogRecord& record) { seen.push_back(record); });
    logInfo("test", "visible", {{"key", "value"}});
    logDebug("test", "hidden");
    logger.removeSink(id);
    logInfo("test", "after removal");
    logger.setLevel(previous);
    ASSERT_EQ(seen.size(), 1U);
    EXPECT_EQ(seen[0].message, "visible");
    const std::string line = seen[0].format();
    for (const char* part : {"INFO", "[test]", "visible", "key=\"value\""}) {
        EXPECT_NE(line.find(part), std::string::npos) << line;
    }
    EXPECT_EQ(logger.recent().back().message, "after removal");
}

TEST(Logger, EscapesLineBreaksSoThatRecordsCannotBeForged) {
    LogRecord record;
    record.component = "test";
    record.message = "message";
    record.fields = {{"title", "a\nERROR forged"}};
    EXPECT_EQ(record.format().find('\n'), std::string::npos);
}

TEST(Logger, RingIsBounded) {
    for (int i = 0; i < 5000; ++i) {
        logWarning("test", std::to_string(i));
    }
    const auto recent = Logger::instance().recent();
    EXPECT_LT(recent.size(), 5000U);
    EXPECT_EQ(recent.back().message, "4999");
    EXPECT_EQ(std::stoi(recent.front().message), 5000 - static_cast<int>(recent.size()));
}

TEST(Logger, WritesToAFile) {
    const test::TempDir dir;
    auto& logger = Logger::instance();
    const int id = logger.addSink(Logger::fileSink((dir / "app.log").string()));
    logError("test", Error(ErrorCode::Timeout, "to the file"));
    logger.removeSink(id);
    EXPECT_NE(test::readFile(dir / "app.log").find("to the file"), std::string::npos);
}

TEST(ProjectInfo, IsConfigured) {
    EXPECT_STREQ(project::kExecutable, "linux-capture-studio");
    EXPECT_STREQ(project::kApplicationId, "org.linuxcapture.Studio");
    EXPECT_NE(std::string(project::kVersion).find('.'), std::string::npos);
}

} // namespace
} // namespace lcs
