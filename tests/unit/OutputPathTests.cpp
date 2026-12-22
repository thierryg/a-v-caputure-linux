// SPDX-License-Identifier: MIT
#include "TestSupport.h"
#include "application/OutputPolicy.h"
#include "domain/OutputPath.h"
#include <fcntl.h>
#include <fstream>

#include <sys/stat.h>

namespace lcs {
namespace {

using namespace test;
namespace fs = std::filesystem;

FilenameContext context() {
    std::tm tm{};
    tm.tm_year = 126;
    tm.tm_mon = 0;
    tm.tm_mday = 2;
    tm.tm_hour = 3;
    tm.tm_min = 4;
    tm.tm_sec = 5;
    tm.tm_isdst = -1;
    return {std::chrono::system_clock::from_time_t(std::mktime(&tm)) + std::chrono::milliseconds(7),
            "region", "firefox", 3};
}

TEST(ExpandFilename, ReplacesPlaceholders) {
    EXPECT_EQ(expandFilename("{date}_{time}.{ms}-{target}-{app}-{n}", context()),
              "2026-01-02_03-04-05.007-region-firefox-3");
    EXPECT_EQ(expandFilename("plain", context()), "plain");
    EXPECT_EQ(expandFilename("open{date", context()), "open{date");
}

TEST(ExpandFilename, CannotEscapeTheDirectory) {
    auto c = context();
    c.application = "../../etc/passwd";
    EXPECT_EQ(expandFilename("{app}", c).find('/'), std::string::npos);
    EXPECT_NE(expandFilename("{app}", c).front(), '.');
    EXPECT_EQ(expandFilename("a\nb\x7f", c), "a_b_");
    EXPECT_EQ(expandFilename("...", c), "capture");
    c.application.clear();
    EXPECT_EQ(expandFilename("{app}", c), "capture");
}

TEST(ExpandFilename, TruncatesAtACharacterBoundary) {
    auto c = context();
    c.application.clear();
    for (int i = 0; i < 200; ++i)
        c.application += "é";
    const std::string name = expandFilename("x{app}", c);
    EXPECT_LE(name.size(), 200U);
    EXPECT_EQ(name.size() % 2, 1U) << "one ASCII byte plus complete two-byte characters";
}

TEST(FilenamePattern, Validation) {
    EXPECT_TRUE(validateFilenamePattern("Capture_{date}_{time}"));
    EXPECT_FALSE(validateFilenamePattern(""));
    EXPECT_FALSE(validateFilenamePattern("{unknown}"));
    EXPECT_FALSE(validateFilenamePattern("{unknown}{date}"));
}

TEST(ExpandUserPath, HandlesTildeAndVariables) {
    const ScopedEnv home("HOME", "/home/test");
    const ScopedEnv custom("LCS_DIR", "/data");
    EXPECT_EQ(expandUserPath("~"), "/home/test");
    EXPECT_EQ(expandUserPath("~/Video/capture"), "/home/test/Video/capture");
    EXPECT_EQ(expandUserPath("$LCS_DIR/x"), "/data/x");
    EXPECT_EQ(expandUserPath("$HOME/a/../b"), "/home/test/b");
    EXPECT_EQ(expandUserPath("/a~b"), "/a~b");
    EXPECT_EQ(expandUserPath("~other/x"), "~other/x") << "other users are not resolved";
}

TEST(Snap, UsesTheRealHomeDirectory) {
    const ScopedEnv home("HOME", "/home/u/snap/linux-capture-studio/x1");
    const ScopedEnv real("SNAP_REAL_HOME", "/home/u");
    const ScopedEnv snap("SNAP", "/snap/linux-capture-studio/x1");
    {
        const ScopedEnv other("SNAP_NAME", "code");
        EXPECT_EQ(expandUserPath("~/a"), "/home/u/snap/linux-capture-studio/x1/a")
            << "variables inherited from another snap have no effect";
        EXPECT_TRUE(checkVisibleOutsideSnap("/tmp"));
    }
    const ScopedEnv name("SNAP_NAME", "linux-capture-studio");
    EXPECT_EQ(expandUserPath("~"), "/home/u");
    EXPECT_EQ(expandUserPath("$HOME/Videos"), "/home/u/Videos");
    EXPECT_EQ(leaveSnapHome("/home/u/snap/linux-capture-studio/x1/Pictures"), "/home/u/Pictures");
    EXPECT_EQ(leaveSnapHome("/home/u/snap/linux-capture-studio/x10/a"),
              "/home/u/snap/linux-capture-studio/x10/a");
    EXPECT_EQ(leaveSnapHome("/media/disk"), "/media/disk");
}

TEST(Snap, RefusesThePrivateTemporaryFolder) {
    const ScopedEnv snap("SNAP", "/snap/linux-capture-studio/x1");
    const ScopedEnv name("SNAP_NAME", "linux-capture-studio");
    EXPECT_TRUE(checkVisibleOutsideSnap("/home/u/Pictures"));
    EXPECT_TRUE(checkVisibleOutsideSnap("/tmpfiles"));
    EXPECT_FALSE(checkVisibleOutsideSnap("/tmp/a/b"));
    const auto refused = PendingFile::create("/tmp/lost.png");
    ASSERT_FALSE(refused);
    EXPECT_EQ(refused.error().code(), ErrorCode::InvalidDestination);
}

TEST(PrepareDirectory, CreatesParents) {
    const TempDir dir;
    EXPECT_TRUE(prepareDirectory(dir / "a/b/c", 0));
    EXPECT_TRUE(fs::is_directory(dir / "a/b/c"));
}

TEST(PrepareDirectory, ReportsWhyItFails) {
    const TempDir dir;
    EXPECT_EQ(prepareDirectory("relative", 0).error().code(), ErrorCode::InvalidDestination);
    writeFile(dir / "file", "");
    EXPECT_EQ(prepareDirectory(dir / "file", 0).error().code(), ErrorCode::InvalidDestination);
    EXPECT_EQ(prepareDirectory(dir.path(), UINT64_MAX).error().code(),
              ErrorCode::InsufficientDiskSpace);
}

TEST(PrepareDirectory, DetectsMissingPermission) {
    if (::geteuid() == 0) {
        GTEST_SKIP() << "root ignores permissions";
    }
    const TempDir dir;
    fs::create_directory(dir / "locked");
    fs::permissions(dir / "locked", fs::perms::owner_read | fs::perms::owner_exec);
    EXPECT_EQ(prepareDirectory(dir / "locked", 0).error().code(), ErrorCode::PermissionDenied);
    EXPECT_EQ(prepareDirectory(dir / "locked/sub", 0).error().code(), ErrorCode::PermissionDenied);
    fs::permissions(dir / "locked", fs::perms::owner_all);
}

TEST(UniquePath, AppendsACounter) {
    const TempDir dir;
    EXPECT_EQ(uniquePath(dir / "a.png"), dir / "a.png");
    writeFile(dir / "a.png", "");
    EXPECT_EQ(uniquePath(dir / "a.png"), dir / "a (2).png");
    writeFile(dir / "a (2).png", "");
    EXPECT_EQ(uniquePath(dir / "a.png"), dir / "a (3).png");
    fs::create_symlink("/nonexistent", dir / "b.png");
    EXPECT_EQ(uniquePath(dir / "b.png"), dir / "b (2).png") << "dangling links count as existing";
}

TEST(PendingFile, PublishesAtomically) {
    const TempDir dir;
    auto file = PendingFile::create(dir / "out.png");
    ASSERT_TRUE(file);
    EXPECT_EQ(file->temporaryPath().extension(), ".png");
    ASSERT_TRUE(file->write("hello", 5));
    EXPECT_FALSE(fs::exists(dir / "out.png"));
    ASSERT_TRUE(file->commit(false));
    EXPECT_EQ(readFile(dir / "out.png"), "hello");
    EXPECT_EQ(dir.fileCount(), 1U);
}

TEST(PendingFile, DiscardsWhenNotCommitted) {
    const TempDir dir;
    {
        auto file = PendingFile::create(dir / "out.png");
        ASSERT_TRUE(file);
        const PendingFile moved = std::move(*file);
        EXPECT_EQ(dir.fileCount(), 1U);
    }
    EXPECT_EQ(dir.fileCount(), 0U);
}

TEST(PendingFile, NeverReplacesWithoutAuthorization) {
    const TempDir dir;
    auto file = PendingFile::create(dir / "out.png");
    ASSERT_TRUE(file);
    ASSERT_TRUE(file->write("new", 3));
    writeFile(dir / "out.png", "old"); // Appears after the name was chosen.
    const Status refused = file->commit(false);
    ASSERT_FALSE(refused);
    EXPECT_EQ(refused.error().code(), ErrorCode::DestinationExists);
    EXPECT_EQ(readFile(dir / "out.png"), "old");
    EXPECT_TRUE(file->commit(true));
    EXPECT_EQ(readFile(dir / "out.png"), "new");
}

TEST(PendingFile, FollowsTheUmask) {
    const TempDir dir;
    const mode_t mask = ::umask(0);
    ::umask(mask);
    auto file = PendingFile::create(dir / "out");
    ASSERT_TRUE(file);
    ASSERT_TRUE(file->commit(false));
    struct stat info {};
    ASSERT_EQ(::stat((dir / "out").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 0777, 0666 & ~mask);
}

TEST(PendingFile, ReportsAnUnusableDirectory) {
    EXPECT_EQ(PendingFile::create("/nonexistent-lcs/x.png").error().code(),
              ErrorCode::InvalidDestination);
}

TEST(OutputPolicy, GeneratesUniqueNames) {
    const TempDir dir;
    OutputPolicy policy{dir / "sub", "{target}", 0, {}, false};
    EXPECT_EQ(*policy.resolve(context(), "png"), dir / "sub/region.png");
    writeFile(dir / "sub/region.png", "");
    EXPECT_EQ(*policy.resolve(context(), "png"), dir / "sub/region (2).png");
    policy.overwrite = true;
    EXPECT_FALSE(policy.mayOverwrite()) << "generated names never overwrite";
}

TEST(OutputPolicy, HonorsAnExplicitPath) {
    const TempDir dir;
    OutputPolicy policy{"/unused", "x", 0, dir / "new/a.png", false};
    EXPECT_EQ(*policy.resolve(context(), "png"), dir / "new/a.png");
    writeFile(dir / "new/a.png", "");
    EXPECT_EQ(policy.resolve(context(), "png").error().code(), ErrorCode::DestinationExists);
    policy.overwrite = true;
    EXPECT_TRUE(policy.resolve(context(), "png"));
    EXPECT_TRUE(policy.mayOverwrite());
    policy.explicitPath = dir / "new";
    EXPECT_EQ(policy.resolve(context(), "png").error().code(), ErrorCode::InvalidDestination);
}

TEST(OutputPolicy, RejectsABadPattern) {
    const TempDir dir;
    EXPECT_FALSE((OutputPolicy{dir.path(), "{nope}", 0, {}, false}).resolve(context(), "png"));
}

TEST(PersistentStorage, RefusesMemoryOnlyFoldersInsideASandbox) {
    const TempDir dir;
    const auto marker = dir / "flatpak-info";
    const UniqueFd memory(::open("/dev/shm", O_TMPFILE | O_RDWR | O_CLOEXEC, 0600));
    if (!memory.valid()) {
        GTEST_SKIP() << "/dev/shm is not a writable tmpfs";
    }
    EXPECT_TRUE(checkPersistentStorage(memory.get(), "/x", marker)) << "not in a sandbox";
    std::ofstream(marker) << "[Application]\n";
    const auto refused = checkPersistentStorage(memory.get(), "/home/u/Desktop", marker);
    ASSERT_FALSE(refused);
    EXPECT_EQ(refused.error().code(), ErrorCode::InvalidDestination);
    EXPECT_NE(refused.error().message().find("/home/u/Desktop"), std::string::npos);
    const UniqueFd shared(::open("/proc/self/exe", O_RDONLY | O_CLOEXEC));
    EXPECT_TRUE(checkPersistentStorage(shared.get(), "/x", marker)) << "a real file system";
}

} // namespace
} // namespace lcs
