"""Unicorn runner over snap9 (on-demand page mapping) for real game functions."""
import bisect
import os
import struct
import sys

sys.path.insert(0, r'C:\Users\ollie\AppData\Local\Temp\opencode')
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from unicorn import Uc, UC_ARCH_X86, UC_MODE_64, UC_HOOK_MEM_UNMAPPED, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_RAX, UC_X86_REG_RCX, UC_X86_REG_RDX,
                               UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RSP,
                               UC_X86_REG_RIP, UC_X86_REG_RBP, UC_X86_REG_RBX,
                               UC_X86_REG_RSI, UC_X86_REG_RDI)
from snapread import Snap

BASE = 0x7FF72D360000
IMG = r'C:\Users\ollie\OneDrive\Desktop\Marathon DMA\DMA-Base\scout-out\marathon-249798.img'
STACK = 0x7FF7E0000000
STACK_SIZE = 0x200000


class UcSnap:
    def __init__(self):
        self.s = Snap('snap9')
        self.starts = [x[0] for x in self.s.idx]
        self.img = open(IMG, 'rb').read()
        self.mu = Uc(UC_ARCH_X86, UC_MODE_64)
        self.mapped = set()
        self.mu.mem_map(STACK, STACK_SIZE)
        self.mu.hook_add(UC_HOOK_MEM_UNMAPPED, self._unmapped)

    def _page(self, page):
        if page in self.mapped:
            return
        data = None
        # snap9 first
        d = self.s.read(page, 0x1000)
        if d and any(d):
            data = d
        elif BASE <= page < BASE + len(self.img):
            off = page - BASE
            data = self.img[off:off + 0x1000]
        if data is None:
            data = b'\0' * 0x1000
        try:
            self.mu.mem_map(page, 0x1000)
        except Exception:
            pass
        else:
            self.mu.mem_write(page, data[:0x1000])
            self.mapped.add(page)

    def _unmapped(self, mu, access, address, sz, value, ud):
        page = address & ~0xFFF
        self._page(page)
        return True

    def read(self, addr, size):
        out = b''
        for p in range(addr & ~0xFFF, addr + size, 0x1000):
            self._page(p)
        return self.mu.mem_read(addr, size)

    def write(self, addr, data):
        for p in range(addr & ~0xFFF, addr + len(data), 0x1000):
            self._page(p)
        self.mu.mem_write(addr, data)

    def call(self, rva, rcx=0, rdx=0, r8=0, r9=0, max_insn=200000, trace=0):
        mu = self.mu
        rsp = STACK + STACK_SIZE - 0x1000
        self.write(rsp, struct.pack('<Q', rsp))
        mu.reg_write(UC_X86_REG_RSP, rsp)
        mu.reg_write(UC_X86_REG_RCX, rcx & 0xFFFFFFFFFFFFFFFF)
        mu.reg_write(UC_X86_REG_RDX, rdx & 0xFFFFFFFFFFFFFFFF)
        mu.reg_write(UC_X86_REG_R8, r8 & 0xFFFFFFFFFFFFFFFF)
        mu.reg_write(UC_X86_REG_R9, r9 & 0xFFFFFFFFFFFFFFFF)
        mu.reg_write(UC_X86_REG_RBP, 0)
        n = {'c': 0}
        trace_log = []

        def code(mu, addr, sz, ud):
            n['c'] += 1
            if trace and len(trace_log) < trace:
                trace_log.append(addr - BASE)
            if n['c'] >= max_insn:
                mu.emu_stop()

        h = mu.hook_add(UC_HOOK_CODE, code)
        err = None
        try:
            mu.emu_start(BASE + rva, rsp)
        except Exception as e:
            err = str(e)
        mu.hook_del(h)
        return {
            'rax': mu.reg_read(UC_X86_REG_RAX),
            'rip': mu.reg_read(UC_X86_REG_RIP) - BASE,
            'insn': n['c'], 'err': err,
            'trace': trace_log,
        }
