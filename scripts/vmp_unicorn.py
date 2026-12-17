"""VMProtect decrypt-stub tools for the 249798 image (capstone + unicorn).

The ref Universal tool ships unicorn.dll next to it and its Marathon log shows
working bone ESP on build 249798, so VMP-protected globals ("world pointer"
etc.) are expected to be resolved by emulating their tiny decrypt stubs.

Two layers:
  * walk_constant(rva) - fast path (same idea as the user's ExtractConstantByRVA):
    follow JMP rel32 / LEA rip-relative chains and return the first
    `mov rax, imm64`; returns (value, steps) or None.
  * emulate(rva, rcx=..., rdx=..., r8=..., r9=...) - full unicorn emulation:
    maps the image at 0x7FF72D360000 (the 249798 module base) plus a stack,
    runs from rva until `ret` / max instruction count, returns RAX. Handles
    XOR/ADD/ROR constant chains the simple walker cannot.

Usage:
  python scripts/vmp_unicorn.py 0x<RVA> [rcx rdx r8 r9]   # emulate stub at RVA
  python scripts/vmp_unicorn.py --walk 0x<RVA>            # fast-chain walker
  python scripts/vmp_unicorn.py --selftest                # synthetic stub tests
"""
import os
import struct
import sys

from capstone import Cs, CS_ARCH_X86, CS_MODE_64

HERE = os.path.dirname(os.path.abspath(__file__))
IMG = os.path.join(HERE, '..', 'scout-out', 'marathon-249798.img')
BASE = 0x7FF72D360000
STACK = 0x7FF7F0000000
STACK_SIZE = 0x200000

_md = Cs(CS_ARCH_X86, CS_MODE_64)


def _read_img(rva, n):
    with open(IMG, 'rb') as f:
        f.seek(rva)
        return f.read(n)


def walk_constant(rva, max_steps=64):
    """Follow jmp/lea chains in the image until `mov rax, imm`; return (imm, steps)."""
    addr = BASE + rva
    for step in range(max_steps):
        code = _read_img(addr - BASE, 16)
        ins = next(_md.disasm(code, addr), None)
        if ins is None:
            return None
        if ins.mnemonic == 'jmp' and ins.op_str.startswith('0x'):
            addr = int(ins.op_str, 16)
            continue
        if ins.mnemonic == 'lea' and '[rip' in ins.op_str:
            # lea reg, [rip + disp]
            disp = ins.disp if hasattr(ins, 'disp') else None
            if disp is None:
                # parse via capstone detail
                md2 = Cs(CS_ARCH_X86, CS_MODE_64)
                md2.detail = True
                d = next(md2.disasm(code, addr))
                disp = d.operands[1].mem.disp
            addr = ins.address + ins.size + disp
            continue
        if ins.mnemonic in ('mov', 'movabs') and ins.op_str.startswith('rax, '):
            try:
                return int(ins.op_str.split(', ')[1], 0), step
            except ValueError:
                pass
        addr = ins.address + ins.size
    return None


def emulate(rva, rcx=0, rdx=0, r8=0, r9=0, max_insn=2_000_000, verbose=False):
    """Run the stub at image RVA with unicorn; returns RAX (or None)."""
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_64, UC_HOOK_MEM_UNMAPPED, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_RAX, UC_X86_REG_RCX, UC_X86_REG_RDX,
                                   UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RSP,
                                   UC_X86_REG_RIP)

    with open(IMG, 'rb') as f:
        img = f.read()
    size = (len(img) + 0xFFF) & ~0xFFF
    mu = Uc(UC_ARCH_X86, UC_MODE_64)
    mu.mem_map(BASE, size)
    mu.mem_write(BASE, img + b'\x00' * (size - len(img)))
    mu.mem_map(STACK, STACK_SIZE)
    rsp = STACK + STACK_SIZE - 0x1000
    mu.mem_write(rsp, struct.pack('<Q', rsp))  # ret -> RIP == rsp stops emulation
    mu.reg_write(UC_X86_REG_RSP, rsp)
    mu.reg_write(UC_X86_REG_RCX, rcx & 0xFFFFFFFFFFFFFFFF)
    mu.reg_write(UC_X86_REG_RDX, rdx & 0xFFFFFFFFFFFFFFFF)
    mu.reg_write(UC_X86_REG_R8, r8 & 0xFFFFFFFFFFFFFFFF)
    mu.reg_write(UC_X86_REG_R9, r9 & 0xFFFFFFFFFFFFFFFF)

    state = {'ret': None, 'n': 0}

    def unmapped(mu, access, address, sz, value, ud):
        page = address & ~0xFFF
        try:
            mu.mem_map(page, 0x1000)
            return True
        except Exception:
            return False

    def code(mu, address, sz, ud):
        state['n'] += 1
        if state['n'] >= max_insn:
            mu.emu_stop()
            raise RuntimeError('max instructions reached')

    mu.hook_add(UC_HOOK_MEM_UNMAPPED, unmapped)
    mu.hook_add(UC_HOOK_CODE, code)
    try:
        mu.emu_start(BASE + rva, rsp)
    except Exception as e:
        if 'max instructions' not in str(e):
            if verbose:
                print('emu stop:', e)
    rip = mu.reg_read(UC_X86_REG_RIP)
    rax = mu.reg_read(UC_X86_REG_RAX)
    state['rip'] = rip
    if verbose:
        print('insn=%d rip=%x rax=%x' % (state['n'], rip, rax))
    return rax, state


