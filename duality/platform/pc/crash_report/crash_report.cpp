#include "duality/platform/pc/crash_report/crash_report.h"

void formatCrashReport(const CrashFacts &facts, CrashText &out)
{
    out.text("duality crash report\n");
    out.text("program: ").text(facts.program).text("\n");
    if (facts.version)
        out.text("version: ").text(facts.version).text("\n");
    out.text("system: ").text(facts.system).text("\n");
    out.text("crash: ").text(facts.what).text("\n");
    if (facts.crashAddress != 0)
        out.text("crash address: ").hex(facts.crashAddress).text("\n");
    if (facts.hasFaultAddress)
        out.text("fault address: ").hex(facts.faultAddress).text("\n");
    out.text("seconds after start: ").decimal(facts.secondsAfterStart).text("\n");
    out.text("load address: ").hex(facts.loadAddress).text("\n");
    out.text("frames:\n");
    for (int i = 0; i < facts.frameCount; ++i)
        out.hex(facts.frames[i]).text("\n");
}
