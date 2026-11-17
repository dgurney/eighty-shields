// Guest threads (stack + TEB per host thread), host->guest calls and traps.

#include "rc/runtime.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#else
#include <execinfo.h>
#include <signal.h>
#endif

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

namespace rc {

namespace {

thread_local GuestThread* t_thread = nullptr;
std::atomic<uint32_t> g_next_tid{0x100};
uint32_t g_peb = 0;
std::mutex g_exit_lock;
std::vector<void (*)()> g_exit_fns;
#ifdef CIV3_SHADOW
void (*g_copy_ended)(uint32_t code) = nullptr;
#endif

void setup_peb() {
	static std::once_flag once;
	std::call_once(once, [] {
		g_peb = vm_reserve(0, 0x10000, "peb");
		vm_commit(g_peb, 0x1000);
	});
}

#ifdef _WIN32
void host_backtrace() {
	// The symbols come from the executable's PDB.
	static std::once_flag once;
	static std::mutex lock; // dbghelp is single-threaded
	const HANDLE process = GetCurrentProcess();
	std::call_once(once, [&] {
		SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
		SymInitialize(process, nullptr, TRUE);
	});
	void* frames[48];
	const int nf = CaptureStackBackTrace(0, 48, frames, nullptr);
	std::lock_guard lk(lock);
	alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
	auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
	for (int i = 0; i < nf; ++i) {
		sym->SizeOfStruct = sizeof(SYMBOL_INFO);
		sym->MaxNameLen = 256;
		DWORD64 off = 0;
		const auto addr = reinterpret_cast<DWORD64>(frames[i]);
		if (SymFromAddr(process, addr, &off, sym)) RC_ERROR("  host #%d %s+0x%llx", i, sym->Name, (unsigned long long)off);
		else RC_ERROR("  host #%d %p", i, frames[i]);
	}
}
#else
void host_backtrace() {
	void* frames[48];
	const int nf = backtrace(frames, 48);
	char** syms = backtrace_symbols(frames, nf);
	for (int i = 0; i < nf; ++i) RC_ERROR("  host #%d %s", i, syms ? syms[i] : "?");
	free(syms);
}
#endif

void dump_state(const Cpu& c) {
	RC_ERROR("  eax=%08x ecx=%08x edx=%08x ebx=%08x esp=%08x ebp=%08x esi=%08x edi=%08x",
	         c.eax, c.ecx, c.edx, c.ebx, c.esp, c.ebp, c.esi, c.edi);
	if (vm_is_committed(c.esp, 64)) {
		char line[256];
		int n = 0;
		for (int i = 0; i < 12; ++i) n += snprintf(line + n, sizeof line - n, " %08x", rd32(c.mem, c.esp + 4 * i));
		RC_ERROR("  stack:%s", line);
	}
	host_backtrace();
}

// Guest access violations land in the inaccessible parts of the guest address
// space; report them with the guest's state instead of a bare crash.
void report_fault(uintptr_t addr, const char* what) {
	const auto base = reinterpret_cast<uintptr_t>(mem());
	if (addr >= base && addr - base < (1ull << 32)) {
		RC_ERROR("guest access violation at guest address %08x", static_cast<uint32_t>(addr - base));
		if (t_thread) {
			RC_ERROR("  (registers as of the last call boundary)");
			dump_state(t_thread->cpu);
		}
	} else {
		RC_ERROR("host crash (%s) at %p", what, reinterpret_cast<void*>(addr));
	}
	std::fflush(stderr);
}

#ifdef _WIN32
LONG WINAPI on_fault(EXCEPTION_POINTERS* e) {
	const EXCEPTION_RECORD& r = *e->ExceptionRecord;
	if (r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r.NumberParameters >= 2) {
		report_fault(static_cast<uintptr_t>(r.ExceptionInformation[1]), "access violation");
	} else {
		char what[32];
		std::snprintf(what, sizeof what, "exception %08lx", r.ExceptionCode);
		report_fault(reinterpret_cast<uintptr_t>(r.ExceptionAddress), what);
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

// Fault reports need stack left over when the host stack overflowed.
void install_altstack() {
	ULONG size = 1 << 16;
	SetThreadStackGuarantee(&size);
}
#else
void on_fault(int sig, siginfo_t* info, void*) {
	char what[32];
	std::snprintf(what, sizeof what, "signal %d", sig);
	report_fault(reinterpret_cast<uintptr_t>(info->si_addr), what);
	signal(sig, SIG_DFL);
	raise(sig);
}

// Fault reports need a stack of their own when the host stack overflowed.
void install_altstack() {
	static thread_local std::vector<uint8_t> stack(1 << 16);
	stack_t ss{};
	ss.ss_sp = stack.data();
	ss.ss_size = stack.size();
	sigaltstack(&ss, nullptr);
}
#endif

} // namespace

GuestThread* current_thread() { return t_thread; }
uint32_t current_thread_id() { return t_thread ? t_thread->id : 0; }

GuestThread* attach_thread(uint32_t stack_size, const char* name) {
	if (t_thread) return t_thread;
	setup_peb();
	auto* t = new GuestThread();
	t->id = g_next_tid.fetch_add(4);
	t->name = name ? name : "";
	stack_size = std::max<uint32_t>(stack_size, 0x10000);
	stack_size = (stack_size + 0xFFFF) & ~0xFFFFu;
	t->stack_base = vm_reserve(0, stack_size + 0x10000, "stack");
	if (!t->stack_base) fatal("cannot allocate a guest stack");
	// Leave the lowest 64 KiB uncommitted as a guard.
	vm_commit(t->stack_base + 0x10000, stack_size);
	t->stack_size = stack_size;
	t->teb = vm_reserve(0, 0x10000, "teb");
	vm_commit(t->teb, 0x2000);
	uint8_t* m = mem();
	const uint32_t top = t->stack_base + 0x10000 + stack_size;
	wr32(m, t->teb + 0x00, 0xFFFFFFFF);   // SEH chain: end
	wr32(m, t->teb + 0x04, top);          // stack base
	wr32(m, t->teb + 0x08, t->stack_base + 0x10000); // stack limit
	wr32(m, t->teb + 0x18, t->teb);       // self
	wr32(m, t->teb + 0x20, 0x1000);       // process id
	wr32(m, t->teb + 0x24, t->id);        // thread id
	wr32(m, t->teb + 0x30, g_peb);        // PEB
	t->cpu.mem = m;
	t->cpu.fs_base = t->teb;
	t->cpu.esp = top - 16;
	t->cpu.thread = t;
	t_thread = t;
#ifdef RC_STACK_AUDIT
	audit::attach(t->stack_base + 0x10000, stack_size);
#endif
	install_altstack();
	RC_DEBUG("attached guest thread %u '%s' (stack %08x-%08x, teb %08x)", t->id, t->name.c_str(),
	         t->stack_base + 0x10000, top, t->teb);
	return t;
}

void detach_thread() {
	GuestThread* t = t_thread;
	if (!t) return;
	t_thread = nullptr;
#ifdef RC_STACK_AUDIT
	audit::detach();
#endif
	vm_release(t->stack_base);
	vm_release(t->teb);
	delete t;
}

namespace {

// The call guard's fill below `top`, down to the TEB's stack limit: a raw
// write, which leaves the stack audit's record of the bytes as it was.
void scribble(Cpu& c, uint32_t top) {
	if (!guest_call_scribble) return;
	uint32_t floor;
	std::memcpy(&floor, c.mem + c.fs_base + 8, 4);
	const uint32_t n = top - floor < guest_call_scribble ? top - floor : guest_call_scribble;
	std::memset(c.mem + top - n, 0xa5, n);
}
} // namespace

uint32_t guest_call(Cpu& c, uint32_t addr, std::initializer_list<uint32_t> args, CallConv cc) {
	const uint32_t saved_esp = c.esp;
	scribble(c, saved_esp);
	// Keep guest-visible register conventions: callee-saved registers are
	// preserved by the guest; caller-saved ones may be clobbered.
	const uint32_t ebx = c.ebx, esi = c.esi, edi = c.edi, ebp = c.ebp;
	for (auto it = args.end(); it != args.begin();) {
		--it;
		c.esp -= 4;
		wr32(c.mem, c.esp, *it);
	}
	c.esp -= 4;
	wr32(c.mem, c.esp, return_to_host);
	call_indirect(c, addr);
	if (cc == CallConv::cdecl_) c.esp += 4 * static_cast<uint32_t>(args.size());
#ifdef RC_STACK_AUDIT
	audit::freed(c.esp);
#endif
	if (c.esp != saved_esp) {
		// The host used the wrong calling convention or argument count for
		// this callback; the guest has already read the wrong arguments.
		RC_ERROR("guest call to %08x: esp %08x, expected %08x", addr, c.esp, saved_esp);
		trap(c, addr, "stack imbalance after a call into guest code");
	}
	c.ebx = ebx; c.esi = esi; c.edi = edi; c.ebp = ebp;
	scribble(c, saved_esp);
	return c.eax;
}

uint32_t guest_call(uint32_t addr, std::initializer_list<uint32_t> args, CallConv cc) {
	GuestThread* t = t_thread;
	if (!t) fatal("guest_call from a thread with no guest state");
	return guest_call(t->cpu, addr, args, cc);
}

// The instrumented build of profile-guided optimisation (CIV3_PGO_GENERATE,
// CMakeLists.txt) writes its profile at exit, which _Exit skips: process_exit
// writes it first. On Linux the writers are weak, null in every other build,
// and the call is in every build, because GCC refuses a profile of a function
// whose code differs from the one it reads it into; Clang only ignores that
// function's profile, so elsewhere the call is in the instrumented build alone.
#if defined(__linux__)
extern "C" int __llvm_profile_write_file(void) __attribute__((weak));
extern "C" void __gcov_dump(void) __attribute__((weak));
static void write_profile() {
	if (__llvm_profile_write_file) __llvm_profile_write_file();
	if (__gcov_dump) __gcov_dump();
}
#elif defined(CIV3_PGO_GENERATE) && defined(__clang__)
extern "C" int __llvm_profile_write_file(void);
static void write_profile() { __llvm_profile_write_file(); }
#else
static void write_profile() {}
#endif

void at_process_exit(void (*fn)()) {
	std::lock_guard lk(g_exit_lock);
	g_exit_fns.push_back(fn);
}

void process_exit(uint32_t code) {
#ifdef CIV3_SHADOW
	if (g_copy_ended) g_copy_ended(code);
#endif
	RC_INFO("guest process exit, code %u", code);
	{
		std::lock_guard lk(g_exit_lock);
		for (auto fn : g_exit_fns) fn();
	}
	std::fflush(stderr);
	write_profile();
	std::_Exit(static_cast<int>(code));
}

#ifdef CIV3_SHADOW
bool in_shadow_copy() { return g_copy_ended != nullptr; }

void enter_shadow_copy(void (*ended)(uint32_t code)) { g_copy_ended = ended; }
#endif

void install_fault_handler() {
#ifdef _WIN32
	SetUnhandledExceptionFilter(on_fault);
#else
	struct sigaction sa {};
	sa.sa_sigaction = on_fault;
	sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGSEGV, &sa, nullptr);
	sigaction(SIGBUS, &sa, nullptr);
#endif
	install_altstack();
}

void trap(Cpu& c, uint32_t eip, const char* what) {
	RC_ERROR("guest trap at %08x (thread %u): %s", eip, c.thread ? c.thread->id : 0, what);
	if (const char* n = thunk_name(eip)) RC_ERROR("  (%08x is the host function %s)", eip, n);
	dump_state(c);
	std::fflush(stderr);
	std::abort();
}

} // namespace rc
