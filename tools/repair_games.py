"""The repairs of the program files of the floppy, used by build.py.
Some copies on the floppy were damaged: characters above 127 lost their high bit, and the like. Those repairs
never change the length of a file, and each one checks the bytes it replaces. 747 lacked three lines."""
import re
import struct

GAMES = '747 ARTILL BJ BREAK DONKEY HOPPER OTHELLO PONG SNAKE STARLANE VAMPIRE'.split()

# (what the file has, what it must have, how many times)
ARTILL = [(b'\xfe\x9d', b'WN', 3)]              # an array named WINDOW, a reserved word of the later GW-BASIC
VAMPIRE = [(b' \xf0laying a', b' playing a', 1)]
PONG = [
    (b'"IM"', b'"\xc9\xcd"', 1), (b'"M"', b'"\xcd"', 2), (b'"M;"', b'"\xcd\xbb"', 1),    # the frame of the title
    (b'" :"', b'" \xba"', 1), (b'":"', b'"\xba"', 1), (b'" HM"', b'" \xc8\xcd"', 1), (b'"<"', b'"\xbc"', 1),
    (b'"h"', b'"\xe8"', 1),
    (b'"2"', b'"\xb2"', 3),                      # the target: the game looks for character 178
    # line 6205, POKE 106,0: it empties the keyboard just before each look at it, and the title lost most keys
    (b'\x3d\x18\x98 \x0f\x6a,\x11', b'\x3d\x18\x98 \x0f\x69,\x11', 1),
]
# line 1510, after "HAI VINTO", GOTO 840: it took the last move for a new one ("MOSSA ERRATA") and never offered
# another game, as line 1500 does for a draw with GOTO 1530
OTHELLO = [(b'"HAI VINTO": \x89 \x0e\x48\x03', b'"HAI VINTO": \x89 \x0e\xfa\x05', 1)]
REPAIRS = {'ARTILL': ARTILL, 'OTHELLO': OTHELLO, 'VAMPIRE': VAMPIRE, 'PONG': PONG}
# 747 was typed from the magazine and never finished: its airspeed stayed at 0, so that no key answered on the
# runway and the take-off always failed, and the program stopped at the first turn of the climb. Reconstructed:
LINES_747 = [
    (11270, 11272, b'ZS\xe7\xff\x9f(AS)'),                                      # ZS=FIX(AS)
    (12094, 12096, b'\x8b ZS\xe6\x1c\x7c\x01 \xcd ZS\xe7\x1c\x7c\x01'),          # IF ZS>380 THEN ZS=380
    (12096, 12098, b'\x89 \x0e' + struct.pack('<H', 10310)),                    # GOTO 10310
]
BJ_FRAME = bytes.maketrans(b'UMQ83TOF5', bytes([0xD5, 0xCD, 0xD1, 0xB8, 0xB3, 0xD4, 0xCF, 0xC6, 0xB5]))


def replace(data, repairs):
    for old, new, count in repairs:
        assert len(old) == len(new) and data.count(old) == count, (old, data.count(old))
        data = data.replace(old, new)
    return data


def blackjack(data):
    lines = data.split(b'\r\n')
    done = 0
    for i, line in enumerate(lines):
        number = line.split(b' ')[0]
        if number in (b'3440', b'3450', b'3460', b'3470', b'3490'):
            lines[i] = re.sub(rb'"[UMQ83TOF5]+"', lambda m: m.group().translate(BJ_FRAME), line)
            done += 1
        if number == b'3700':
            lines[i] = replace(line, [(b'"NNNNN"', b'"' + b'\xce' * 5 + b'"', 1)])
            done += 1
    assert done == 6, done
    return b'\r\n'.join(lines)


def add_lines(data, new_lines):
    """Adds lines to a program saved in the compact form: link, number, text, 0 for each line."""
    out, new, at = data[:1], list(new_lines), 1
    while data[at:at + 2] != b'\0\0':
        # Each line's link is the address of the next one: its length, as the numbers in the text may hold zeros.
        link, number = struct.unpack('<HH', data[at:at + 4])
        end = data.index(b'\0', at + 4) + 1 if at == 1 else at + link - before
        assert end > at + 4 and data[end - 1] == 0, number
        out += data[at:end]
        while new and new[0][0] == number:
            _, number, text = new.pop(0)
            out += struct.pack('<HH', link, number) + text + b'\0'
        at, before = end, link
    assert not new
    return out + data[at:]


def repaired(name, data):
    """The program file of a game with its damaged characters put right."""
    if name == 'BJ': return blackjack(data)
    if name == '747': return add_lines(data, LINES_747)
    return replace(data, REPAIRS.get(name, []))
