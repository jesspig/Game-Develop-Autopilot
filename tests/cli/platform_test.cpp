#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#ifdef _WIN32
#include "platform/win32_util.hpp"
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "platform/platform.hpp"

namespace {

using namespace gda::cli::platform;

std::string temp_root() {
  std::string configured;
  if (env_get_non_empty("GDA_TEST_TMPDIR", configured)) return path_normalize(configured);
  std::string current;
  std::string error;
  if (!fs_current_directory(current, error)) return std::string(".");
  return path_normalize(path_join(current, "gda_test_tmp"));
}

std::string temp_name(const char* prefix) {
  return std::string(prefix) + std::to_string(clock_now_millis());
}

std::string platform_source_path(const char* name) {
  const std::string self(__FILE__);
  const std::string root = path_parent(path_parent(path_parent(self)));
  return path_join(path_join(root, "src"), path_join("cli", path_join("platform", name)));
}

std::size_t count_occurrences(const std::string& text, const std::string& needle) {
  std::size_t count = 0;
  std::size_t position = 0;
  while ((position = text.find(needle, position)) != std::string::npos) {
    ++count;
    position += needle.size();
  }
  return count;
}

}  // namespace

TEST(PlatformClock, FormatsEpochAndLeapDay) {
  EXPECT_EQ(clock_format_iso_millis(0), "1970-01-01T00:00:00.000Z");
  EXPECT_EQ(clock_format_iso_millis(1709164800123LL), "2024-02-29T00:00:00.123Z");
  EXPECT_EQ(clock_format_iso_millis(-1), "1969-12-31T23:59:59.999Z");
}

TEST(PlatformClock, ParsesRoundTrip) {
  const std::int64_t values[] = {0, 1709164800123LL, 1893456000000LL, -86400001LL};
  for (const std::int64_t value : values) {
    const std::string text = clock_format_iso_millis(value);
    std::int64_t parsed = 0;
    ASSERT_TRUE(clock_parse_iso_millis(text, parsed)) << text;
    EXPECT_EQ(parsed, value) << text;
  }
}

TEST(PlatformClock, RejectsMalformedInput) {
  std::int64_t parsed = 0;
  EXPECT_FALSE(clock_parse_iso_millis("", parsed));
  EXPECT_FALSE(clock_parse_iso_millis("2024-13-01T00:00:00.000Z", parsed));
  EXPECT_FALSE(clock_parse_iso_millis("2024-02-29", parsed));
  EXPECT_FALSE(clock_parse_iso_millis("2024-02-29T00:00:00.000Z extra", parsed));
}

TEST(PlatformPath, JoinAndNormalize) {
  const std::string separator(1, path_separator());
  EXPECT_EQ(path_join("a", "b"), "a" + separator + "b");
  EXPECT_EQ(path_join("a" + separator, "b"), "a" + separator + "b");
  EXPECT_EQ(path_join("", "b"), "b");
  EXPECT_EQ(path_join("a", ""), "a");
  EXPECT_EQ(path_normalize("a" + separator + "." + separator + "b"), "a" + separator + "b");
  EXPECT_EQ(path_filename(path_join("a", "b.txt")), "b.txt");
  EXPECT_EQ(path_extension(path_join("a", "b.txt")), ".txt");
  EXPECT_EQ(path_extension(path_join("a", "b")), "");
  EXPECT_FALSE(path_is_absolute("a"));
}

TEST(PlatformPath, KeyIsCaseFoldedOnWindowsOnly) {
  const std::string upper = path_normalize("A" + std::string(1, path_separator()) + "B");
  const std::string key = path_key("A" + std::string(1, path_separator()) + "B");
  if (path_separator() == '\\') {
    EXPECT_EQ(key, "a\\b");
  } else {
    EXPECT_EQ(key, upper);
  }
}

TEST(PlatformEnv, RoundTripsAndDistinguishesEmpty) {
  ASSERT_TRUE(env_set("GDA_CLI_PLATFORM_TEST", "value"));
  std::string value;
  EXPECT_TRUE(env_get("GDA_CLI_PLATFORM_TEST", value));
  EXPECT_EQ(value, "value");
  EXPECT_TRUE(env_get_non_empty("GDA_CLI_PLATFORM_TEST", value));
  ASSERT_TRUE(env_set("GDA_CLI_PLATFORM_TEST", ""));
  EXPECT_TRUE(env_get("GDA_CLI_PLATFORM_TEST", value));
  EXPECT_TRUE(value.empty());
  EXPECT_FALSE(env_get_non_empty("GDA_CLI_PLATFORM_TEST", value));
  EXPECT_FALSE(env_get("GDA_CLI_PLATFORM_NO_SUCH_NAME", value));
}

