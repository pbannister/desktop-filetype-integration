#include "util/process.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <map>
#include <poll.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace filetype::util {

namespace {

bool is_executable_file(const std::string &s_path) {
    struct stat o_status;
    return 0 == ::stat(s_path.c_str(), &o_status) && S_ISREG(o_status.st_mode) &&
           0 == ::access(s_path.c_str(), X_OK);
}

void append_capped(std::string &s_target, const char *p_data, std::size_t u_count,
                   bool &b_truncated) {
    const std::size_t u_room = (command_output_limit_bytes > s_target.size())
                                   ? command_output_limit_bytes - s_target.size()
                                   : 0;
    if (u_count > u_room) {
        b_truncated = true;
    }
    s_target.append(p_data, std::min(u_count, u_room));
}

std::string search_path(const std::string &s_program, const std::string &s_path) {
    std::string s_rest(s_path);
    while (!s_rest.empty()) {
        const std::size_t u_colon = s_rest.find(':');
        const std::string s_directory =
            (std::string::npos == u_colon) ? s_rest : s_rest.substr(0, u_colon);
        if (!s_directory.empty()) {
            const std::string s_candidate = s_directory + "/" + s_program;
            if (is_executable_file(s_candidate)) {
                return s_candidate;
            }
        }
        if (std::string::npos == u_colon) {
            break;
        }
        s_rest = s_rest.substr(u_colon + 1);
    }
    return "";
}

std::map<std::string, std::string> merged_environment(
    const std::map<std::string, std::string> &o_extra_environment) {
    std::map<std::string, std::string> o_merged;
    for (char **pp_entry = environ; nullptr != *pp_entry; ++pp_entry) {
        const std::string s_entry(*pp_entry);
        const std::size_t u_equal = s_entry.find('=');
        if (std::string::npos != u_equal) {
            o_merged.emplace(s_entry.substr(0, u_equal), s_entry.substr(u_equal + 1));
        }
    }
    for (const auto &o_entry : o_extra_environment) {
        o_merged[o_entry.first] = o_entry.second;
    }
    return o_merged;
}

}  // namespace

bool command_exists(const std::string &s_program) {
    return !find_in_path(s_program).empty();
}

std::string find_in_path(const std::string &s_program) {
    if (s_program.empty()) {
        return "";
    }
    if (std::string::npos != s_program.find('/')) {
        return is_executable_file(s_program) ? s_program : "";
    }
    const char *s_path = std::getenv("PATH");
    if (nullptr == s_path) {
        return "";
    }
    return search_path(s_program, s_path);
}

std::string executable_path() {
    std::array<char, 4096> o_buffer{};
    const ssize_t i_count = ::readlink("/proc/self/exe", o_buffer.data(), o_buffer.size() - 1);
    if (0 < i_count) {
        o_buffer[static_cast<std::size_t>(i_count)] = '\0';
        return std::string(o_buffer.data());
    }
    return "";
}

