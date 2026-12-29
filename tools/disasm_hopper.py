"""Disassembles the 232 bytes of machine code that HOPPER.BAS keeps in its DATA lines 620-660 (needs capstone)."""
import re
import sys

import capstone

text = open(sys.argv[1], encoding='latin-1').read()
code = bytes(int(n) for line in re.findall(r'^6[2-6]0 DATA (.*)$', text, re.M) for n in line.strip().split(','))
print(len(code), 'bytes; table of lane shifts:', list(code[5:18]))
for start, end in ((0, 2), (20, len(code))):
    for i in capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16).disasm(code[start:end], start):
        print('%04X  %-14s %s %s' % (i.address, i.bytes.hex(), i.mnemonic, i.op_str))
