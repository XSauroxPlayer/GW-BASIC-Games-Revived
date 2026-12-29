"""Runs BASIC programs with the original GWBASIC.EXE in DOSBox Staging, on a hidden desktop, muted.

python tools/run_dosbox.py <seconds> <folder with GWBASIC.EXE> <program[.BAS]> [cycles]
300 cycles is about an 8088 at 4.77 MHz. The run ends when the program executes SYSTEM.
DOSBox is a copy in scratch/dosbox.
"""
import os
import sys

import hidden_run as h

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
seconds, folder, prog = float(sys.argv[1]), os.path.abspath(sys.argv[2]), sys.argv[3]
cycles = sys.argv[4] if len(sys.argv) > 4 else '300'
conf = os.path.join(folder, prog.split('.')[0] + '.conf')
with open(conf, 'w', newline='\r\n') as f:
    f.write('''[sdl]
fullscreen = false
output = texturenb
[dosbox]
machine = cga
memsize = 1
[cpu]
core = normal
cputype = 386
cpu_cycles = %s
cpu_cycles_protected = %s
[mixer]
nosound = true
mute = true
[autoexec]
mount c "%s"
c:
gwbasic %s
exit
''' % (cycles, cycles, folder, prog))
sys.stdout.flush()
process, job, pid = h.start(os.path.join(root, 'scratch', 'dosbox'), 'dosbox.exe',
                            ['-noprimaryconf', '-nolocalconf', '-conf', conf, '-noconsole'])
ended = h.k.WaitForSingleObject(process, int(seconds * 1000)) == 0
h.k.TerminateJobObject(job, 1)
print(prog, 'ended' if ended else 'closed at the time limit')