command_result_o run_command(const std::vector<std::string> &o_arguments,
                             const std::map<std::string, std::string> &o_extra_environment,
                             int i_timeout_seconds) {
    command_result_o o_result;
    if (o_arguments.empty()) {
        o_result.s_error = "no program was named";
        return o_result;
    }
    int o_out_pipe[2];
    if (0 != ::pipe2(o_out_pipe, O_CLOEXEC)) {
        o_result.s_error = std::string("cannot create a pipe: ") + std::strerror(errno);
        return o_result;
    }
    int o_err_pipe[2];
    if (0 != ::pipe2(o_err_pipe, O_CLOEXEC)) {
        const int i_pipe_error = errno;
        ::close(o_out_pipe[0]);
        ::close(o_out_pipe[1]);
        o_result.s_error =
            std::string("cannot create a pipe: ") + std::strerror(i_pipe_error);
        return o_result;
    }
    int o_exec_pipe[2];
    if (0 != ::pipe2(o_exec_pipe, O_CLOEXEC)) {
        const int i_pipe_error = errno;
        ::close(o_out_pipe[0]);
        ::close(o_out_pipe[1]);
        ::close(o_err_pipe[0]);
        ::close(o_err_pipe[1]);
        o_result.s_error = std::string("cannot create a pipe: ") + std::strerror(i_pipe_error);
        return o_result;
    }
    const std::map<std::string, std::string> o_environment =
        merged_environment(o_extra_environment);
    std::string s_program = o_arguments[0];
    if (std::string::npos == s_program.find('/')) {
        const auto o_path = o_environment.find("PATH");
        s_program = (o_environment.end() == o_path) ? "" : search_path(s_program, o_path->second);
    }
    std::vector<std::string> o_environment_strings;
    for (const auto &o_entry : o_environment) {
        o_environment_strings.push_back(o_entry.first + "=" + o_entry.second);
    }
    std::vector<char *> o_raw_environment;
    for (const std::string &s_entry : o_environment_strings) {
        o_raw_environment.push_back(const_cast<char *>(s_entry.c_str()));
    }
    o_raw_environment.push_back(nullptr);
    std::vector<char *> o_raw_arguments;
    for (const std::string &s_argument : o_arguments) {
        o_raw_arguments.push_back(const_cast<char *>(s_argument.c_str()));
    }
    o_raw_arguments.push_back(nullptr);
    const pid_t i_child = ::fork();
    if (0 > i_child) {
        const int i_fork_error = errno;
        ::close(o_out_pipe[0]);
        ::close(o_out_pipe[1]);
        ::close(o_err_pipe[0]);
        ::close(o_err_pipe[1]);
        ::close(o_exec_pipe[0]);
        ::close(o_exec_pipe[1]);
        o_result.s_error =
            std::string("cannot start a child process: ") + std::strerror(i_fork_error);
        return o_result;
    }
    if (0 == i_child) {
        ::close(o_out_pipe[0]);
        ::close(o_err_pipe[0]);
        ::close(o_exec_pipe[0]);
        const int i_devnull = ::open("/dev/null", O_RDWR);
        if (0 <= i_devnull) {
            ::dup2(i_devnull, STDIN_FILENO);
            if (2 < i_devnull) {
                ::close(i_devnull);
            }
        }
        if (STDOUT_FILENO != ::dup2(o_out_pipe[1], STDOUT_FILENO) ||
            STDERR_FILENO != ::dup2(o_err_pipe[1], STDERR_FILENO)) {
            ::_exit(127);
        }
        ::close(o_out_pipe[1]);
        ::close(o_err_pipe[1]);
        if (s_program.empty()) {
            errno = ENOENT;
        } else {
            ::execve(s_program.c_str(), o_raw_arguments.data(), o_raw_environment.data());
        }
        const int i_exec_error = errno;
        const char *p_error = reinterpret_cast<const char *>(&i_exec_error);
        std::size_t u_error_written = 0;
        while (u_error_written < sizeof(i_exec_error)) {
            const ssize_t i_count = ::write(o_exec_pipe[1], p_error + u_error_written,
                                            sizeof(i_exec_error) - u_error_written);
            if (0 < i_count) {
                u_error_written += static_cast<std::size_t>(i_count);
            } else if (0 > i_count && EINTR == errno) {
                continue;
            } else {
                break;
            }
        }
        ::_exit(127);
    }
    ::close(o_out_pipe[1]);
    ::close(o_err_pipe[1]);
    ::close(o_exec_pipe[1]);
    int i_exec_error = 0;
    char *p_error_target = reinterpret_cast<char *>(&i_exec_error);
    std::size_t u_error_read = 0;
    while (u_error_read < sizeof(i_exec_error)) {
        const ssize_t i_count = ::read(o_exec_pipe[0], p_error_target + u_error_read,
                                       sizeof(i_exec_error) - u_error_read);
        if (0 < i_count) {
            u_error_read += static_cast<std::size_t>(i_count);
        } else if (0 == i_count || EINTR != errno) {
            break;
        }
    }
    ::close(o_exec_pipe[0]);
    if (0 < u_error_read) {
        o_result.s_error = "cannot execute " + o_arguments[0] + ": " + std::strerror(i_exec_error);
    }
    const int i_flags_out = ::fcntl(o_out_pipe[0], F_GETFL);
    ::fcntl(o_out_pipe[0], F_SETFL, i_flags_out | O_NONBLOCK);
    const int i_flags_err = ::fcntl(o_err_pipe[0], F_GETFL);
    ::fcntl(o_err_pipe[0], F_SETFL, i_flags_err | O_NONBLOCK);
    bool b_out_open = true;
    bool b_err_open = true;
    std::array<char, 4096> o_buffer{};
    const auto o_deadline = std::chrono::steady_clock::now() +
                            std::chrono::seconds(std::max(0, i_timeout_seconds));
    while (b_out_open || b_err_open) {
        // poll ignores a negative descriptor.
        struct pollfd o_polled[2] = {{b_out_open ? o_out_pipe[0] : -1, POLLIN, 0},
                                     {b_err_open ? o_err_pipe[0] : -1, POLLIN, 0}};
        int i_wait_milliseconds = -1;
        if (0 < i_timeout_seconds) {
            const auto o_left = std::chrono::ceil<std::chrono::milliseconds>(
                o_deadline - std::chrono::steady_clock::now());
            i_wait_milliseconds = static_cast<int>(std::clamp<long long>(
                o_left.count(), 0, std::numeric_limits<int>::max()));
        }
        const int i_ready = ::poll(o_polled, 2, i_wait_milliseconds);
        if (0 == i_ready) {
            o_result.b_timed_out = true;
            break;
        }
        if (0 > i_ready) {
            if (EINTR == errno) {
                continue;
            }
            break;
        }
        if (0 != o_polled[0].revents) {
            const ssize_t i_read = ::read(o_out_pipe[0], o_buffer.data(), o_buffer.size());
            if (0 < i_read) {
                append_capped(o_result.s_output, o_buffer.data(),
                              static_cast<std::size_t>(i_read), o_result.b_output_truncated);
            } else if (0 == i_read || (0 > i_read && EAGAIN != errno && EINTR != errno)) {
                b_out_open = false;
            }
        }
        if (0 != o_polled[1].revents) {
            const ssize_t i_read = ::read(o_err_pipe[0], o_buffer.data(), o_buffer.size());
            if (0 < i_read) {
                append_capped(o_result.s_error, o_buffer.data(),
                              static_cast<std::size_t>(i_read), o_result.b_output_truncated);
            } else if (0 == i_read || (0 > i_read && EAGAIN != errno && EINTR != errno)) {
                b_err_open = false;
            }
        }
    }
    ::close(o_out_pipe[0]);
    ::close(o_err_pipe[0]);
    int i_wait_status = 0;
    pid_t i_waited = 0;
    std::chrono::microseconds o_pause(100);
    // A child can close its output and keep running, so the deadline still applies.
    while (0 < i_timeout_seconds && !o_result.b_timed_out) {
        i_waited = ::waitpid(i_child, &i_wait_status, WNOHANG);
        if (0 < i_waited || (0 > i_waited && EINTR != errno)) {
            break;
        }
        if (o_deadline <= std::chrono::steady_clock::now()) {
            o_result.b_timed_out = true;
            break;
        }
        std::this_thread::sleep_for(o_pause);
        o_pause = std::min(2 * o_pause, std::chrono::microseconds(10000));
    }
    if (o_result.b_timed_out) {
        ::kill(i_child, SIGKILL);
    }
    while (0 >= i_waited) {
        i_waited = ::waitpid(i_child, &i_wait_status, 0);
        if (0 > i_waited && EINTR != errno) {
            return o_result;
        }
    }
    o_result.b_started = true;
    if (o_result.b_timed_out) {
        o_result.i_status = 124;
    } else if (WIFEXITED(i_wait_status)) {
        o_result.i_status = WEXITSTATUS(i_wait_status);
    } else if (WIFSIGNALED(i_wait_status)) {
        o_result.i_status = 128 + WTERMSIG(i_wait_status);
    }
    return o_result;
}