TEST(PlatformFs, HandlesUnicodePathsAndBinaryBytes) {
  const std::string base = path_join(temp_root(), temp_name("gda-cli-platform-"));
  std::string error;
  ASSERT_TRUE(fs_make_directories(base, error)) << error;
  const std::string directory = path_join(base, "中文 目录");
  ASSERT_TRUE(fs_make_directories(directory, error)) << error;
  ASSERT_TRUE(fs_is_directory(directory));

  const std::string payload = std::string("line1\r\nline2\n\0tail", 19);
  const std::string file = path_join(directory, "结果 文件.bin");
  ASSERT_TRUE(fs_write_file(file, payload, error)) << error;
  EXPECT_TRUE(fs_exists(file));
  std::string read_back;
  ASSERT_TRUE(fs_read_file(file, read_back, error)) << error;
  EXPECT_EQ(read_back, payload);

  std::vector<std::string> entries;
  ASSERT_TRUE(fs_list_directory(directory, entries, error)) << error;
  ASSERT_EQ(entries.size(), 1u);
  EXPECT_EQ(entries[0], "结果 文件.bin");

  const std::string renamed = path_join(directory, "renamed.bin");
  ASSERT_TRUE(fs_rename(file, renamed, error)) << error;
  EXPECT_FALSE(fs_exists(file));
  EXPECT_TRUE(fs_exists(renamed));

  ASSERT_TRUE(fs_remove_tree(base, error)) << error;
  EXPECT_FALSE(fs_exists(base));
}

TEST(PlatformFs, WritesDeepNestedPath) {
  std::string error;
  const std::string base = path_join(temp_root(), temp_name("gda-cli-deep-"));
  std::string deep = base;
  for (int index = 0; index < 8; ++index) deep = path_join(deep, "segment" + std::to_string(index));
  ASSERT_TRUE(fs_make_directories(deep, error)) << error;
  ASSERT_TRUE(fs_is_directory(deep));
  ASSERT_TRUE(fs_remove_tree(base, error)) << error;
}

TEST(PlatformPosixContract, GuardsDirectoryPermissionsDescriptorsAndSleep) {
  std::string source;
  std::string error;
  ASSERT_TRUE(fs_read_file(platform_source_path("platform_posix.cpp"), source, error)) << error;
  EXPECT_NE(source.find("result.back() != '/'"), std::string::npos);
  EXPECT_NE(source.find("parent traversal is not allowed"), std::string::npos);
  EXPECT_NE(source.find("errno != EEXIST || !fs_is_directory(current)"), std::string::npos);
  EXPECT_GE(count_occurrences(source, "0600"), 2u);
  EXPECT_GE(count_occurrences(source, "O_CLOEXEC"), 3u);
  EXPECT_NE(source.find("::unlink(target.c_str())"), std::string::npos);
  EXPECT_NE(source.find("nanosleep(&request, &remaining)"), std::string::npos);
  EXPECT_NE(source.find("clock_monotonic_millis() + millis"), std::string::npos);
}

#ifndef _WIN32
TEST(PlatformPath, PosixJoinRootDoesNotDoubleSeparator) {
  EXPECT_EQ(path_join("/", "tmp"), "/tmp");
}

TEST(PlatformFs, PosixMakeDirectoriesRejectsParentTraversal) {
  const std::string base = path_join(temp_root(), temp_name("gda-cli-traversal-"));
  std::string error;
  ASSERT_TRUE(fs_make_directories(base, error)) << error;
  EXPECT_FALSE(fs_make_directories(base + "/nonexistent/../child", error));
  EXPECT_FALSE(fs_exists(path_join(base, "child")));
  EXPECT_FALSE(fs_exists(path_join(base, "nonexistent")));
  ASSERT_TRUE(fs_remove_tree(base, error)) << error;
}