def selftest():
    """Run synthetic stubs through both layers."""
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_64
    from unicorn.x86_const import UC_X86_REG_RAX, UC_X86_REG_RCX, UC_X86_REG_RDX

    # 1) walker: jmp chain -> mov rax, imm64 -> ret
    code = bytearray()
    code += b'\xE9' + struct.pack('<i', 5)                 # jmp +5 (to mov)
    code += b'\x90' * 5
    code += b'\x48\xB8' + struct.pack('<Q', 0x1122334455667788)
    code += b'\xC3'
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    # emulate with unicorn on scratch
    mu = Uc(UC_ARCH_X86, UC_MODE_64)
    mu.mem_map(0x10000000, 0x1000)
    mu.mem_write(0x10000000, bytes(code))
    mu.mem_map(0x20000000, 0x10000)
    mu.mem_write(0x2000F000, struct.pack('<Q', 0x2000F000))
    from unicorn.x86_const import UC_X86_REG_RSP
    mu.reg_write(UC_X86_REG_RSP, 0x2000F000)
    mu.emu_start(0x10000000, 0x2000F000)
    print('jmp->mov rax test: rax=%x' % mu.reg_read(UC_X86_REG_RAX))

    # 2) arithmetic chain: mov rax,[rip+G]; xor rax,imm; rol rax,7; add rax,imm32; ret
    code = bytearray()
    # at 0x10100000: 48 8B 05 disp32 -> target G at 0x10100020
    code += b'\x48\x8B\x05' + struct.pack('<i', 0x10100020 - (0x10100000 + 7))
    code += b'\x48\x35' + struct.pack('<I', 0x12345678)     # xor rax, imm32
    code += b'\x48\xC1\xC0\x07'                              # rol rax, 7
    code += b'\x48\x05' + struct.pack('<I', 0x1000)          # add rax, 0x1000
    code += b'\xC3'
    mu = Uc(UC_ARCH_X86, UC_MODE_64)
    mu.mem_map(0x10100000, 0x1000)
    mu.mem_write(0x10100000, bytes(code))
    g = 0xA1B2C3D4E5F60718
    mu.mem_write(0x10100020, struct.pack('<Q', g))
    mu.mem_map(0x20000000, 0x10000)
    mu.mem_write(0x2000F000, struct.pack('<Q', 0x2000F000))
    mu.reg_write(UC_X86_REG_RSP, 0x2000F000)
    mu.emu_start(0x10100000, 0x2000F000)
    got = mu.reg_read(UC_X86_REG_RAX)
    exp = ((((g ^ 0x12345678) << 7) | ((g ^ 0x12345678) >> 57)) & 0xFFFFFFFFFFFFFFFF) + 0x1000
    exp &= 0xFFFFFFFFFFFFFFFF
    print('xor/rol/add chain: rax=%x expected=%x ok=%s' % (got, exp, got == exp))

    # 3) walker sanity on synthetic bytes via a temp file
    global IMG
    old = IMG
    tmp = os.path.join(os.environ.get('TEMP', '.'), 'vmp_selftest.bin')
    with open(tmp, 'wb') as f:
        f.write(bytes(code))
    IMG = tmp
    try:
        print('walk_constant on arithmetic stub (expect None):', walk_constant(0))
        code2 = bytearray(b'\xE9' + struct.pack('<i', 5) + b'\x90' * 5)
        code2 += b'\x48\xB8' + struct.pack('<Q', 0x1122334455667788) + b'\xC3'
        with open(tmp, 'wb') as f:
            f.write(bytes(code2))
        print('walk_constant on jmp->mov stub:', walk_constant(0))
    finally:
        IMG = old
        try:
            os.remove(tmp)
        except OSError:
            pass


if __name__ == '__main__':
    a = sys.argv[1:]
    if not a or a[0] == '--selftest':
        selftest()
    elif a[0] == '--walk':
        print(walk_constant(int(a[1], 0)))
    else:
        rva = int(a[0], 0)
        regs = [int(x, 0) for x in a[1:5]]
        regs += [0] * (4 - len(regs))
        print(emulate(rva, *regs, verbose=True))