bool spawn_detached(const std::vector<std::string> &o_arguments, long long &i_pid,
                    std::string &s_error) {
    i_pid = 0;
    if (o_arguments.empty()) {
        s_error = "no program was named";
        return false;
    }
    int o_pid_pipe[2];
    if (0 != ::pipe2(o_pid_pipe, O_CLOEXEC)) {
        s_error = std::string("cannot create a pipe: ") + std::strerror(errno);
        return false;
    }
    int o_exec_pipe[2];
    if (0 != ::pipe2(o_exec_pipe, O_CLOEXEC)) {
        const int i_pipe_error = errno;
        ::close(o_pid_pipe[0]);
        ::close(o_pid_pipe[1]);
        s_error = std::string("cannot create a pipe: ") + std::strerror(i_pipe_error);
        return false;
    }
    const pid_t i_child = ::fork();
    if (0 > i_child) {
        const int i_fork_error = errno;
        ::close(o_pid_pipe[0]);
        ::close(o_pid_pipe[1]);
        ::close(o_exec_pipe[0]);
        ::close(o_exec_pipe[1]);
        s_error = std::string("cannot fork: ") + std::strerror(i_fork_error);
        return false;
    }
    if (0 == i_child) {
        ::close(o_pid_pipe[0]);
        ::close(o_exec_pipe[0]);
        ::setsid();
        const pid_t i_grandchild = ::fork();
        if (0 > i_grandchild) {
            ::close(o_pid_pipe[1]);
            ::close(o_exec_pipe[1]);
            ::_exit(127);
        }
        if (0 < i_grandchild) {
            ::close(o_pid_pipe[1]);
            ::close(o_exec_pipe[1]);
            ::_exit(0);
        }
        const long long i_grandchild_pid = static_cast<long long>(::getpid());
        const char *p_source = reinterpret_cast<const char *>(&i_grandchild_pid);
        std::size_t u_written = 0;
        while (u_written < sizeof(i_grandchild_pid)) {
            const ssize_t i_count = ::write(o_pid_pipe[1], p_source + u_written,
                                            sizeof(i_grandchild_pid) - u_written);
            if (0 < i_count) {
                u_written += static_cast<std::size_t>(i_count);
            } else if (0 > i_count && EINTR == errno) {
                continue;
            } else {
                break;
            }
        }
        ::close(o_pid_pipe[1]);
        const int i_devnull = ::open("/dev/null", O_RDWR);
        if (0 <= i_devnull) {
            ::dup2(i_devnull, STDIN_FILENO);
            ::dup2(i_devnull, STDOUT_FILENO);
            ::dup2(i_devnull, STDERR_FILENO);
            if (2 < i_devnull) {
                ::close(i_devnull);
            }
        }
        std::vector<char *> o_raw;
        o_raw.reserve(o_arguments.size() + 1);
        for (const std::string &s_argument : o_arguments) {
            o_raw.push_back(const_cast<char *>(s_argument.c_str()));
        }
        o_raw.push_back(nullptr);
        ::execvp(o_raw[0], o_raw.data());
        const int i_exec_error = errno;
        const char *p_error = reinterpret_cast<const char *>(&i_exec_error);
        std::size_t u_error_written = 0;
        while (u_error_written < sizeof(i_exec_error)) {
            const ssize_t i_count =
                ::write(o_exec_pipe[1], p_error + u_error_written,
                        sizeof(i_exec_error) - u_error_written);
            if (0 < i_count) {
                u_error_written += static_cast<std::size_t>(i_count);
            } else if (0 > i_count && EINTR == errno) {
                continue;
            } else {
                break;
            }
        }
        ::close(o_exec_pipe[1]);
        ::_exit(127);
    }
    ::close(o_pid_pipe[1]);
    ::close(o_exec_pipe[1]);
    long long i_grandchild_pid = 0;
    char *p_target = reinterpret_cast<char *>(&i_grandchild_pid);
    std::size_t u_read = 0;
    while (u_read < sizeof(i_grandchild_pid)) {
        const ssize_t i_count = ::read(o_pid_pipe[0], p_target + u_read,
                                       sizeof(i_grandchild_pid) - u_read);
        if (0 < i_count) {
            u_read += static_cast<std::size_t>(i_count);
        } else if (0 == i_count) {
            break;
        } else if (EINTR == errno) {
            continue;
        } else {
            break;
        }
    }
    ::close(o_pid_pipe[0]);
    int i_exec_error = 0;
    char *p_error_target = reinterpret_cast<char *>(&i_exec_error);
    std::size_t u_error_read = 0;
    while (u_error_read < sizeof(i_exec_error)) {
        const ssize_t i_count = ::read(o_exec_pipe[0], p_error_target + u_error_read,
                                       sizeof(i_exec_error) - u_error_read);
        if (0 < i_count) {
            u_error_read += static_cast<std::size_t>(i_count);
        } else if (0 == i_count) {
            break;
        } else if (EINTR == errno) {
            continue;
        } else {
            break;
        }
    }
    ::close(o_exec_pipe[0]);
    int i_wait_status = 0;
    while (0 > ::waitpid(i_child, &i_wait_status, 0) && EINTR == errno) {
    }
    if (sizeof(i_grandchild_pid) != u_read || 0 >= i_grandchild_pid) {
        s_error = "cannot start a detached child process";
        return false;
    }
    if (0 < u_error_read) {
        s_error = "cannot execute " + o_arguments[0] + ": " + std::strerror(i_exec_error);
        return false;
    }
    i_pid = i_grandchild_pid;
    return true;
}

}  // namespace filetype::util
