// Never installed or run by CI; only prove that original fixture's generated
// device table and function symbols really resolve at an Apple device link.
#include "recomp_table.h"
extern "C" {
static uint8_t toyMemory[1]={7};
uint8_t* g_ppc_mem_base=toyMemory;
void imp_fake_Add(Cpu* cpu){cpu->r[0]+=4;}
}
int main() {
    Cpu cpu{};
    if(g_recomp_func_count!=2 || !g_recomp_funcs ||
       g_recomp_import_count!=2 || !g_recomp_imports ||
       g_recomp_entry_point!=0x1000u) return 1;
    g_recomp_funcs[0].fn(&cpu);
    g_recomp_funcs[1].fn(&cpu);
    g_recomp_imports[0].fn(&cpu);
    return cpu.r[0]==22 ? 0 : 2;
}
