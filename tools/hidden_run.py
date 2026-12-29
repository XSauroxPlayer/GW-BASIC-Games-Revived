"""Runs a program on a hidden desktop of its own, so that nothing it does appears on the user's screen.

python tools/hidden_run.py <seconds> <folder> <exe> [arguments...]
Ends with the program, or closes it (and its children) after <seconds>.
"""
import ctypes as C
import ctypes.wintypes as W
import os
import subprocess
import sys
import time

k = C.WinDLL('kernel32', use_last_error=True)
u = C.WinDLL('user32', use_last_error=True)


class STARTUPINFO(C.Structure):
    _fields_ = [('cb', W.DWORD), ('r', W.LPWSTR), ('desktop', W.LPWSTR), ('title', W.LPWSTR), ('x', W.DWORD),
                ('y', W.DWORD), ('w', W.DWORD), ('h', W.DWORD), ('cw', W.DWORD), ('ch', W.DWORD), ('fill', W.DWORD),
                ('flags', W.DWORD), ('show', W.WORD), ('r2', W.WORD), ('r3', C.c_void_p), ('i', W.HANDLE),
                ('o', W.HANDLE), ('e', W.HANDLE)]


class PROCESS_INFORMATION(C.Structure):
    _fields_ = [('process', W.HANDLE), ('thread', W.HANDLE), ('pid', W.DWORD), ('tid', W.DWORD)]


u.CreateDesktopW.restype = W.HANDLE
u.CreateDesktopW.argtypes = [W.LPCWSTR, C.c_void_p, C.c_void_p, W.DWORD, W.DWORD, C.c_void_p]
k.CreateJobObjectW.restype = W.HANDLE
k.CreateJobObjectW.argtypes = [C.c_void_p, W.LPCWSTR]
k.AssignProcessToJobObject.argtypes = [W.HANDLE, W.HANDLE]
k.TerminateJobObject.argtypes = [W.HANDLE, W.UINT]
k.TerminateProcess.argtypes = [W.HANDLE, W.UINT]
k.ResumeThread.argtypes = [W.HANDLE]
k.WaitForSingleObject.argtypes = [W.HANDLE, W.DWORD]
k.CreateProcessW.argtypes = [W.LPCWSTR, W.LPWSTR, C.c_void_p, C.c_void_p, W.BOOL, W.DWORD, C.c_void_p, W.LPCWSTR,
                             C.POINTER(STARTUPINFO), C.POINTER(PROCESS_INFORMATION)]


def start(folder, exe, args, desktop='BasicTest'):
    """Starts exe on the hidden desktop; returns (process handle, job handle, pid)."""
    if not u.CreateDesktopW(desktop, None, None, 0, 0x10000000, None):  # GENERIC_ALL; never switched to
        sys.exit('CreateDesktop failed: %d' % C.get_last_error())
    si = STARTUPINFO(cb=C.sizeof(STARTUPINFO), desktop=desktop)
    pi = PROCESS_INFORMATION()
    path = os.path.abspath(os.path.join(folder, exe))
    cmd = C.create_unicode_buffer(subprocess.list2cmdline([path] + args))
    job = k.CreateJobObjectW(None, None)
    CREATE_SUSPENDED, BELOW_NORMAL = 4, 0x4000
    if not k.CreateProcessW(path, cmd, None, None, False, CREATE_SUSPENDED | BELOW_NORMAL, None,
                            os.path.abspath(folder), C.byref(si), C.byref(pi)):
        sys.exit('CreateProcess failed: %d' % C.get_last_error())
    if not job or not k.AssignProcessToJobObject(job, pi.process):
        k.TerminateProcess(pi.process, 1)
        sys.exit('no job object: not started')
    k.ResumeThread(pi.thread)
    return pi.process, job, pi.pid


if __name__ == '__main__':
    process, job, pid = start(sys.argv[2], sys.argv[3], sys.argv[4:])
    t = time.time()
    done = k.WaitForSingleObject(process, int(float(sys.argv[1]) * 1000)) == 0
    print('after %.1f s: %s' % (time.time() - t, 'ended' if done else 'still running, closed'))
    k.TerminateJobObject(job, 1)
