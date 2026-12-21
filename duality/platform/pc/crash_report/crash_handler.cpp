#include "duality/platform/pc/crash_report/crash_handler.h"

#include "duality/platform/pc/crash_report/crash_report.h"

#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#else
#include <execinfo.h> // backtrace()
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <link.h> // dl_iterate_phdr
#include <ucontext.h>
#endif
#endif

namespace {

constexpr int MAX_FRAMES = 64;
constexpr std::size_t LOG_TAIL = 4096; // bytes of the log copied into the report
constexpr std::size_t PATH_CAPACITY = 1024;

#if defined(_WIN32)
constexpr const char *SYSTEM = "Windows";
#elif defined(__APPLE__)
constexpr const char *SYSTEM = "macOS";
#else
constexpr const char *SYSTEM = "Linux";
#endif

// Everything the handler needs, prepared by install(): the handler itself may not allocate.
char program[128];
const char *version = nullptr;
void (*afterReport)(const char *) = nullptr;
std::uint64_t loadAddress = 0;
std::uint64_t startSeconds = 0;
CrashText report;
char logTail[LOG_TAIL];
std::atomic<bool> entered{false}; // a second thread crashing meanwhile waits for the first

void copyTruncated(char *to, std::size_t capacity, const std::string &from)
{
    const std::size_t n = from.size() < capacity - 1 ? from.size() : capacity - 1;
    std::memcpy(to, from.data(), n);
    to[n] = '\0';
}

// ---- Files, through system calls only -------------------------------------------------------

#if defined(_WIN32)

using File = HANDLE;
const File NO_FILE = INVALID_HANDLE_VALUE;
wchar_t reportPath[PATH_CAPACITY];
wchar_t logPath[PATH_CAPACITY];

void widen(wchar_t *to, const std::string &utf8)
{
    to[0] = L'\0';
    if (!utf8.empty() &&
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, to, int(PATH_CAPACITY)) == 0)
        to[0] = L'\0'; // too long: no file rather than a wrong one
}

std::uint64_t nowSeconds() { return GetTickCount64() / 1000; }

File openReport()
{
    // FILE_APPEND_DATA: two editors started in the same second share a name, and both reports stay.
    return reportPath[0] ? CreateFileW(reportPath, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                                       FILE_ATTRIBUTE_NORMAL, nullptr)
                         : NO_FILE;
}

File openLog()
{
    // The editor still has the log open for writing (LogFile): share it.
    return logPath[0] ? CreateFileW(logPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)
                      : NO_FILE;
}

File standardError()
{
    const HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    return h ? h : NO_FILE; // a GUI program started from Explorer has none
}

void writeAll(File file, const char *data, std::size_t size)
{
    while (size > 0)
    {
        DWORD written = 0;
        if (!WriteFile(file, data, DWORD(size), &written, nullptr) || written == 0)
            return;
        data += written;
        size -= written;
    }
}

// The file's last bytes (up to `capacity`); returns how many were read.
std::size_t readTail(File file, char *to, std::size_t capacity)
{
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size))
        return 0;
    LARGE_INTEGER from;
    from.QuadPart = size.QuadPart > LONGLONG(capacity) ? size.QuadPart - LONGLONG(capacity) : 0;
    DWORD read = 0;
    if (!SetFilePointerEx(file, from, nullptr, FILE_BEGIN) || !ReadFile(file, to, DWORD(capacity), &read, nullptr))
        return 0;
    return read;
}

void closeFile(File file) { CloseHandle(file); }

#else

using File = int;
const File NO_FILE = -1;
char reportPath[PATH_CAPACITY];
char logPath[PATH_CAPACITY];

std::uint64_t nowSeconds()
{
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t); // safe in a signal handler, unlike time()'s calendar
    return std::uint64_t(t.tv_sec);
}

File openReport() { return reportPath[0] ? open(reportPath, O_WRONLY | O_CREAT | O_APPEND, 0644) : NO_FILE; }
File openLog() { return logPath[0] ? open(logPath, O_RDONLY) : NO_FILE; }
File standardError() { return STDERR_FILENO; }

void writeAll(File file, const char *data, std::size_t size)
{
    while (size > 0)
    {
        const ssize_t written = write(file, data, size);
        if (written <= 0)
            return;
        data += written;
        size -= std::size_t(written);
    }
}

std::size_t readTail(File file, char *to, std::size_t capacity)
{
    const off_t size = lseek(file, 0, SEEK_END);
    if (size < 0)
        return 0;
    lseek(file, size > off_t(capacity) ? size - off_t(capacity) : 0, SEEK_SET);
    const ssize_t got = read(file, to, capacity);
    return got > 0 ? std::size_t(got) : 0;
}

void closeFile(File file) { close(file); }

#endif

// ---- The report -----------------------------------------------------------------------------

