// SPDX-License-Identifier: GPL-2.0-or-later
// A processor fault of the guest becomes a Win32 exception record and goes
// down the FS:[0] chain of the running thread, the way the Win98 VMM does it.
// The dispatcher itself is src/x86_exceptions.inc; this file builds the record
// that a page fault, a breakpoint or a single step produces and resumes the
// guest when a handler says it may continue.
namespace X86 {
namespace {
// The engine memory errors the VMM turns into an access violation, with the
// access kind the first parameter of the record carries.
bool AccessViolation(unsigned type, unsigned &access)
{
    switch (type)
    {
    case CpuFault::ReadUnmapped:
    case CpuFault::ReadProtected: access = 0; return true;
    case CpuFault::WriteUnmapped:
    case CpuFault::WriteProtected: access = 1; return true;
    case CpuFault::FetchUnmapped:
    case CpuFault::FetchProtected: access = 8; return true;
    default: return false;
    }
}
bool MemoryError(unsigned code)
{
    return code == CpuError::ReadUnmapped || code == CpuError::WriteUnmapped || code == CpuError::FetchUnmapped ||
           code == CpuError::ReadProtected || code == CpuError::WriteProtected || code == CpuError::FetchProtected;
}
}
// Builds the record and the context of the running thread, hands them to the
// original dispatcher and restores the context a handler asked to continue
// Return whether the guest may continue.
bool Application::DispatchGuestException(unsigned code, unsigned trap, unsigned parameters,
                                         unsigned first, unsigned second, const char *described)
{
    const unsigned lease = Allocate(288);
    if (!lease)
        return false;
    const unsigned record = lease, context = lease + 80;
    ExceptionEnvironment e{*this};
    GuestExceptionContext captured;
    captured.d[0] = ContextFlags;
    for (unsigned i = 0; i < 16; ++i)
        captured.d[35 + i] = Register(ContextRegisters[i]);
    Store(context, &captured, sizeof captured);
    if (log)
    {
        char text[200];
        // The two parameters of an access violation are the access kind and
        // the address; they say which operand of the instruction failed.
        snprintf(text, sizeof text, "EXCEPTION %08x trap %u at %08x eflags %08x depth=%u info=%u,%08x,%08x", code,
                 trap, Register(Reg::Eip), Register(Reg::Eflags), depth, parameters, first, second);
        log(text);
    }
    Win98Exceptions::Record(e, record, code, 0, 0, 0);
    Write32(record + 12, Register(Reg::Eip));
    Write32(record + 16, parameters);
    if (parameters > 0) Write32(record + 20, first);
    if (parameters > 1) Write32(record + 24, second);
    // KERNEL32 loads DS and ES with the flat stack selector before it calls
    // the handlers; the context keeps what the faulting code had. AVEWIN32.DLL
    // of AntiVir reads low memory through DS = CS, and the first store of its
    // C++ handler went through that selector, which allows no writing.
    if (Register(Reg::Ss) == 0x10)
    {
        Register(Reg::Ds, 0x10);
        Register(Reg::Es, 0x10);
    }
    const unsigned before_abandoned = ExceptionState().abandoned_callbacks;
    const auto result = Win98Exceptions::Dispatch(e, context, record, trap);
    if (result != Win98Exceptions::Continue || !e.Alive())
    {
        Free(lease);
        if (ExceptionState().abandoned_callbacks != before_abandoned)
        {
            // A handler left through a non-local jump. The guest already
            // stands where it wants to go on, so nothing is restored, and the
            // run did not come back to the faulting instruction, so this is
            // not the repeat the count below guards against.
            fault_repeats = {};
            return state != Failed && state != Exited;
        }
        // An exception nobody handles ends the run, and then the address the
        // guest stumbled over is what the matrix groups by. The dispatcher's
        // own message names the code but not the address.
        if (state == Failed && described && *described)
        {
            const unsigned used = (unsigned)strlen(error);
            if (used + strlen(described) + 2 < sizeof error)
                snprintf(error + used, sizeof error - used, ",%s", described);
        }
        return state != Failed && state != Exited;
    }
    GuestExceptionContext continued;
    if (Read(context, &continued, sizeof continued))
    {
        if (log)
        {
            char text[128];
            snprintf(text, sizeof text, "EXCEPTION handled, continues at %08x esp %08x", continued.d[46],
                     continued.d[49]);
            log(text);
        }
        ContinueContext(context);
    }
    Free(lease);
    return state != Failed && state != Exited;
}
// Windows' KERNEL32 writes the result of LCMapStringA itself, in the
// program's ring; a page of the destination that is only reserved raises an
// access violation there, and a handler that commits the page and continues
// makes the store run again. FTSRCH.DLL builds the word list of Windows
// Help's Find tab so, in memory it reserves and commits on demand. Here the
// call is made by the host: the exception goes down the chain with the
// registers of the gate, and when a handler continues, the thread takes up
// the call again at the gate (Thread::context_redirect), as the store would
// run again.
bool Application::GateAccessViolation(unsigned address, bool write)
{
    auto &thread = threads[current_thread];
    if (pending < Gates || in_fast_gate || thread.context_redirect || !thread.fiber || !thread.fiber->Active())
        return false;
    char described[64];
    snprintf(described, sizeof described, "%s %08x in a call", write ? "write" : "read", address);
    const unsigned before = ExceptionState().abandoned_callbacks;
    const bool continued = DispatchGuestException(0xc0000005u, 0xe, 2, write ? 1 : 0, address, described);
    // Ended, or left through a handler's jump: the gate stays unfinished
    // (Application::Dispatch) and nothing is to be taken up again.
    if (!continued || state == Failed || state == Exited || ExceptionState().abandoned_callbacks != before)
        return true;
    auto &resumed = threads[current_thread];
    resumed.context_redirect = 3;
    resumed.redirect_eip = Register(Reg::Eip);
    resumed.redirect_esp = Register(Reg::Esp);
    resumed.redirect_eax = Register(Reg::Eax);
    return true;
}
// The first megabyte is there in every process of Windows 98, for the virtual
// machines. A null pointer faults because the flat data selector starts above
// it; the flat code selector covers it, and a virus scanner reads the memory
// of DOS through that: PUSH CS, POP DS, REP MOVSB (AVEWIN32.DLL of AntiVir,
// 20480 bytes a time from address 0 on). Neo98 maps nothing at 0, so the
// copy is made here.
bool Application::CopyLowMemory()
{
    constexpr unsigned End = 0x110000;
    const unsigned from = Register(Reg::Esi), to = Register(Reg::Edi), count = Register(Reg::Ecx);
    unsigned char opcode[2] = {};
    if (Win16Process() || from >= End || !count || (Register(Reg::Ds) & 0xffff) != (Register(Reg::Cs) & 0xffff) ||
        (Register(Reg::Eflags) & 0x400) || memory_fault.address < from || memory_fault.address - from >= 4 ||
        !virtual_memory.Access(Register(Reg::Eip), 2, false) || !Read(Register(Reg::Eip), opcode, 2) ||
        opcode[0] != 0xf3 || (opcode[1] != 0xa4 && opcode[1] != 0xa5) || !EnsureSystemVmMemory())
        return false;
    const unsigned size = opcode[1] == 0xa5 ? 4 : 1, room = (End - from) / size, units = count < room ? count : room;
    if (!units || !virtual_memory.Access(to, units * size, true) ||
        !Store(to, system_vm_memory + from, units * size))
        return false;
    Register(Reg::Esi, from + units * size);
    Register(Reg::Edi, to + units * size);
    Register(Reg::Ecx, count - units);
    return true;
}
// Called by Application::Step with the result of uc_emu_start. Answers true
// when the stop was a guest exception that has been delivered, so the thread
// keeps running; false leaves the stop to Check.
bool Application::GuestFault(unsigned code)
{
    if (state == Failed || state == Exited || !cpu)
        return false;
    // Delivering an exception calls guest handlers, and that needs a running
    // fiber, exactly as the RaiseException entry does.
    if (!threads[current_thread].fiber || !threads[current_thread].fiber->Active())
        return false;
    // The code behind an exception handler that left through a non-local jump
    // faults, and no gate or block hook has ended the frame of that handler
    // yet. It ends first; the instruction runs and faults again after that.
    if (code && LeftHandlerFrames())
        return true;
    if (!code && pending_exception.valid)
    {
        const unsigned raised = pending_exception.code;
        pending_exception = {};
        return DispatchGuestException(raised, raised == 0x80000004u ? 1u : 3u, 0, 0, 0, nullptr);
    }
    pending_exception = {};
    // An opcode the processor does not know is trap 6, the "invalid
    // instruction" of Win98's error box (EXCEPTION_ILLEGAL_INSTRUCTION). Only
    // where a runner provides that box (src/x86_fault_box.inc); elsewhere the
    // stop keeps the message the tests read. A handler that continues at the
    // same instruction faults again, bounded like the memory fault below.
    if (code == CpuError::InvalidInstruction && fault_box && !Win16Process())
    {
        const unsigned at = Register(Reg::Eip);
        if (fault_repeats.address == at && fault_repeats.fault == at)
        {
            if (++fault_repeats.count > 8)
            {
                fault_repeats = {};
                return false;
            }
        }
        else
            fault_repeats = {at, at, 1};
        return DispatchGuestException(0xc000001du, 6, 0, 0, 0, nullptr);
    }
    // CLI and STI of a Win32 program. Its threads run at IOPL 0, so the
    // processor stops with a general protection fault, and the VMM answers it
    // for the protected-mode application by virtualizing the interrupt flag:
    // the instruction is passed over and the program goes on. MSO.DLL of
    // Office XP brackets its own InterlockedCompareExchange for Windows 95
    // with CLI and STI (30B25194), and Word ended there.
    if (code == CpuError::Exception && !Win16Process())
    {
        const unsigned at = Register(Reg::Eip);
        unsigned char opcode = 0;
        if (virtual_memory.Access(at, 1, false) && Read(at, &opcode, 1) && (opcode == 0xfa || opcode == 0xfb))
        {
            Register(Reg::Eip, at + 1);
            return true;
        }
    }
    unsigned access = 0;
    if (!code || !memory_fault.valid || !MemoryError(code) || !AccessViolation(memory_fault.type, access))
        return false;
    if (!access && CopyLowMemory())
        return true;
    // A null DS or ES in the 16-bit string functions. A processor answers it
    // with a general protection fault (Win16Interrupt); FEX and Unicorn take
    // the null selector's base of 0 and stop at the page that is not there.
    if (memory_fault.address < 0x10000 &&
        (!(Register(Reg::Ds) & 0xfffc) || !(Register(Reg::Es) & 0xfffc)) && Win16StringFault())
        return true;
    const unsigned faulting = Register(Reg::Eip);
    // A handler that continues at the same instruction without repairing the
    // access faults again. Win98 loops there too; this port stops after a few
    // rounds so a run ends with a report instead of spinning.
    if (fault_repeats.address == faulting && fault_repeats.fault == memory_fault.address)
    {
        if (++fault_repeats.count > 8)
        {
            fault_repeats = {};
            return false;
        }
    }
    else
        fault_repeats = {faulting, memory_fault.address, 1};
    char described[200] = {};
    DescribeMemoryFault(described, sizeof described);
    // The record stays valid: a handler that repairs nothing leaves the run to
    // Check, and that report names the address.
    const unsigned address = memory_fault.address;
    const unsigned size = memory_fault.size ? memory_fault.size : 1;
    const bool continued = DispatchGuestException(0xc0000005u, 0xe, 2, access, address, described);
    // A successful repair is not a repeated failure. A stream may release
    // and reserve the same buffer between reads, committing its pages in SEH.
    // Those independent faults must not exhaust the retry count.
    // Win98's dispatcher continues each handled access violation;
    // the port's loop bound is only for retries that still cannot succeed.
    // Capture the operand before dispatch, since a handler may fault itself.
    if (continued && (Register(Reg::Eip) != faulting ||
                      (access != 8 && virtual_memory.Access(address, size, access == 1))))
        fault_repeats = {};
    return continued;
}
}
