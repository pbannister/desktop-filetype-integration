#include "test_harness.h"
#include "util/process.h"
#include "util/text.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace filetype;

int main() {
    const std::string s_directory = filetype_test::make_temp_directory("filetype-process-test");
    EXPECT_FALSE(s_directory.empty());
    EXPECT_EQ(0, ::mkdir((s_directory + "/fakedir").c_str(), 0755));
    EXPECT_TRUE(util::write_text_atomic(s_directory + "/realbin", "#!/bin/sh\n", 0755));
    const char *p_old_path = std::getenv("PATH");
    const std::string s_old_path = (nullptr == p_old_path) ? "" : p_old_path;
    ::setenv("PATH", s_directory.c_str(), 1);
    EXPECT_TRUE(util::find_in_path("fakedir").empty());
    EXPECT_EQ(s_directory + "/realbin", util::find_in_path("realbin"));
    if (s_old_path.empty()) {
        ::unsetenv("PATH");
    } else {
        ::setenv("PATH", s_old_path.c_str(), 1);
    }
    long long i_pid = 0;
    std::string s_error;
    EXPECT_FALSE(util::spawn_detached({}, i_pid, s_error));
    EXPECT_FALSE(s_error.empty());

    EXPECT_TRUE(util::spawn_detached({"/bin/sh", "-c", "exit 0"}, i_pid, s_error));
    EXPECT_TRUE(0 < i_pid);
    long long i_missing_pid = 0;
    std::string s_missing_error;
    EXPECT_FALSE(util::spawn_detached({"/nonexistent/filetype-test-program"}, i_missing_pid,
                                      s_missing_error));
    EXPECT_EQ(0LL, i_missing_pid);
    EXPECT_CONTAINS(s_missing_error, "cannot execute");
    errno = 0;
    int i_wait_status = 0;
    const int i_wait =
        static_cast<int>(::waitpid(static_cast<pid_t>(i_pid), &i_wait_status, WNOHANG));
    const int i_wait_error = errno;
    EXPECT_EQ(-1, i_wait);
    EXPECT_EQ(ECHILD, i_wait_error);

    const util::command_result_o o_output =
        util::run_command({"/bin/sh", "-c", "printf out; printf err >&2"});
    EXPECT_TRUE(o_output.b_started);
    EXPECT_EQ(0, o_output.i_status);
    EXPECT_EQ(std::string("out"), o_output.s_output);
    EXPECT_EQ(std::string("err"), o_output.s_error);
    const util::command_result_o o_missing =
        util::run_command({"/nonexistent/filetype-test-program"});
    EXPECT_TRUE(o_missing.b_started);
    EXPECT_EQ(127, o_missing.i_status);
    EXPECT_CONTAINS(o_missing.s_error, "cannot execute /nonexistent/filetype-test-program");
    const util::command_result_o o_large =
        util::run_command({"/bin/sh", "-c", "head -c 17000000 /dev/zero; printf tail >&2"});
    EXPECT_TRUE(o_large.b_started);
    EXPECT_EQ(0, o_large.i_status);
    EXPECT_EQ(util::command_output_limit_bytes, o_large.s_output.size());
    EXPECT_TRUE(o_large.b_output_truncated);
    EXPECT_EQ(std::string("tail"), o_large.s_error);
    EXPECT_FALSE(o_output.b_output_truncated);
    const util::command_result_o o_timed_out =
        util::run_command({"/bin/sh", "-c", "exec sleep 5"}, {}, 1);
    EXPECT_TRUE(o_timed_out.b_started);
    EXPECT_TRUE(o_timed_out.b_timed_out);
    EXPECT_EQ(124, o_timed_out.i_status);
    EXPECT_FALSE(o_output.b_timed_out);
    const auto o_closed_started = std::chrono::steady_clock::now();
    const util::command_result_o o_closed = util::run_command(
        {"/bin/sh", "-c", "exec >/dev/null 2>&1; exec sleep 5"}, {}, 1);
    EXPECT_TRUE(o_closed.b_timed_out);
    EXPECT_EQ(124, o_closed.i_status);
    EXPECT_TRUE(std::chrono::steady_clock::now() - o_closed_started < std::chrono::seconds(4));
    const util::command_result_o o_closed_exit = util::run_command(
        {"/bin/sh", "-c", "exec >/dev/null 2>&1; sleep 0.2; exit 3"}, {}, 5);
    EXPECT_FALSE(o_closed_exit.b_timed_out);
    EXPECT_EQ(3, o_closed_exit.i_status);
    const util::command_result_o o_marker = util::run_command(
        {"/bin/sh", "-c", "printf %s \"$FILETYPE_TEST_MARKER\""}, {{"FILETYPE_TEST_MARKER", "marked"}});
    EXPECT_TRUE(o_marker.b_started);
    EXPECT_EQ(std::string("marked"), o_marker.s_output);
    EXPECT_TRUE(nullptr == std::getenv("FILETYPE_TEST_MARKER"));
    const util::command_result_o o_bare =
        util::run_command({"realbin"}, {{"PATH", s_directory}});
    EXPECT_TRUE(o_bare.b_started);
    EXPECT_EQ(0, o_bare.i_status);
    // Children started at the same time must not inherit each other's pipes.
    const std::vector<std::string> o_list_descriptors = {
        "/bin/sh", "-c", "for f in /proc/$$/fd/*; do readlink \"$f\"; done | grep -c pipe:"};
    const std::string s_descriptors_alone = util::run_command(o_list_descriptors).s_output;
    std::atomic<int> i_descriptor_leaks{0};
    std::vector<std::thread> o_threads;
    for (int i_thread = 0; i_thread < 8; ++i_thread) {
        o_threads.emplace_back([&]() {
            for (int i_run = 0; i_run < 25; ++i_run) {
                if (util::run_command(o_list_descriptors).s_output != s_descriptors_alone) {
                    ++i_descriptor_leaks;
                }
            }
        });
    }
    for (std::thread &o_thread : o_threads) {
        o_thread.join();
    }
    EXPECT_EQ(0, i_descriptor_leaks.load());
    // Descriptors numbered above FD_SETSIZE still work.
    struct rlimit o_descriptor_limit;
    EXPECT_EQ(0, ::getrlimit(RLIMIT_NOFILE, &o_descriptor_limit));
    const rlim_t u_descriptors_needed = FD_SETSIZE + 64;
    if (o_descriptor_limit.rlim_max >= u_descriptors_needed) {
        struct rlimit o_raised_limit = o_descriptor_limit;
        o_raised_limit.rlim_cur = std::max(o_descriptor_limit.rlim_cur, u_descriptors_needed);
        EXPECT_EQ(0, ::setrlimit(RLIMIT_NOFILE, &o_raised_limit));
        std::vector<int> o_descriptors;
        while (o_descriptors.empty() || FD_SETSIZE > o_descriptors.back()) {
            const int i_descriptor = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
            if (0 > i_descriptor) {
                break;
            }
            o_descriptors.push_back(i_descriptor);
        }
        EXPECT_TRUE(FD_SETSIZE <= o_descriptors.back());
        const util::command_result_o o_high = util::run_command({"/bin/sh", "-c", "printf high"});
        EXPECT_EQ(0, o_high.i_status);
        EXPECT_EQ(std::string("high"), o_high.s_output);
        for (const int i_descriptor : o_descriptors) {
            ::close(i_descriptor);
        }
        EXPECT_EQ(0, ::setrlimit(RLIMIT_NOFILE, &o_descriptor_limit));
    }
    // A child must not consume the caller's standard input.
    int i_stdin_pipe[2];
    EXPECT_EQ(0, ::pipe(i_stdin_pipe));
    EXPECT_EQ(7, ::write(i_stdin_pipe[1], "payload", 7));
    ::close(i_stdin_pipe[1]);
    EXPECT_EQ(0, ::dup2(i_stdin_pipe[0], STDIN_FILENO));
    ::close(i_stdin_pipe[0]);
    const util::command_result_o o_stdin = util::run_command({"/bin/sh", "-c", "cat"});
    EXPECT_TRUE(o_stdin.b_started);
    EXPECT_EQ(0, o_stdin.i_status);
    EXPECT_EQ(std::string(""), o_stdin.s_output);
    char s_remaining[16] = {};
    EXPECT_EQ(7, ::read(STDIN_FILENO, s_remaining, sizeof(s_remaining) - 1));
    EXPECT_EQ(std::string("payload"), std::string(s_remaining));
    return filetype_test::finish("process-test");
}