// Formats the report, writes it to stderr and the report file (with the log's last lines), then
// hands over to afterReport.
void writeReport(const char *what, std::uint64_t crashAddress, bool hasFaultAddress, std::uint64_t faultAddress,
                 const std::uint64_t *frames, int frameCount)
{
    CrashFacts facts;
    facts.program = program;
    facts.version = version;
    facts.system = SYSTEM;
    facts.what = what;
    facts.crashAddress = crashAddress;
    facts.hasFaultAddress = hasFaultAddress;
    facts.faultAddress = faultAddress;
    facts.loadAddress = loadAddress;
    facts.secondsAfterStart = nowSeconds() - startSeconds;
    facts.frames = frames;
    facts.frameCount = frameCount;
    report.clear();
    report.text("\n");
    formatCrashReport(facts, report);

    const File err = standardError();
    if (err != NO_FILE)
        writeAll(err, report.data(), report.size());

    const File file = openReport();
    if (file != NO_FILE)
    {
        writeAll(file, report.data() + 1, report.size() - 1); // without the blank line stderr gets
        const File log = openLog();
        if (log != NO_FILE)
        {
            std::size_t size = readTail(log, logTail, LOG_TAIL);
            const char *start = logTail;
            if (size == LOG_TAIL) // cut mid-line: start at the next whole one
                while (size > 0 && *start != '\n')
                    ++start, --size;
            const char *TITLE = "log (its last lines):\n";
            writeAll(file, TITLE, std::strlen(TITLE));
            writeAll(file, start, size);
            closeFile(log);
        }
        closeFile(file);
        if (err != NO_FILE)
        {
            const char *SAVED = "The crash report is in the editor's build/crash-reports/ folder.\n";
            writeAll(err, SAVED, std::strlen(SAVED));
        }
    }
    if (afterReport)
        afterReport(what);
}

// ---- Catching the crash -----------------------------------------------------------------------

#if defined(_WIN32)

const char *exceptionName(DWORD code)
{
    switch (code)
    {
    case EXCEPTION_ACCESS_VIOLATION: return "EXCEPTION_ACCESS_VIOLATION (invalid memory access)";
    case EXCEPTION_ILLEGAL_INSTRUCTION:
        return "EXCEPTION_ILLEGAL_INSTRUCTION (in a development build, a failed UBSan check)";
    case EXCEPTION_STACK_OVERFLOW: return "EXCEPTION_STACK_OVERFLOW (endless recursion?)";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_IN_PAGE_ERROR: return "EXCEPTION_IN_PAGE_ERROR (a file mapped into memory went away)";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_PRIV_INSTRUCTION: return "EXCEPTION_PRIV_INSTRUCTION";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "EXCEPTION_DATATYPE_MISALIGNMENT";
    default: return "unhandled exception";
    }
}

// The return addresses from the crashed instruction outwards, read with the unwind tables GCC
// writes into every x86-64 Windows program (the .pdata section). Walking from the crash's own
// registers, not the handler's, leaves the handler and the system's exception dispatch out.
int unwind(const CONTEXT &crashed, std::uint64_t *frames)
{
    int count = 0;
#if defined(_M_X64) || defined(__x86_64__)
    static CONTEXT context; // static: CONTEXT is over 1 KB, and on a stack overflow the stack is short
    context = crashed;
    ULONG_PTR low = 0, high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    for (int step = 0; step < MAX_FRAMES && count < MAX_FRAMES; ++step)
    {
        if (context.Rip != 0)
            frames[count++] = context.Rip;
        DWORD64 imageBase = 0;
        if (PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &imageBase, nullptr))
        {
            void *handlerData = nullptr;
            DWORD64 establisherFrame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, context.Rip, function, &context, &handlerData,
                             &establisherFrame, nullptr);
        }
        else // a function without unwind data has no frame: its return address is on top of the stack
        {
            if (context.Rsp < low || context.Rsp + 8 > high)
                break;
            context.Rip = *reinterpret_cast<const DWORD64 *>(context.Rsp);
            context.Rsp += 8;
        }
        if (context.Rip == 0 || context.Rsp < low || context.Rsp >= high)
            break;
    }
#else
    (void)crashed;
    void *raw[MAX_FRAMES];
    count = CaptureStackBackTrace(0, MAX_FRAMES, raw, nullptr);
    for (int i = 0; i < count; ++i)
        frames[i] = std::uint64_t(reinterpret_cast<std::uintptr_t>(raw[i]));
#endif
    return count;
}

