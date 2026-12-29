// Registra llamadas a funciones virtuales sin alterarlas: cambia entradas de la tabla por un
// puente que guarda los registros, llama a `observer` y salta a la función original.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace gaucho {
struct SavedRegisters { uint64_t rcx, rdx, r8, r9, rbx, rbp, rsi, rdi, r12, r13, r14, r15; };
/// `returnSlot` apunta a la dirección de retorno en la pila de quien llamó.
using Observer = void (*)(const SavedRegisters* registers, uint32_t id, const uint64_t* returnSlot);

/// Escribe el puente en `out` y devuelve su tamaño (menos de 256 bytes).
inline size_t writeBridge(uint8_t* out, uint32_t id, Observer observer, uint64_t original) {
    uint8_t* p = out;
    const auto bytes = [&](std::initializer_list<int> list) { for (int b : list) *p++ = uint8_t(b); };
    const auto imm32 = [&](uint32_t v) { memcpy(p, &v, 4); p += 4; };
    const auto imm64 = [&](uint64_t v) { memcpy(p, &v, 8); p += 8; };
    // mov [rsp+0x20+8*i], reg
    static constexpr int order[12] = {1, 2, 8, 9, 3, 5, 6, 7, 12, 13, 14, 15};
    const auto move = [&](int opcode, int reg, int offset) {
        bytes({0x48 | (reg >= 8 ? 4 : 0), opcode, 0x84 | ((reg & 7) << 3), 0x24}); imm32(uint32_t(offset));
    };
    const auto vector = [&](int opcode, int reg) { bytes({0x0F, opcode, 0x84 | (reg << 3), 0x24}); imm32(0x80 + 16 * reg); };
    bytes({0x48, 0x81, 0xEC}); imm32(0xC8);                               // sub rsp, 0xC8
    for (int i = 0; i < 12; ++i) move(0x89, order[i], 0x20 + 8 * i);
    for (int i = 0; i < 4; ++i) vector(0x29, i);                          // movaps [rsp+..], xmm0-3
    bytes({0x48, 0x8D, 0x4C, 0x24, 0x20});                                // lea rcx, [rsp+0x20]
    bytes({0xBA}); imm32(id);                                             // mov edx, id
    bytes({0x4C, 0x8D, 0x84, 0x24}); imm32(0xC8);                         // lea r8, [rsp+0xC8]
    bytes({0x48, 0xB8}); imm64(reinterpret_cast<uint64_t>(observer));     // mov rax, observer
    bytes({0xFF, 0xD0});                                                  // call rax
    for (int i = 0; i < 4; ++i) move(0x8B, order[i], 0x20 + 8 * i);
    for (int i = 0; i < 4; ++i) vector(0x28, i);
    bytes({0x48, 0x81, 0xC4}); imm32(0xC8);                               // add rsp, 0xC8
    bytes({0x48, 0xB8}); imm64(original);                                 // mov rax, original
    bytes({0xFF, 0xE0});                                                  // jmp rax
    return size_t(p - out);
}

inline bool replacePointer(uint64_t* slot, uint64_t value) {
    DWORD previous;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &previous)) return false;
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(slot), LONG64(value));
    VirtualProtect(slot, 8, previous, &previous);
    return true;
}
}  // namespace gaucho