TEST(PlatformFs, PosixMakeDirectoriesRejectsFileComponent) {
  const std::string base = path_join(temp_root(), temp_name("gda-cli-component-"));
  std::string error;
  ASSERT_TRUE(fs_make_directories(base, error)) << error;
  const std::string file = path_join(base, "plain-file");
  ASSERT_TRUE(fs_write_file(file, "x", error)) << error;
  EXPECT_FALSE(fs_make_directories(path_join(file, "child"), error));
  EXPECT_FALSE(error.empty());
  ASSERT_TRUE(fs_remove_tree(base, error)) << error;
}

TEST(PlatformFs, PosixCreatesOwnerOnlyFiles) {
  const std::string base = path_join(temp_root(), temp_name("gda-cli-mode-"));
  std::string error;
  ASSERT_TRUE(fs_make_directories(base, error)) << error;
  const mode_t previous = ::umask(0022);
  const std::string written = path_join(base, "written");
  const std::string exclusive = path_join(base, "exclusive");
  ASSERT_TRUE(fs_write_file(written, "x", error)) << error;
  ASSERT_EQ(fs_create_exclusive(exclusive, "x", error), FileCreateResult::Created) << error;
  ::umask(previous);
  struct stat info {};
  ASSERT_EQ(::stat(written.c_str(), &info), 0);
  EXPECT_EQ(info.st_mode & 0777, 0600);
  ASSERT_EQ(::stat(exclusive.c_str(), &info), 0);
  EXPECT_EQ(info.st_mode & 0777, 0600);
  ASSERT_TRUE(fs_remove_tree(base, error)) << error;
}
#endif

TEST(PlatformInterrupt, ExposesExitCode130) { EXPECT_EQ(interrupt_exit_code(), 130); }

TEST(PlatformInterrupt, TracksAndClearsRequest) {
  clear_interrupted();
  EXPECT_FALSE(interrupted());
  request_interrupt();
  EXPECT_TRUE(interrupted());
  clear_interrupted();
  EXPECT_FALSE(interrupted());
}

TEST(PlatformInterrupt, InstallIsIdempotent) {
  install_interrupt_handler();
  install_interrupt_handler();
  clear_interrupted();
  EXPECT_FALSE(interrupted());
}

TEST(PlatformArguments, ReturnsTheProcessCommandLine) {
  const std::vector<std::string> args = command_line_arguments(0, nullptr);
  for (const std::string& token : args) {
    EXPECT_FALSE(token.empty());
    EXPECT_LT(token.size(), 4096u);
  }
}

#ifdef _WIN32
TEST(PlatformPath, JoinRootDoesNotDuplicateSeparator) {
  EXPECT_EQ(path_join("\\", "tmp"), "\\tmp");
  EXPECT_EQ(path_join("\\\\", "tmp"), "\\\\tmp");
  EXPECT_EQ(path_join("C:\\", "tmp"), "C:\\tmp");
}

TEST(PlatformFs, MakeDirectoriesSkipsUncRoot) {
  std::string error;
  EXPECT_TRUE(fs_make_directories("\\\\server\\share", error)) << error;
  EXPECT_TRUE(error.empty());
}

TEST(PlatformEnv, TempDirectoryIsValidUtf8) {
  std::string original_tmp;
  std::string original_temp;
  const bool had_tmp = env_get("TMP", original_tmp);
  const bool had_temp = env_get("TEMP", original_temp);
  const std::string unicode = path_join(temp_root(), "中文 temp");
  std::string error;
  ASSERT_TRUE(fs_make_directories(unicode, error)) << error;
  ASSERT_TRUE(env_set("TMP", unicode));
  ASSERT_TRUE(env_set("TEMP", unicode));
  const std::string reported = temp_directory();
  if (had_tmp) {
    EXPECT_TRUE(env_set("TMP", original_tmp));
  }
  if (had_temp) {
    EXPECT_TRUE(env_set("TEMP", original_temp));
  }
  EXPECT_EQ(reported, unicode + "\\");
  EXPECT_TRUE(fs_is_directory(reported));
  fs_remove_tree(unicode, error);
}

TEST(PlatformWin32Util, RoundTripsUtf8AndWide) {
  const std::string text = "中文路径\\测试 \xF0\x9F\x8E\x89";
  EXPECT_EQ(wide_to_utf8(utf8_to_wide(text)), text);
  EXPECT_TRUE(utf8_to_wide(std::string()).empty());
  EXPECT_TRUE(wide_to_utf8(std::wstring()).empty());
}

