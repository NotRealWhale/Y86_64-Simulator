"""Show real C-simulator snapshots for presentation; no CPU logic lives here."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('program', type=Path)
    parser.add_argument('--summary', action='store_true',
                        help='show calls, returns, loop decrements, and final state')
    args = parser.parse_args()
    root = Path(__file__).resolve().parent
    executable = root / ('cpu.exe' if sys.platform == 'win32' else 'cpu')
    if not executable.exists():
        parser.error('Simulator missing. Build it first with make in Ubuntu.')
    try:
        source = args.program.read_text(encoding='utf-8')
        result = subprocess.run([str(executable)], input=source, text=True,
                                capture_output=True, check=True, timeout=5)
        states = json.loads(result.stdout)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f'Demo failed: {error}\n')

    instructions = {}
    for line in source.splitlines():
        match = re.match(r'\s*0x([0-9a-fA-F]+):\s*([0-9a-fA-F]+)\s*\|\s*(.*)', line)
        if match:
            instructions[int(match[1], 16)] = match[3].split('#')[0].strip()
    if not states:
        parser.exit(1, 'Simulator returned no states.\n')
    print(f'Program: {args.program.name}   snapshots: {len(states)} (including halt)')
    print('Addresses and RAX/RSP are hexadecimal. Each row is AFTER one instruction.')
    print(f'{"STEP":>4}  {"PC before -> after":<20} {"RAX":>14} {"RSI":>3} {"RSP":>6}  {"ZF":>2}  INSTRUCTION')
    before = 0
    for step, state in enumerate(states, 1):
        instruction = instructions.get(before, '(see .yo source)')
        show = (not args.summary or state['STAT'] != 1 or
                re.search(r'\b(call|ret|subq)\b', instruction))
        if show:
            reg = state['REG']
            transition = f'0x{before:03X} -> 0x{state["PC"]:03X}'
            print(f'{step:4}  {transition:<20} {reg["rax"]:#014x} {reg["rsi"]:3} '
                  f'{reg["rsp"]:#06x}  {state["CC"]["ZF"]:2}  {instruction}')
        before = state['PC']
    final = states[-1]
    status = {1: 'AOK', 2: 'HLT', 3: 'ADR', 4: 'INS'}.get(final['STAT'], '?')
    print(f'FINAL: PC=0x{final["PC"]:03X}  RAX=0x{final["REG"]["rax"]:X}  '
          f'RSP=0x{final["REG"]["rsp"]:X}  RSI={final["REG"]["rsi"]}  STAT={status}')
    return 0 if final['STAT'] == 2 else 1


if __name__ == '__main__':
    sys.exit(main())
