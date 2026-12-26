// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <chrono>
#include <QString>
#include <cstddef>

// A program in a sandbox that reads files from strangers for one of EliOS's own apps (shell/pages). It has no network and sees no
// files; it is handed open ones, over a socket which is its number 3. Once that is closed, it ends.
// For one thread at a time. What take() brings has to be checked: a file may have taken the program over.
class Helper {
public:
    explicit Helper(const QString &program, const QString &argument = {}) : m_program(program), m_argument(argument) {}
    ~Helper() { stop(); }
    Helper(const Helper &) = delete;
    static constexpr int IDLE = 20000; // ms without work, after which a helper ends (memory is short)
    bool start(); // true if it runs already; one that has ended for lack of work, or soon will, begins again
    bool running() const { return m_pid > 0; }
    void stop();
    bool ask(const void *data, size_t size, int file = -1); // false, and stopped, if it doesn't listen
    bool take(void *data, size_t size);                     // the same if it says nothing for 20 s
    // On its side:
    static bool hear(void *data, size_t size, int *file, int patience = -1); // file: -1 if none came along; false at the end, or after so many ms
    static void say(const void *data, size_t size);         // ends the program if nobody listens
    static void limit(size_t bytes);                        // of memory
private:
    QString m_program, m_argument;
    int m_socket = -1, m_pid = 0;
    std::chrono::steady_clock::time_point m_used; // the last question
};
