// ReadMD for Android: notes where native code crashed, for the report the
// reader can choose to send.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// The report holds what was prepared beforehand, the signal and the call stack
// as "library+offset". No memory contents, so no document text or file names.
#include <dlfcn.h>
#include <fcntl.h>
#include <jni.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <unwind.h>

#include <cstdint>
#include <cstring>

namespace {

constexpr int kSignals[] = {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL, SIGTRAP};
constexpr int kCount = sizeof(kSignals) / sizeof(kSignals[0]);
struct sigaction g_before[kCount];

char g_about[256];
char g_folder[512];

// Only what is safe in a signal handler: no memory is allocated, no printf.
struct Text {
    char data[4096];
    std::size_t size = 0;

    void add(const char* s) {
        while (*s && size < sizeof(data) - 1) data[size++] = *s++;
    }
    void add(std::uint64_t value, unsigned base) {
        char digits[24];
        int n = 0;
        do {
            digits[n++] = "0123456789abcdef"[value % base];
            value /= base;
        } while (value);
        while (n && size < sizeof(data) - 1) data[size++] = digits[--n];
    }
};

Text g_report;
int g_frames = 0;

_Unwind_Reason_Code add_frame(_Unwind_Context* context, void*) {
    const std::uintptr_t address = _Unwind_GetIP(context);
    if (!address || g_frames >= 32) return _URC_END_OF_STACK;
    ++g_frames;
    Dl_info info = {};
    g_report.add("  ");
    std::uintptr_t offset = address;
    if (dladdr(reinterpret_cast<void*>(address), &info) && info.dli_fname) {
        // The library's name without its folder.
        const char* slash = std::strrchr(info.dli_fname, '/');
        g_report.add(slash ? slash + 1 : info.dli_fname);
        offset -= reinterpret_cast<std::uintptr_t>(info.dli_fbase);
    } else {
        g_report.add("?");
    }
    g_report.add("+0x");
    g_report.add(offset, 16);
    g_report.add("\n");
    return _URC_NO_REASON;
}

void on_crash(int number, siginfo_t* info, void*) {
    static volatile sig_atomic_t once = 0;
    if (!once) {
        once = 1;
        g_report.add(g_about);
        g_report.add("Signal ");
        g_report.add(static_cast<std::uint64_t>(number), 10);
        g_report.add("\nCall stack\n");
        _Unwind_Backtrace(add_frame, nullptr);

        // ".new" until the reader has been asked about it.
        Text path;
        path.add(g_folder);
        path.add("/crash-");
        path.add(static_cast<std::uint64_t>(time(nullptr)) * 1000, 10);
        path.add(".new.txt");
        path.data[path.size] = '\0';
        const int file = open(path.data, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (file >= 0) {
            (void)!write(file, g_report.data, g_report.size);
            close(file);
        }
    }
    // Hand the signal back, so Android closes the app as usual.
    for (int i = 0; i < kCount; ++i)
        if (kSignals[i] == number) sigaction(number, &g_before[i], nullptr);
    // A fault happens again by itself on return; a signal that was sent does not.
    if (info->si_code <= 0 || number == SIGABRT) raise(number);
}

void copy(JNIEnv* env, jstring from, char* to, std::size_t size) {
    const char* text = env->GetStringUTFChars(from, nullptr);
    if (!text) return;
    std::strncpy(to, text, size - 1);
    to[size - 1] = '\0';
    env->ReleaseStringUTFChars(from, text);
}

}  // namespace

extern "C" JNIEXPORT void JNICALL
Java_org_readmd_app_Core_watchCrashes(JNIEnv* env, jobject, jstring folder, jstring about) {
    copy(env, folder, g_folder, sizeof(g_folder));
    copy(env, about, g_about, sizeof(g_about));
    static bool installed = false;
    if (installed) return;
    installed = true;
    struct sigaction action = {};
    action.sa_sigaction = on_crash;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    for (int i = 0; i < kCount; ++i) sigaction(kSignals[i], &action, &g_before[i]);
}