TEST(PlatformWin32Contract, GuardsEncodingUncAndWriteProgress) {
  std::string platform_source;
  std::string util_source;
  std::string error;
  ASSERT_TRUE(fs_read_file(platform_source_path("platform_win32.cpp"), platform_source, error)) << error;
  ASSERT_TRUE(fs_read_file(platform_source_path("win32_util.hpp"), util_source, error)) << error;
  EXPECT_NE(platform_source.find("GetTempPathW"), std::string::npos);
  EXPECT_EQ(platform_source.find("GetTempPathA"), std::string::npos);
  EXPECT_GE(count_occurrences(platform_source, "written == 0"), 2u);
  EXPECT_NE(platform_source.find("normalized[0] == '\\\\'"), std::string::npos);
  EXPECT_GE(count_occurrences(util_source, "INT_MAX"), 2u);
  EXPECT_GE(count_occurrences(util_source, "converted <= 0"), 2u);
}
#endif

TEST(PlatformClock, RejectsImpossibleCalendarDatesAndLeapSeconds) {
  std::int64_t parsed = 0;
  EXPECT_FALSE(clock_parse_iso_millis("2023-02-30T00:00:00.000Z", parsed));
  EXPECT_FALSE(clock_parse_iso_millis("2023-04-31T00:00:00.000Z", parsed));
  EXPECT_FALSE(clock_parse_iso_millis("2024-02-29T23:59:60.000Z", parsed));
  EXPECT_TRUE(clock_parse_iso_millis("2024-02-29T23:59:59.999Z", parsed));
}

TEST(PlatformContract, PosixDirectoryErrorsBackupRollbackAndGenericEntropyHeader) {
  std::string posix;
  std::string random;
  std::string stdio;
  std::string error;
  ASSERT_TRUE(fs_read_file(platform_source_path("platform_posix.cpp"), posix, error)) << error;
  ASSERT_TRUE(fs_read_file(platform_source_path("random.cpp"), random, error)) << error;
  ASSERT_TRUE(fs_read_file(platform_source_path("stdio_windows.cpp"), stdio, error)) << error;
  EXPECT_NE(posix.find("if (!fs_remove_file(backup_path, remove_error))"), std::string::npos);
  EXPECT_NE(posix.find("if (created_backup)"), std::string::npos);
  EXPECT_NE(posix.find("read_error != 0"), std::string::npos);
  EXPECT_GE(count_occurrences(random, "#include <sys/random.h>"), 3u);
  EXPECT_NE(stdio.find("_isatty("), std::string::npos);
}
#ifndef _WIN32
TEST(PlatformFs, PosixBackupReplaceFailureLeavesNoBackup) {
  const std::string base = path_join(temp_root(), temp_name("gda-cli-backup-"));
  std::string error;
  ASSERT_TRUE(fs_make_directories(base, error)) << error;
  const std::string target = path_join(base, "target-dir");
  ASSERT_TRUE(fs_make_directories(target, error)) << error;
  const std::string from = path_join(base, "staged");
  ASSERT_TRUE(fs_write_file(from, "x", error)) << error;
  const std::string backup = path_join(base, "backup");
  EXPECT_FALSE(fs_replace_file_with_backup(from, target, backup, error));
  EXPECT_FALSE(fs_exists(backup));
  ASSERT_TRUE(fs_remove_tree(base, error)) << error;
}
#endif
#ifdef _WIN32
TEST(PlatformPath, DriveRootedSingleSeparatorIsAbsolute) {
  std::string current;
  std::string error;
  ASSERT_TRUE(fs_current_directory(current, error)) << error;
  ASSERT_GE(current.size(), 2u);
  EXPECT_TRUE(path_is_absolute("\\foo"));
  EXPECT_EQ(path_absolute("\\foo"), current.substr(0, 2) + "\\foo");
}

TEST(PlatformContract, Win32EnumerationEnvEntropySleepAndArguments) {
  std::string platform;
  std::string error;
  ASSERT_TRUE(fs_read_file(platform_source_path("platform_win32.cpp"), platform, error)) << error;
  EXPECT_NE(platform.find("ERROR_NO_MORE_FILES"), std::string::npos);
  EXPECT_NE(platform.find("LocalFree(wide_arguments)"), std::string::npos);
  EXPECT_NE(platform.find("MAXDWORD"), std::string::npos);
  EXPECT_NE(platform.find("capacity = written"), std::string::npos);
  EXPECT_NE(platform.find("kEmptyEnvSentinel"), std::string::npos);
}
#endif