LONG WINAPI onException(EXCEPTION_POINTERS *exception)
{
    if (entered.exchange(true))
        Sleep(INFINITE);
    const EXCEPTION_RECORD &record = *exception->ExceptionRecord;
    const bool touchedMemory = (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION ||
                                record.ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
                               record.NumberParameters >= 2;
    static std::uint64_t frames[MAX_FRAMES];
    const int count = unwind(*exception->ContextRecord, frames);
    writeReport(exceptionName(record.ExceptionCode),
                std::uint64_t(reinterpret_cast<std::uintptr_t>(record.ExceptionAddress)), touchedMemory,
                touchedMemory ? std::uint64_t(record.ExceptionInformation[1]) : 0, frames, count);
    return EXCEPTION_EXECUTE_HANDLER; // ends the program with the exception's code, without Windows' crash dialog
}

void onAbort(int)
{
    if (entered.exchange(true))
        Sleep(INFINITE);
    void *raw[MAX_FRAMES];
    const int count = CaptureStackBackTrace(0, MAX_FRAMES, raw, nullptr);
    static std::uint64_t frames[MAX_FRAMES];
    for (int i = 0; i < count; ++i)
        frames[i] = std::uint64_t(reinterpret_cast<std::uintptr_t>(raw[i]));
    writeReport("SIGABRT (the program aborted: an uncaught exception or a failed check)", 0, false, 0, frames,
                count);
    std::_Exit(3);
}

void installForSystem()
{
    loadAddress = std::uint64_t(reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)));
    // Room for the handler when the stack has overflowed: without it, the system ends the program
    // before the handler runs.
    ULONG guarantee = 64 * 1024;
    SetThreadStackGuarantee(&guarantee);
    SetUnhandledExceptionFilter(onException);
    std::signal(SIGABRT, onAbort);
}

#else

const char *signalName(int sig)
{
    switch (sig)
    {
    case SIGSEGV: return "SIGSEGV (invalid memory access)";
    case SIGILL: return "SIGILL (illegal instruction: in a development build, a failed UBSan check)";
    case SIGFPE: return "SIGFPE (arithmetic error: division by zero?)";
    case SIGBUS: return "SIGBUS (invalid memory access)";
    case SIGABRT: return "SIGABRT (the program aborted: an uncaught exception or a failed check)";
    default: return "signal";
    }
}

std::uint64_t interruptedInstruction(void *context)
{
#if defined(__linux__) && defined(__x86_64__)
    return std::uint64_t(static_cast<ucontext_t *>(context)->uc_mcontext.gregs[REG_RIP]);
#elif defined(__linux__) && defined(__aarch64__)
    return std::uint64_t(static_cast<ucontext_t *>(context)->uc_mcontext.pc);
#else
    (void)context; // macOS: the frames have it
    return 0;
#endif
}

void onSignal(int sig, siginfo_t *info, void *context)
{
    if (entered.exchange(true))
        for (;;)
            pause();
    void *raw[MAX_FRAMES];
    const int count = backtrace(raw, MAX_FRAMES);
    static std::uint64_t frames[MAX_FRAMES];
    for (int i = 0; i < count; ++i)
        frames[i] = std::uint64_t(reinterpret_cast<std::uintptr_t>(raw[i]));
    const bool touchedMemory = sig == SIGSEGV || sig == SIGBUS;
    writeReport(signalName(sig), interruptedInstruction(context), touchedMemory,
                touchedMemory ? std::uint64_t(reinterpret_cast<std::uintptr_t>(info->si_addr)) : 0, frames, count);
    // SA_RESETHAND has put back the default action: raised again, the signal ends the program as it
    // would have without the handler (the same exit status, a core dump where the system makes them).
    raise(sig);
}

#if !defined(__APPLE__)
int findProgram(dl_phdr_info *info, std::size_t, void *)
{
    loadAddress = info->dlpi_addr; // the first entry is the program itself
    return 1;
}
#endif

void installForSystem()
{
#if defined(__APPLE__)
    loadAddress = std::uint64_t(reinterpret_cast<std::uintptr_t>(_dyld_get_image_header(0)));
#else
    dl_iterate_phdr(findProgram, nullptr);
#endif
    // backtrace() loads libgcc's unwinder at its first call, which allocates: do it now, not in the handler.
    void *warmUp[1];
    backtrace(warmUp, 1);

    static char alternateStack[64 * 1024]; // where the handler runs when the thread's own stack is used up
    stack_t stack{};
    stack.ss_sp = alternateStack;
    stack.ss_size = sizeof alternateStack;
    sigaltstack(&stack, nullptr);

    struct sigaction action{};
    action.sa_sigaction = onSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    const int signals[] = {SIGSEGV, SIGILL, SIGFPE, SIGBUS, SIGABRT};
    for (int sig : signals)
        sigaction(sig, &action, nullptr);
}

#endif

} // namespace

namespace crash_handler {

void install(const Setup &setup)
{
    copyTruncated(program, sizeof program, setup.program);
    version = setup.version;
    afterReport = setup.afterReport;
#if defined(_WIN32)
    widen(reportPath, setup.reportPath);
    widen(logPath, setup.logPath);
#else
    reportPath[0] = logPath[0] = '\0';
    if (setup.reportPath.size() < PATH_CAPACITY)
        copyTruncated(reportPath, PATH_CAPACITY, setup.reportPath);
    if (setup.logPath.size() < PATH_CAPACITY)
        copyTruncated(logPath, PATH_CAPACITY, setup.logPath);
#endif
    startSeconds = nowSeconds();
    installForSystem();
}

// Not inlined, and without UBSan's null check (which would stop it with SIGILL first): R3's test
// looks for this function's name among the report's frames. The pointer is volatile so the compiler
// can't see it is null and replace the write with a trap of its own.
__attribute__((noinline, no_sanitize("undefined"))) void crashTestNullWrite()
{
    int *volatile target = nullptr;
    *target = 1;
}

} // namespace crash_handler
