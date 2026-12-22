// Swaps a downloaded update in before the engine opens any of its files, and swaps the old version back if the new one won't start.
// Runs before main(), so it uses only the operating system: no engine code, no engine memory. FDSUpdate prepares everything in <game>/update.
#include "CoreMinimal.h"
#if !WITH_EDITOR && (PLATFORM_LINUX || PLATFORM_WINDOWS)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
using FCh = wchar_t;
#define DS_L(X) L##X
#else
#include <errno.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
using FCh = char;
#define DS_L(X) X
#endif

namespace DSBoot
{
constexpr int Max = 2048; static FCh Root[Max], Exe[Max];
#if PLATFORM_WINDOWS
static bool Is(const FCh* P) { return GetFileAttributesW(P) != INVALID_FILE_ATTRIBUTES; }
static bool Rename(const FCh* A, const FCh* B) { return MoveFileExW(A, B, 0) != 0; }
static void Kill(const FCh* P) { DeleteFileW(P); }
static void Dir(const FCh* P) { CreateDirectoryW(P, nullptr); }
static FILE* Open(const FCh* P, const FCh* M) { FILE* F = nullptr; _wfopen_s(&F, P, M); return F; }
static void Join(FCh* O, const FCh* A, const char* B) { int I = 0; while (A[I] && I < Max - 1) { O[I] = A[I]; ++I; } for (int J = 0; B[J] && I < Max - 1; ++J) O[I++] = B[J] == '/' ? L'\\' : FCh(B[J]); O[I] = 0; }
#else
static bool Is(const FCh* P) { struct stat S; return lstat(P, &S) == 0; }
static bool Rename(const FCh* A, const FCh* B) { return rename(A, B) == 0; }
static void Kill(const FCh* P) { unlink(P); }
static void Dir(const FCh* P) { mkdir(P, 0755); }
static FILE* Open(const FCh* P, const FCh* M) { return fopen(P, M); }
static void Join(FCh* O, const FCh* A, const char* B) { snprintf(O, Max, "%s%s", A, B); }
#endif
static void Parents(FCh* P, int From) { for (int I = From; P[I]; ++I) if (P[I] == '/' || P[I] == '\\') { const FCh C = P[I]; P[I] = 0; Dir(P); P[I] = C; } }
static int Len(const FCh* P) { int N = 0; while (P[N]) ++N; return N; }
/** Moves A to B, making B's folders. Nothing to move, or B already there from an interrupted try, is fine. */
static bool Shift(const FCh* A, FCh* B) { if (!Is(A)) return true; if (Is(B)) return false; Parents(B, Len(Root) + 1); return Rename(A, B); }
static bool Safe(const char* P) { if (!P[0] || P[0] == '/' || strstr(P, "..") || strchr(P, ':') || strchr(P, '\\')) return false; for (; *P; ++P) if (*P < 32 || *P > 126) return false; return true; }

struct FList { char* Text = nullptr; char* Line[4096]; int Num = 0; };
static FList List;
static bool ReadList(const FCh* P)
{
	List.Num = 0; FILE* F = Open(P, DS_L("rb")); if (!F) return false; static char Buf[512 * 1024]; const size_t N = fread(Buf, 1, sizeof(Buf) - 1, F); fclose(F); Buf[N] = 0; bool bEnd = false;
	for (char* C = Buf; *C; ) { char* E = C; while (*E && *E != '\n') ++E; const bool bMore = *E == '\n'; *E = 0; if (!strcmp(C, "end")) { bEnd = true; break; } if (*C) { if (List.Num >= 4096 || !Safe(C + (*C == '-'))) return false; List.Line[List.Num++] = C; } if (!bMore) break; C = E + 1; }
	return bEnd && List.Num > 0;                 // "end" is written last, so a cut-off list is never used
}
static void Paths(int I, FCh* Live, FCh* New, FCh* Old)
{
	const char* R = List.Line[I]; if (*R == '-') ++R; static char T[Max]; snprintf(T, Max, "/%s", R); Join(Live, Root, T); snprintf(T, Max, "/update/new/%s", R); Join(New, Root, T); snprintf(T, Max, "/update/old/%s", R); Join(Old, Root, T);
}
static void Back()                              // the old version returns; the new files are thrown away
{
	static FCh L[Max], N[Max], O[Max]; for (int I = List.Num - 1; I >= 0; --I) { Paths(I, L, N, O); const bool bOld = Is(O); if (List.Line[I][0] != '-' && Is(L) && !Is(N) && !Shift(L, N)) continue; if (bOld && !Is(L)) Rename(O, L); }
}
static bool Forward()
{
	static FCh L[Max], N[Max], O[Max];
	for (int I = 0; I < List.Num; ++I) { Paths(I, L, N, O); if (List.Line[I][0] == '-') { if (Is(O)) continue; if (!Shift(L, O)) return false; continue; } if (!Is(N)) { if (Is(L)) continue; return false; } if (Is(L) && !Is(O) && !Shift(L, O)) return false; if (Is(L)) return false; Parents(L, Len(Root) + 1); if (!Rename(N, L)) return false; }
	return true;
}
static void Again()
{
#if PLATFORM_WINDOWS
	STARTUPINFOW S = {}; S.cb = sizeof(S); PROCESS_INFORMATION P = {}; static wchar_t C[32768]; wcsncpy_s(C, GetCommandLineW(), _TRUNCATE); if (CreateProcessW(Exe, C, nullptr, nullptr, 0, 0, nullptr, nullptr, &S, &P)) { CloseHandle(P.hThread); CloseHandle(P.hProcess); TerminateProcess(GetCurrentProcess(), 0); }
#else
	static char Buf[65536]; static char* Args[512]; int N = 0; FILE* F = fopen("/proc/self/cmdline", "rb"); if (!F) return; const size_t L = fread(Buf, 1, sizeof(Buf) - 1, F); fclose(F); for (size_t I = 0; I < L && N < 511; I += strlen(Buf + I) + 1) Args[N++] = Buf + I; Args[N] = nullptr; execv(Exe, Args);
#endif
}
static void Wait()                              // "Restart to update" passes the closing game's process id
{
#if PLATFORM_WINDOWS
	const wchar_t* A = wcsstr(GetCommandLineW(), L"-DSWait="); if (!A) return; if (HANDLE H = OpenProcess(SYNCHRONIZE, 0, DWORD(_wtoi(A + 8)))) { WaitForSingleObject(H, 30000); CloseHandle(H); }
#else
	static char Buf[65536]; FILE* F = fopen("/proc/self/cmdline", "rb"); if (!F) return; const size_t L = fread(Buf, 1, sizeof(Buf) - 1, F); fclose(F); for (size_t I = 0; I < L; I += strlen(Buf + I) + 1) if (!strncmp(Buf + I, "-DSWait=", 8)) { const int Pid = atoi(Buf + I + 8); for (int T = 0; Pid > 1 && T < 300 && kill(Pid, 0) == 0; ++T) usleep(100000); }
#endif
}
struct FRun
{
	FRun()
	{
#if PLATFORM_WINDOWS
		if (!GetModuleFileNameW(nullptr, Exe, Max)) return;
#else
		const ssize_t N = readlink("/proc/self/exe", Exe, Max - 1); if (N <= 0) return; Exe[N] = 0;
#endif
		int I = Len(Exe); for (int Up = 0; Up < 4; ++Up) { while (I > 0 && Exe[--I] != '/' && Exe[I] != '\\') {} } if (I < 2) return; for (int J = 0; J < I; ++J) Root[J] = Exe[J]; Root[I] = 0;      // <game>/DeadSeason/Binaries/<platform>/<exe>
		static FCh Plan[Max], Done[Max], Tries[Max], Bad[Max]; Join(Plan, Root, "/update/plan.txt"); Join(Done, Root, "/update/applied.txt"); Join(Tries, Root, "/update/tries"); Join(Bad, Root, "/update/failed");
		const bool bDone = Is(Done); if (!bDone && !Is(Plan)) return; Wait();
		if (bDone)
		{
			long T = 0; if (FILE* F = Open(Tries, DS_L("ab"))) { fputc('x', F); fflush(F); T = ftell(F); fclose(F); } if (T <= 2) return;      // two starts that never reached the title screen
			if (ReadList(Done)) Back(); Kill(Done); Kill(Tries); if (FILE* F = Open(Bad, DS_L("wb"))) fclose(F); Again(); return;
		}
		Kill(Tries); if (!ReadList(Plan)) { Kill(Plan); return; } if (Forward()) { if (Rename(Plan, Done)) Again(); } else Back();
	}
};
static FRun Run;
}
#endif
