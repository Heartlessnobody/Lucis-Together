// Fault-tolerant access to our own process. The game can free a sequence while
// we look at it, so every touch of game memory goes through these three stubs.
// A fault inside a stub returns 0 instead of crashing the game.
#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>

extern "C" {
int lt_copy(void* to, const void* from, size_t bytes);
// Atomic 16-byte compare and swap. Returns 1 only if the slot still held `expected`.
int lt_swap(void* slot, void* expected, const void* value);
int lt_store12(void* slot, const void* value);
extern char lt_stub_begin[], lt_stub_end[], lt_stub_fail[];
}
__asm__(R"(
    .text
    .globl lt_copy, lt_swap, lt_store12, lt_stub_begin, lt_stub_end, lt_stub_fail
lt_stub_begin:
lt_copy:
    movq %rdi, %r10
    movq %rsi, %r11
    movq %rcx, %rdi
    movq %rdx, %rsi
    movq %r8, %rcx
    xorl %r9d, %r9d
    rep movsb
    movq %r10, %rdi
    movq %r11, %rsi
    movl $1, %eax
    ret
lt_store12:
    movq (%rdx), %rax
    movl 8(%rdx), %r8d
    movq %rax, (%rcx)
    movl %r8d, 8(%rcx)
    movl $1, %eax
    ret
lt_swap:
    movq %rbx, %r10
    movq %rcx, %r9
    movq %rdx, %r11
    movq (%r8), %rbx
    movq 8(%r8), %rcx
    movq (%r11), %rax
    movq 8(%r11), %rdx
    lock cmpxchg16b (%r9)
    sete %al
    movzbl %al, %eax
    movq %r10, %rbx
    ret
lt_stub_end:
lt_stub_fail:
    xorl %eax, %eax
    ret
)");

namespace lt {
inline LONG CALLBACK onFault(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION &&
        e->ExceptionRecord->ExceptionCode != EXCEPTION_IN_PAGE_ERROR &&
        e->ExceptionRecord->ExceptionCode != EXCEPTION_DATATYPE_MISALIGNMENT) return EXCEPTION_CONTINUE_SEARCH;
    auto* c = e->ContextRecord;
    const auto ip = c->Rip;
    if (ip < DWORD64(lt_stub_begin) || ip >= DWORD64(lt_stub_end)) return EXCEPTION_CONTINUE_SEARCH;
    // None of the stubs move rsp, so the return address is still on top.
    if (ip >= DWORD64(&lt_swap)) c->Rbx = c->R10;
    else if (ip < DWORD64(&lt_store12)) { c->Rdi = c->R10; c->Rsi = c->R11; }
    c->Rip = DWORD64(lt_stub_fail);
    return EXCEPTION_CONTINUE_EXECUTION;
}
// Visits every private read/write region except thread stacks, in chunks that
// overlap by 16 bytes. buffer must be 16-byte aligned and hold chunk + 16 bytes.
template <class Visit> uint64_t walkMemory(uint8_t* buffer, size_t chunk, const std::atomic<bool>& stop, Visit visit) {
    MEMORY_BASIC_INFORMATION m{}, mine{};
    VirtualQuery(&m, &mine, sizeof mine);
    // Stacks hold short-lived copies of the same vectors. Windows puts a guard
    // page right below the committed part of every stack.
    void* stack = mine.AllocationBase;
    MEMORY_BASIC_INFORMATION self{};
    VirtualQuery(buffer, &self, sizeof self);
    uint64_t total = 0;
    for (uint8_t* at = nullptr; !stop && VirtualQuery(at, &m, sizeof m); ) {
        auto* start = static_cast<uint8_t*>(m.BaseAddress);
        uint8_t* end = start + m.RegionSize;
        if (end <= at) break;
        at = end;
        if (m.State == MEM_COMMIT && (m.Protect & PAGE_GUARD)) stack = m.AllocationBase;
        if (m.State != MEM_COMMIT || m.Protect != PAGE_READWRITE ||
            m.Type != MEM_PRIVATE || m.AllocationBase == self.AllocationBase || m.AllocationBase == stack || m.AllocationBase == mine.AllocationBase) continue;
        for (uint8_t* a = start; a < end && !stop; a += chunk) {
            uint8_t* from = a == start ? a : a - 16;
            const size_t size = size_t((size_t(end - a) < chunk ? size_t(end - a) : chunk) + (a - from));
            if (!lt_copy(buffer, from, size)) continue;
            visit(from, size);
            total += size;
            if (total % (64ull << 20) < size) Sleep(1);
        }
    }
    return total;
}
} // namespace lt
