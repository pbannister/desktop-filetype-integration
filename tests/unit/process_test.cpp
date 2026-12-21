#include "test_harness.h"
#include "util/process.h"

#include <cerrno>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

using namespace filetype;

int main() {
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
    return filetype_test::finish("process-test");
}
