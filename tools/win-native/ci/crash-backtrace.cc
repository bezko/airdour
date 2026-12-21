// crash-backtrace.cc -- run a program as a debugged child and print a
// symbolized stack trace when it dies of an access violation or another
// hard exception.
//
//   crash-backtrace <exe> [args...]
//
// The child's exit code is returned. Only dbghelp is used (no debugger
// installation needed); PDBs are located through the paths embedded in the
// binaries, so run it next to the tree that built them. C++ exceptions,
// breakpoints and OutputDebugString events are passed through to the child.
//
// Build: cl /nologo /EHsc /O2 /std:c++17 crash-backtrace.cc /link dbghelp.lib

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <psapi.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "dbghelp.lib")

namespace {

void wout (std::wstring const& s) {
	fputws (s.c_str (), stdout);
	fflush (stdout);
}

std::wstring hex (DWORD64 v) {
	wchar_t buf[32];
	swprintf (buf, 32, L"0x%llx", v);
	return buf;
}

struct Module {
	DWORD64 base;
	DWORD64 size;
	std::wstring name; /* file name */
	std::wstring path;
};
std::vector<Module> modules;

/* dbghelp does not see modules a debugged child loaded after SymInitialize,
   so read the loader's module list ourselves and register each one. */
void load_modules (HANDLE process) {
	modules.clear ();
	HMODULE mods[4096];
	DWORD needed = 0;
	if (!K32EnumProcessModules (process, mods, sizeof (mods), &needed)) {
		wout (L"EnumProcessModules failed: " + hex (GetLastError ()) + L"\n");
		return;
	}
	int loaded = 0;
	for (DWORD i = 0; i < needed / sizeof (HMODULE); ++i) {
		wchar_t path[MAX_PATH];
		MODULEINFO mi;
		if (!K32GetModuleFileNameExW (process, mods[i], path, MAX_PATH) || !K32GetModuleInformation (process, mods[i], &mi, sizeof (mi))) {
			continue;
		}
		Module m;
		m.base = (DWORD64)mi.lpBaseOfDll;
		m.size = mi.SizeOfImage;
		m.path = path;
		size_t const slash = m.path.find_last_of (L"\\/");
		m.name = slash == std::wstring::npos ? m.path : m.path.substr (slash + 1);
		modules.push_back (m);
		if (SymLoadModuleExW (process, NULL, path, NULL, m.base, (DWORD)m.size, NULL, 0)) {
			++loaded;
		} else if (loaded == 0 && i > 0) {
			wout (L"SymLoadModuleEx " + m.path + L" failed: " + hex (GetLastError ()) + L"\n");
		}
	}
	wout (L"modules: " + std::to_wstring (modules.size ()) + L" enumerated, " + std::to_wstring (loaded) + L" registered\n");
}

/* file name of the module containing addr, and the offset inside it */
std::wstring module_of (DWORD64 addr, DWORD64& offset) {
	offset = 0;
	for (Module const& m : modules) {
		if (addr >= m.base && addr < m.base + m.size) {
			offset = addr - m.base;
			return m.name;
		}
	}
	return L"?";
}

void list_modules () {
	for (Module const& m : modules) {
		wout (L"  " + hex (m.base) + L"  " + m.path + L"\n");
	}
}

void report (HANDLE process, DWORD tid, EXCEPTION_RECORD const& rec) {
	load_modules (process);

	HANDLE const thread = OpenThread (THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
	CONTEXT ctx;
	memset (&ctx, 0, sizeof (ctx));
	ctx.ContextFlags = CONTEXT_FULL;
	if (!thread || !GetThreadContext (thread, &ctx)) {
		wout (L"GetThreadContext failed: " + hex (GetLastError ()) + L"\n");
		if (thread) {
			CloseHandle (thread);
		}
		return;
	}

	std::wstring what = L"?";
	if (rec.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec.NumberParameters >= 2) {
		wchar_t const* kind = rec.ExceptionInformation[0] == 0 ? L"read" : rec.ExceptionInformation[0] == 1 ? L"write" : rec.ExceptionInformation[0] == 8 ? L"DEP-execute" : L"access";
		what = std::wstring (kind) + L" at " + hex (rec.ExceptionInformation[1]);
	} else {
		wchar_t buf[64];
		swprintf (buf, 64, L"%lu parameters", rec.NumberParameters);
		what = buf;
	}

	DWORD64 off = 0;
	std::wstring const where = module_of ((DWORD64)rec.ExceptionAddress, off);
	wout (L"exception " + hex (rec.ExceptionCode) + L" (" + what + L") at " + where + L"+" + hex (off) + L"\n");
	wout (L"rax=" + hex (ctx.Rax) + L" rbx=" + hex (ctx.Rbx) + L" rcx=" + hex (ctx.Rcx) + L" rdx=" + hex (ctx.Rdx) + L" rsi=" + hex (ctx.Rsi) + L" rdi=" + hex (ctx.Rdi) + L"\n");
	wout (L"r8=" + hex (ctx.R8) + L" r9=" + hex (ctx.R9) + L" r10=" + hex (ctx.R10) + L" r11=" + hex (ctx.R11) + L" r12=" + hex (ctx.R12) + L" r13=" + hex (ctx.R13) + L" r14=" + hex (ctx.R14) + L" r15=" + hex (ctx.R15) + L"\n");
	wout (L"rbp=" + hex (ctx.Rbp) + L" rsp=" + hex (ctx.Rsp) + L" rip=" + hex (ctx.Rip) + L" eflags=" + hex (ctx.EFlags) + L"\n");

	STACKFRAME64 frame;
	memset (&frame, 0, sizeof (frame));
	frame.AddrPC.Offset = ctx.Rip;
	frame.AddrPC.Mode = AddrModeFlat;
	frame.AddrFrame.Offset = ctx.Rbp;
	frame.AddrFrame.Mode = AddrModeFlat;
	frame.AddrStack.Offset = ctx.Rsp;
	frame.AddrStack.Mode = AddrModeFlat;

	for (int i = 0; i < 96; ++i) {
		if (!StackWalk64 (IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, &ctx, NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL)) {
			break;
		}
		DWORD64 const pc = frame.AddrPC.Offset;
		if (!pc) {
			break;
		}

		std::wstring symbol;
		BYTE buf[sizeof (SYMBOL_INFOW) + 1024 * sizeof (wchar_t)];
		memset (buf, 0, sizeof (buf));
		SYMBOL_INFOW* sym = (SYMBOL_INFOW*)buf;
		sym->SizeOfStruct = sizeof (SYMBOL_INFOW);
		sym->MaxNameLen = 1023;
		DWORD64 disp = 0;
		if (SymFromAddrW (process, pc, &disp, sym)) {
			symbol = sym->Name;
			if (disp) {
				symbol += L"+" + hex (disp);
			}
		}

		DWORD64 moff = 0;
		std::wstring const module = module_of (pc, moff);
		if (symbol.empty ()) {
			symbol = module + L"+" + hex (moff);
		}

		IMAGEHLP_LINEW64 line;
		memset (&line, 0, sizeof (line));
		line.SizeOfStruct = sizeof (line);
		DWORD ldisp = 0;
		std::wstring where;
		if (SymGetLineFromAddrW64 (process, pc, &ldisp, &line)) {
			where = std::wstring (line.FileName) + L":" + std::to_wstring (line.LineNumber);
		}

		wout (L"  #" + std::to_wstring (i) + L" " + symbol + (where.empty () ? L"" : L"  [" + where + L"]") + L"  (" + module + L"+" + hex (moff) + L")\n");
	}
	CloseHandle (thread);
}

} // namespace

int wmain (int argc, wchar_t** argv) {
	if (argc < 2) {
		wout (L"usage: crash-backtrace <exe> [args...]\n");
		return 2;
	}

	std::wstring cmd = L"\"" + std::wstring (argv[1]) + L"\"";
	for (int i = 2; i < argc; ++i) {
		cmd += L" " + std::wstring (argv[i]);
	}
	std::vector<wchar_t> cmdbuf (cmd.begin (), cmd.end ());
	cmdbuf.push_back (0);

	STARTUPINFOW si;
	memset (&si, 0, sizeof (si));
	si.cb = sizeof (si);
	PROCESS_INFORMATION pi;
	memset (&pi, 0, sizeof (pi));

	if (!CreateProcessW (argv[1], cmdbuf.data (), NULL, NULL, FALSE, DEBUG_ONLY_THIS_PROCESS, NULL, NULL, &si, &pi)) {
		wout (L"CreateProcess failed: " + hex (GetLastError ()) + L"\n");
		return 2;
	}

	SymSetOptions (SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
	{
		wchar_t dbg[MAX_PATH] = L"";
		HMODULE hm = GetModuleHandleW (L"dbghelp.dll");
		if (hm) {
			GetModuleFileNameW (hm, dbg, MAX_PATH);
		}
		wout (L"dbghelp: " + std::wstring (dbg) + L"\n");
	}
	if (!SymInitializeW (pi.hProcess, NULL, FALSE)) {
		wout (L"SymInitialize failed: " + hex (GetLastError ()) + L"\n");
	}

	bool reported = false;
	DWORD exit_code = STILL_ACTIVE;
	DEBUG_EVENT ev;
	while (WaitForDebugEvent (&ev, INFINITE)) {
		DWORD status = DBG_CONTINUE;
		if (ev.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) {
			EXCEPTION_DEBUG_INFO const& e = ev.u.Exception;
			DWORD const code = e.ExceptionRecord.ExceptionCode;
			bool const cpp_exception = code == 0xE06D7363;
			bool const soft = cpp_exception || code == EXCEPTION_SINGLE_STEP || code == 0x4001000A || code == 0x40010006;
			if (soft) {
				/* hand it to the child's own handlers */
				status = cpp_exception ? DBG_EXCEPTION_NOT_HANDLED : DBG_CONTINUE;
			} else if (code == EXCEPTION_BREAKPOINT) {
				/* loader breakpoint */
				status = DBG_CONTINUE;
			} else if (e.dwFirstChance) {
				wout (L"=== first-chance exception in thread " + std::to_wstring (ev.dwThreadId) + L" ===\n");
				report (pi.hProcess, ev.dwThreadId, e.ExceptionRecord);
				reported = true;
				status = DBG_EXCEPTION_NOT_HANDLED;
			} else {
				wout (L"=== unhandled exception in thread " + std::to_wstring (ev.dwThreadId) + L" ===\n");
				if (!reported) {
					report (pi.hProcess, ev.dwThreadId, e.ExceptionRecord);
				}
				reported = true;
				status = DBG_EXCEPTION_NOT_HANDLED;
			}
		} else if (ev.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT) {
			exit_code = ev.u.ExitProcess.dwExitCode;
			ContinueDebugEvent (ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
			break;
		} else if (ev.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT) {
			if (ev.u.CreateProcessInfo.hFile) {
				CloseHandle (ev.u.CreateProcessInfo.hFile);
			}
		} else if (ev.dwDebugEventCode == LOAD_DLL_DEBUG_EVENT) {
			if (ev.u.LoadDll.hFile) {
				CloseHandle (ev.u.LoadDll.hFile);
			}
		}
		ContinueDebugEvent (ev.dwProcessId, ev.dwThreadId, status);
	}

	if (reported) {
		wout (L"=== loaded modules ===\n");
		list_modules ();
	}
	wout (L"=== child exit code " + hex (exit_code) + L" ===\n");

	SymCleanup (pi.hProcess);
	CloseHandle (pi.hThread);
	CloseHandle (pi.hProcess);
	return (int)exit_code;
}
