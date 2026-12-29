// El puente no debe alterar argumentos (enteros, flotantes ni de pila) ni resultados.
#include "spy.h"
#include <cstdio>
using namespace gaucho;
static int seen = 0; static uint64_t seenThis = 0, seenReturn = 0;
static void observer(const SavedRegisters* r, uint32_t id, const uint64_t* ret) {
    seen += int(id); seenThis = r->rcx; seenReturn = *ret;
    volatile double noise = 1.5; for (int i = 0; i < 9; ++i) noise = noise * 1.1 + i;  // ensucia registros
}
struct Base {
    int k = 7;
    virtual ~Base() = default;
    __declspec(noinline) virtual double mix(double a, int b, float c, long long d, int e, double f) { return k + a * 2 + b * 3 + c * 5 + d * 11 + e * 13 + f * 17; }
};
int main() {
    Base object; Base* volatile p = &object;
    const double expected = p->mix(1.5, 2, 3.25f, 4, 5, 6.5);
    auto table = *reinterpret_cast<uint64_t**>(static_cast<Base*>(p));
    auto code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    const uint64_t original = table[1];
    const size_t size = writeBridge(code, 3, observer, original);
    bool ok = size < 256 && replacePointer(&table[1], reinterpret_cast<uint64_t>(code));
    for (int i = 0; i < 1000; ++i) ok = ok && p->mix(1.5, 2, 3.25f, 4, 5, 6.5) == expected;
    ok = ok && seen == 3000 && seenThis == reinterpret_cast<uint64_t>(static_cast<Base*>(p)) && seenReturn;
    replacePointer(&table[1], original);
    ok = ok && p->mix(1.5, 2, 3.25f, 4, 5, 6.5) == expected && seen == 3000;
    printf("spy_test: %s (puente de %zu bytes)\n", ok ? "ok" : "FALLO", size);
    return !ok;
}
