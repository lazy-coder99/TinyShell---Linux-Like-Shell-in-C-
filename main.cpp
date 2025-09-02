// Enhanced POSIX shell - Replit Compatible Version
//
// Features:
// - Built-ins (help, cd, exit)
// - External command execution (execvp)
// - I/O Redirection ('>', '<', '>>')
// - Command Pipelining ('|')
// - GNU Readline library for interactive history navigation
// Build/run on Replit using the provided .replit config.
// Local Build: g++ -std=c++17 main.cpp -o shell -lreadline

#include <iostream>
#include <vector>
#include <string>
#include <sstream>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <csignal>
#include <cerrno>
#include <fcntl.h>
#include <map>

// For GNU Readline
#include <readline/readline.h>
#include <readline/history.h>

using namespace std;

// --- Built-in Command Handlers ---
int sh_cd(const vector<string>& args);
int sh_help(const vector<string>& args);
int sh_exit(const vector<string>& args);

// --- Command Execution Logic ---
int execute_command(vector<string>& args);

// Map of built-in commands to their functions
map<string, int (*)(const vector<string>&)> builtins = {
    {"cd", &sh_cd},
    {"help", &sh_help},
    {"exit", &sh_exit}
};


void sh_loop() {
    string prompt;
    char* line_read = nullptr;
    int status = 1;

    do {
        char cwd[1024];
        if (getcwd(cwd, sizeof(cwd)) != nullptr) {
            prompt = string(cwd) + "> ";
        } else {
            prompt = "> ";
        }

        if (line_read) {
            free(line_read);
            line_read = nullptr;
        }

        line_read = readline(prompt.c_str());

        if (!line_read) { // EOF (Ctrl+D)
            cout << "exit" << endl;
            break;
        }

        string line(line_read);
        if (line.empty()) {
            continue;
        }

        if (strlen(line_read) > 0) {
            add_history(line_read);
        }

        stringstream ss(line);
        string arg;
        vector<string> args;
        while(ss >> arg) {
            args.push_back(arg);
        }

        if (!args.empty()) {
            status = execute_command(args);
        }

    } while (status);
}

// Simplified process launcher without job control
void launch_process(const vector<string>& args, int in_fd, int out_fd) {
    // Reset signals to default behavior for the child process
    signal(SIGINT, SIG_DFL);
    signal(SIGTSTP, SIG_DFL);

    // I/O Redirection
    if (in_fd != STDIN_FILENO) {
        dup2(in_fd, STDIN_FILENO);
        close(in_fd);
    }
    if (out_fd != STDOUT_FILENO) {
        dup2(out_fd, STDOUT_FILENO);
        close(out_fd);
    }

    vector<char*> c_args;
    for (const auto& arg : args) {
        c_args.push_back(const_cast<char*>(arg.c_str()));
    }
    c_args.push_back(nullptr);

    if (execvp(c_args[0], c_args.data()) == -1) {
        perror("shell");
        exit(EXIT_FAILURE);
    }
}

int execute_command(vector<string>& args) {
    if (args.empty()) {
        return 1;
    }

    // Check for built-ins first
    if (builtins.count(args[0])) {
        return builtins[args[0]](args);
    }

    // Background execution check
    bool is_background = false;
    if (args.back() == "&") {
        is_background = true;
        args.pop_back();
    }

    // --- Command parsing (Pipes & Redirection) ---
    vector<vector<string>> commands;
    commands.push_back({});
    int in_fd = STDIN_FILENO;
    int out_fd = STDOUT_FILENO;

    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "|") {
            commands.push_back({});
            continue;
        }
        if (args[i] == "<") {
            if (i + 1 < args.size()) {
                in_fd = open(args[i+1].c_str(), O_RDONLY);
                if (in_fd < 0) {
                    perror("shell: input file");
                    return 1;
                }
                i++;
            }
            continue;
        }
        if (args[i] == ">") {
             if (i + 1 < args.size()) {
                out_fd = open(args[i+1].c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (out_fd < 0) {
                    perror("shell: output file");
                    return 1;
                }
                i++;
            }
            continue;
        }
        if (args[i] == ">>") {
             if (i + 1 < args.size()) {
                out_fd = open(args[i+1].c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
                if (out_fd < 0) {
                    perror("shell: output file");
                    return 1;
                }
                i++;
            }
            continue;
        }
        commands.back().push_back(args[i]);
    }

    int pipe_fds[2];
    int next_in_fd = in_fd;
    vector<pid_t> children;

    for (size_t i = 0; i < commands.size(); ++i) {
        int current_out_fd = out_fd;
        if (i < commands.size() - 1) {
            if (pipe(pipe_fds) < 0) {
                perror("pipe");
                return 1;
            }
            current_out_fd = pipe_fds[1];
        }

        pid_t pid = fork();
        if (pid == 0) { // Child
            launch_process(commands[i], next_in_fd, current_out_fd);
        } else if (pid > 0) { // Parent
            children.push_back(pid);
        } else {
            perror("fork");
            return 1;
        }

        if (next_in_fd != STDIN_FILENO) close(next_in_fd);
        if (current_out_fd != STDOUT_FILENO) close(current_out_fd);
        if (i < commands.size() - 1) {
            next_in_fd = pipe_fds[0];
        }
    }

    // Wait for all child processes to finish if not a background command
    if (!is_background) {
        for (pid_t child_pid : children) {
            int status;
            waitpid(child_pid, &status, 0);
        }
    } else {
        // For background processes, just print the PID of the last command
        cout << "[" << children.back() << "]" << endl;
    }

    return 1;
}

void initialize_shell() {
    // REPLIT COMPATIBILITY: Ignore interactive signals in the shell itself.
    // Child processes will reset them to default behavior.
    signal(SIGINT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);
}


int main(int argc, char** argv) {
    initialize_shell();
    sh_loop();
    return EXIT_SUCCESS;
}

// --- Built-in Implementations ---
int sh_cd(const vector<string>& args) {
    if (args.size() < 2) {
        // Go to home directory if 'cd' is alone
        const char* home = getenv("HOME");
        if (home == nullptr) {
            cerr << "shell: HOME not set" << endl;
            return 1;
        }
        if (chdir(home) != 0) {
            perror("shell");
        }
    } else {
        if (chdir(args[1].c_str()) != 0) {
            perror("shell");
        }
    }
    return 1;
}

int sh_help(const vector<string>& args) {
    cout << "Custom C++ Shell (Replit Compatible)\n";
    cout << "The following are built-in:\n";
    for (auto const& [key, val] : builtins) {
        cout << "  " << key << "\n";
    }
    cout << "Features: piping (|), redirection (>, <, >>), and background jobs (&).\n";
    return 1;
}

int sh_exit(const vector<string>& args) {
    return 0;
}
