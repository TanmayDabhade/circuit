// The debug libraries of Windows stop at a failed check with a dialog. Where nobody can click it, on a build
// server, the test would wait for hours; this writes the message to the log and lets the test fail.
#if defined(_MSC_VER) && defined(_DEBUG)

#include <crtdbg.h>
#include <cstdlib>
#include <initializer_list>

namespace {

[[maybe_unused]] const bool kReported = [] {
    for (const int kind : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
        _CrtSetReportMode(kind, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(kind, _CRTDBG_FILE_STDERR);
    }
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    return true;
}();

} // namespace

#endif
